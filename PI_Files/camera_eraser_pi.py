"""
Drives the eraser robot to the dirty parts of the whiteboard using a USB camera.

The camera stays still and sees the whole board. The robot carries the printed
marker robot_marker.png on top, with the arrow pointing to the robot's front.
The script finds ink on the board, picks the nearest dirty grid cell and sends
the same numbers as the keyboard and joystick scripts, each followed by "\\n":
    1 = forward, 2 = backward (not used), 3 = turn right, 4 = turn left, 5 = stop

Usage:
    ~/eraser-venv/bin/python ~/camera_eraser_pi.py              only shows what it would send
    ~/eraser-venv/bin/python ~/camera_eraser_pi.py <HC-05 MAC>  drives the robot

In the window: click the 4 board corners, then space = start/pause, q = quit.
"Corrupt JPEG data" messages come from the camera and are harmless.
"""
import math
import os
import socket
import sys
import time

# Give up on a frozen camera after 1 second, so the robot is not left driving
os.environ.setdefault("OPENCV_VIDEOIO_V4L_SELECT_TIMEOUT", "1")
import cv2
import numpy as np

CAMERA = "/dev/v4l/by-id/usb-Vimicro_corp._PC-W3_Camera_PC-W3_Audio-video-index0"
FORWARD, RIGHT, LEFT, STOP = "1", "3", "4", "5"
NAMES = {FORWARD: "forward", RIGHT: "right", LEFT: "left", STOP: "stop"}

# Settings to tune on the real board
MARKER_ID = 0           # the marker in robot_marker.png
COLS, ROWS = 8, 5       # grid cells on the board
INK_CONTRAST = 40       # how much darker than the board ink must be (0-255)
DIRTY_FRACTION = 0.004  # a cell is dirty when this much of it is ink
MAX_VISITS = 3          # stop retrying a cell that does not come clean
TARGET_TIMEOUT = 30     # seconds before giving up on reaching a cell

BOARD_W = 800           # width in pixels of the flattened board picture
WINDOW = "Eraser camera"


def flatten_matrix(corners):
    """Matrix that turns the clicked board corners into a flat rectangle, and its size."""
    pts = np.array(corners, dtype=np.float32)
    # Put the corners in the order top-left, top-right, bottom-right, bottom-left
    middle = pts.mean(axis=0)
    pts = pts[np.argsort(np.arctan2(pts[:, 1] - middle[1], pts[:, 0] - middle[0]))]
    pts = np.roll(pts, -int(np.argmin(pts.sum(axis=1))), axis=0)
    tl, tr, br, bl = pts
    width = np.linalg.norm(tr - tl) + np.linalg.norm(br - bl)
    height = np.linalg.norm(bl - tl) + np.linalg.norm(br - tr)
    w, h = BOARD_W, int(BOARD_W * height / width)
    flat = np.array([[0, 0], [w, 0], [w, h], [0, h]], dtype=np.float32)
    return cv2.getPerspectiveTransform(pts, flat), (w, h)


detector = cv2.aruco.ArucoDetector(
    cv2.aruco.getPredefinedDictionary(cv2.aruco.DICT_4X4_50))


def find_robot(frame, matrix):
    """Robot position, heading and marker size on the flat board, or None."""
    corners, ids, _ = detector.detectMarkers(cv2.cvtColor(frame, cv2.COLOR_BGR2GRAY))
    if ids is None:
        return None
    for marker, marker_id in zip(corners, ids.ravel()):
        if marker_id == MARKER_ID:
            c = cv2.perspectiveTransform(marker.reshape(1, 4, 2), matrix)[0]
            front, back = (c[0] + c[1]) / 2, (c[2] + c[3]) / 2
            dx, dy = front - back
            # Degrees, clockwise as seen by the camera, because y points down
            heading = math.degrees(math.atan2(dy, dx))
            return c.mean(axis=0), heading, float(np.linalg.norm(front - back))
    return None


def find_dirty_cells(board, robot):
    """{(column, row): centre of the ink} for each dirty cell the robot does not cover."""
    h, w = board.shape[:2]
    # The darkest colour channel makes red, green and blue ink all look dark
    dark = cv2.GaussianBlur(board.min(axis=2), (5, 5), 0)
    # Closing removes the thin dark strokes and leaves the clean board behind
    clean = cv2.morphologyEx(dark, cv2.MORPH_CLOSE, np.ones((41, 41), np.uint8))
    ink = (cv2.subtract(clean, dark) > INK_CONTRAST).astype(np.uint8)
    edge = w // 80
    ink[:edge] = ink[-edge:] = 0
    ink[:, :edge] = ink[:, -edge:] = 0
    position, _, size = robot
    cv2.circle(ink, (int(position[0]), int(position[1])), int(size * 2), 0, -1)

    dirty = {}
    for row in range(ROWS):
        for col in range(COLS):
            x0, x1 = col * w // COLS, (col + 1) * w // COLS
            y0, y1 = row * h // ROWS, (row + 1) * h // ROWS
            ys, xs = np.nonzero(ink[y0:y1, x0:x1])
            if len(xs) > DIRTY_FRACTION * (x1 - x0) * (y1 - y0):
                dirty[col, row] = (x0 + xs.mean(), y0 + ys.mean())
    return dirty


class Pilot:
    """Decides the next command from what the camera sees."""

    def __init__(self):
        self.dirty = {}             # cell: centre of its ink, when last seen
        self.visits = {}            # cell: times the robot went there
        self.cell = self.target = None
        self.started = 0
        self.driving = False
        self.turn_rate = 120.0      # degrees per second, corrected while running
        self.last_turn = None       # (heading before, seconds, direction)
        self.status = ""

    def stop(self, status):
        self.driving = False
        self.last_turn = None
        self.status = status
        return STOP, 0

    def finish_cell(self):
        self.visits[self.cell] = self.visits.get(self.cell, 0) + 1
        # Taken as wiped until the robot moves away and the cell can be seen again
        self.dirty.pop(self.cell, None)
        self.cell = self.target = None

    def step(self, board, robot, now):
        """Returns (command, seconds). 0 seconds means keep going until the next step."""
        if robot is None:
            return self.stop("marker not visible")
        (x, y), heading, size = robot
        h, w = board.shape[:2]
        if not (0 < x < w and 0 < y < h):
            return self.stop("robot is outside the board")

        # Learn how fast the robot really turns from the previous short turn
        if self.last_turn:
            before, seconds, direction = self.last_turn
            turned = ((heading - before + 180) % 360 - 180) * direction
            if turned > 2:
                rate = 0.5 * self.turn_rate + 0.5 * turned / seconds
                self.turn_rate = min(max(rate, 30.0), 600.0)
            self.last_turn = None

        if self.cell and now - self.started > TARGET_TIMEOUT:
            print(f"Could not reach cell {self.cell}")
            self.finish_cell()

        if self.cell is None:
            # Remember the ink that the robot is hiding right now
            hidden = {c: p for c, p in self.dirty.items() if self.covers(robot, c, w, h)}
            dirty = self.dirty = {**hidden, **find_dirty_cells(board, robot)}
            # A cell that is no longer dirty may be tried again if it gets dirty later
            self.visits = {c: n for c, n in self.visits.items()
                           if c in dirty or self.covers(robot, c, w, h)}
            todo = {c: p for c, p in dirty.items() if self.visits.get(c, 0) < MAX_VISITS}
            if not todo:
                return self.stop("nothing left to clean")
            self.cell = min(todo, key=lambda c: math.dist(todo[c], (x, y)))
            # Keep the robot's body on the board
            margin = size * 1.3
            self.target = (min(max(todo[self.cell][0], margin), w - margin),
                           min(max(todo[self.cell][1], margin), h - margin))
            self.started = now
            print(f"Going to cell {self.cell}, {len(todo)} dirty")

        dx, dy = self.target[0] - x, self.target[1] - y
        if math.hypot(dx, dy) < size * 0.6:
            self.finish_cell()
            return self.stop("reached the cell")

        error = (math.degrees(math.atan2(dy, dx)) - heading + 180) % 360 - 180
        self.status = f"cell {self.cell}, {error:+.0f} degrees off"
        if abs(error) > (20 if self.driving else 12):
            # Turn for a short time, stop, then look again
            self.driving = False
            seconds = min(max(abs(error) / self.turn_rate, 0.05), 0.5)
            self.last_turn = (heading, seconds, 1 if error > 0 else -1)
            return (RIGHT if error > 0 else LEFT), seconds
        self.driving = True
        return FORWARD, 0

    @staticmethod
    def covers(robot, cell, w, h):
        """True while the robot hides this cell, so it cannot be judged clean."""
        centre = ((cell[0] + 0.5) * w / COLS, (cell[1] + 0.5) * h / ROWS)
        return math.dist(centre, robot[0]) < robot[2] * 2 + w / COLS


class Link:
    """Sends numbers to the HC-05, or only prints them when there is no MAC."""

    def __init__(self, mac):
        self.sock = None
        self.last, self.last_time = None, 0
        if mac:
            self.sock = socket.socket(socket.AF_BLUETOOTH, socket.SOCK_STREAM,
                                      socket.BTPROTO_RFCOMM)
            self.sock.settimeout(15.0)
            self.sock.connect((mac, 1))
            self.sock.settimeout(1.0)
            print(f"Connected to {mac}")
        else:
            print("No MAC given: showing commands only, the robot will not move")

    def send(self, number):
        # Repeat the same number twice a second in case one is lost
        now = time.monotonic()
        if number == self.last and now - self.last_time < 0.5:
            return
        if self.sock:
            self.sock.sendall(f"{number}\n".encode())
        if number != self.last:
            print(f"{NAMES[number]}: {'sent' if self.sock else 'would send'} {number}")
        self.last, self.last_time = number, now

    def close(self):
        if self.sock:
            try:
                self.last = None
                self.send(STOP)
            except OSError:
                print("Could not send the final stop: Bluetooth connection lost")
            self.sock.close()


def open_camera():
    cap = cv2.VideoCapture(CAMERA, cv2.CAP_V4L2)
    cap.set(cv2.CAP_PROP_FOURCC, cv2.VideoWriter_fourcc(*"MJPG"))
    cap.set(cv2.CAP_PROP_FRAME_WIDTH, 1280)
    cap.set(cv2.CAP_PROP_FRAME_HEIGHT, 720)
    cap.set(cv2.CAP_PROP_BUFFERSIZE, 1)
    if not cap.isOpened():
        raise SystemExit("Camera not found. Is it plugged in by USB?")
    return cap


def get_frame(cap, skip=1):
    # Only every second picture is decoded, which keeps the Pi cooler
    for _ in range(skip):
        cap.grab()
    ok, frame = cap.read()
    if not ok:
        raise RuntimeError("The camera stopped sending pictures")
    return frame


def main():
    if len(sys.argv) > 2:
        raise SystemExit("Usage: camera_eraser_pi.py [HC-05 MAC]")
    cv2.setNumThreads(1)
    cap = open_camera()
    link = None
    corners = []

    def on_mouse(event, x, y, flags, param):
        if event == cv2.EVENT_LBUTTONDOWN and len(corners) < 4:
            corners.append((x, y))

    try:
        link = Link(sys.argv[1] if len(sys.argv) == 2 else None)
        cv2.namedWindow(WINDOW, cv2.WINDOW_AUTOSIZE)
        cv2.setMouseCallback(WINDOW, on_mouse)
        pilot, matrix, running = Pilot(), None, False
        while True:
            frame = get_frame(cap)
            if len(corners) < 4:
                text = f"Click the 4 board corners ({len(corners)}/4)"
                for corner in corners:
                    cv2.circle(frame, corner, 6, (0, 0, 255), -1)
            else:
                if matrix is None:
                    matrix, size = flatten_matrix(corners)
                robot = find_robot(frame, matrix)
                if running:
                    board = cv2.warpPerspective(frame, matrix, size)
                    command, seconds = pilot.step(board, robot, time.monotonic())
                    link.send(command)
                    if seconds:
                        time.sleep(seconds)
                        link.send(STOP)
                        # Let the robot settle and throw away the old pictures
                        settled = time.monotonic() + 0.3
                        while time.monotonic() < settled:
                            if not cap.grab():
                                break
                    text = f"{NAMES[command]}: {pilot.status}"
                else:
                    link.send(STOP)
                    seen = "marker found" if robot else "marker NOT visible"
                    text = f"Paused, {seen}. Space = start"
                cv2.polylines(frame, [cv2.convexHull(np.array(corners))], True, (0, 200, 0), 2)
                if running and pilot.target:
                    spot = cv2.perspectiveTransform(
                        np.array([[pilot.target]], dtype=np.float32), np.linalg.inv(matrix))
                    cv2.circle(frame, tuple(int(v) for v in spot[0, 0]), 12, (0, 0, 255), 3)
            cv2.putText(frame, text, (15, 35), cv2.FONT_HERSHEY_SIMPLEX, 0.9, (0, 0, 0), 5)
            cv2.putText(frame, text, (15, 35), cv2.FONT_HERSHEY_SIMPLEX, 0.9, (0, 255, 255), 2)
            cv2.imshow(WINDOW, frame)
            key = cv2.waitKey(1) & 0xFF
            if key == ord("q"):
                break
            if key == ord(" ") and matrix is not None:
                running = not running
                pilot = Pilot()
    except KeyboardInterrupt:
        pass
    finally:
        # Leave the robot stopped, whatever happened
        if link:
            link.close()
        cap.release()
        cv2.destroyAllWindows()


if __name__ == "__main__":
    main()
