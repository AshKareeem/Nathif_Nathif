"""
Tests whether the camera detects the ArUco marker in robot_marker.png.
Nothing is sent to the robot.

It uses the camera and marker settings of camera_eraser_pi.py, so keep both
files in the same folder.

Usage: ~/eraser-venv/bin/python ~/aruco_test_pi.py      (q or Ctrl+C to stop)
"""
import cv2
import numpy as np

from camera_eraser_pi import MARKER_ID, detector, get_frame, open_camera

GREEN, RED, YELLOW = (0, 200, 0), (0, 0, 255), (0, 255, 255)
WINDOW = "ArUco test"

cv2.setNumThreads(1)
cap = open_camera()
last = None
print(f"Looking for marker {MARKER_ID}. Press q in the window to stop.")

try:
    while True:
        frame = get_frame(cap)
        corners, ids, _ = detector.detectMarkers(cv2.cvtColor(frame, cv2.COLOR_BGR2GRAY))
        ids = [] if ids is None else [int(i) for i in ids.ravel()]

        text, colour = "NOT DETECTED", RED
        for marker, marker_id in zip(corners, ids):
            points = marker.reshape(4, 2)
            right = marker_id == MARKER_ID
            cv2.polylines(frame, [points.astype(int)], True, GREEN if right else YELLOW, 3)
            if right:
                # The arrow points to the robot's front
                centre = points.mean(axis=0)
                front = (points[0] + points[1]) / 2
                tip = centre + 2 * (front - centre)
                cv2.arrowedLine(frame, tuple(int(v) for v in centre),
                                tuple(int(v) for v in tip), GREEN, 4)
                size = np.linalg.norm(points[1] - points[0])
                text, colour = f"DETECTED, {size:.0f} pixels wide", GREEN
        if MARKER_ID not in ids and ids:
            text, colour = f"WRONG MARKER: {ids[0]}, expected {MARKER_ID}", YELLOW

        # Print only when the result changes
        state = text.split(",")[0]
        if state != last:
            print(text)
            last = state
        cv2.putText(frame, text, (15, 45), cv2.FONT_HERSHEY_SIMPLEX, 1.2, (0, 0, 0), 7)
        cv2.putText(frame, text, (15, 45), cv2.FONT_HERSHEY_SIMPLEX, 1.2, colour, 3)
        cv2.imshow(WINDOW, frame)
        if cv2.waitKey(1) & 0xFF == ord("q"):
            break
except KeyboardInterrupt:
    pass
finally:
    cap.release()
    cv2.destroyAllWindows()
