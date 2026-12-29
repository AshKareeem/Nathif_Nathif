"""
Drives the PIC over the HC-05 with a PS5 controller plugged into the Pi by USB:
    D-pad up = 1, down = 2, right = 3, left = 4, X button = 5
Letting go of the D-pad also sends 5.
Each number is sent as a text character followed by a newline, e.g. "1\\n".
Anything the PIC sends back is printed.

Usage: python3 bt_joystick_pi.py 98:DA:50:02:BF:D0      (Ctrl+C to stop)
"""
import glob
import os
import select
import socket
import struct
import sys
import time

if len(sys.argv) != 2:
    raise SystemExit("Usage: python3 bt_joystick_pi.py <HC-05 MAC>")

MAC = sys.argv[1]
STOP = "5"
NAMES = {"1": "up", "2": "down", "3": "right", "4": "left", "5": "stop"}

# Event codes from Linux's input-event-codes.h
EV_KEY = 1
EV_ABS = 3
X_BUTTON = 304      # BTN_SOUTH
DPAD_X = 16         # ABS_HAT0X: -1 left, 0 released, 1 right
DPAD_Y = 17         # ABS_HAT0Y: -1 up, 0 released, 1 down
DPAD = {
    DPAD_X: {-1: "4", 1: "3"},
    DPAD_Y: {-1: "1", 1: "2"},
}

# One input event: time (seconds, microseconds), type, code, value
EVENT = struct.Struct("llHHi")

paths = glob.glob("/dev/input/by-id/*DualSense*event-joystick")
if not paths:
    raise SystemExit("PS5 controller not found. Is it plugged in by USB?")
pad = os.open(paths[0], os.O_RDONLY)
print("Controller found")

sock = socket.socket(socket.AF_BLUETOOTH, socket.SOCK_STREAM, socket.BTPROTO_RFCOMM)
sock.settimeout(15.0)
print(f"Connecting to {MAC}...")
sock.connect((MAC, 1))
print(f"Connected to {MAC}")

# Drop any junk the HC-05 buffered before we connected. Stop after 1 second,
# because the HC-05 may never go quiet (e.g. if its RXD line is stuck low).
sock.settimeout(0.5)
junk = 0
deadline = time.monotonic() + 1.0
try:
    while time.monotonic() < deadline:
        chunk = sock.recv(256)
        if not chunk:
            raise SystemExit("Connection closed by HC-05")
        junk += chunk.count(0)
except socket.timeout:
    pass
if junk > 200:
    print("Warning: the HC-05 is sending a constant stream of zeros.")
    print("Check the wire from the PIC's TX pin to the HC-05's RXD pin.")

sock.settimeout(1.0)


def send(number):
    sock.sendall(f"{number}\n".encode())
    print(f"{NAMES[number]}: sent {number}")


held = []           # D-pad directions held down, newest last
last_sent = None
received = b""

try:
    print("Use the D-pad and X. Ctrl+C to stop.")
    while True:
        # Wait until the controller or the PIC sends something
        ready, _, _ = select.select([pad, sock], [], [])

        if pad in ready:
            data = os.read(pad, EVENT.size * 64)
            if not data:
                raise OSError("Controller disconnected")
            for _, _, kind, code, value in EVENT.iter_unpack(data):
                if kind == EV_KEY and code == X_BUTTON and value == 1:
                    # Stop, and ignore the D-pad until it is pressed again
                    held.clear()
                    send(STOP)
                    last_sent = STOP
                elif kind == EV_ABS and code in DPAD:
                    directions = DPAD[code]
                    held = [d for d in held if d not in directions.values()]
                    if value in directions:
                        held.append(directions[value])
                    # The newest direction wins; nothing held means stop
                    number = held[-1] if held else STOP
                    if number != last_sent:
                        send(number)
                        last_sent = number

        if sock in ready:
            chunk = sock.recv(256)
            if not chunk:
                raise RuntimeError("Connection closed by HC-05")
            received += chunk.replace(b"\x00", b"")    # zeros are line noise
            while b"\n" in received:
                line, received = received.split(b"\n", 1)
                print(f"PIC replied: {line.decode(errors='replace').strip()}")
except KeyboardInterrupt:
    pass
finally:
    # Leave the robot stopped, including when the controller is unplugged
    try:
        send(STOP)
    except OSError:
        print("Could not send the final stop: Bluetooth connection lost")
    sock.close()
    os.close(pad)
