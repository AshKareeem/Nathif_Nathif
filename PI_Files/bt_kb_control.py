"""
Sends a number to the PIC over the HC-05 each time a control key is pressed:
    up = 1, down = 2, right = 3, left = 4, space = 5
Each number is sent as a text character followed by a newline, e.g. "1\\n".
Anything the PIC sends back is printed.

Usage: python3 bt_echo_pi.py 98:DA:50:02:BF:D0      (Ctrl+C to stop)
"""
import os
import re
import select
import socket
import sys
import termios
import time
import tty

if len(sys.argv) != 2:
    raise SystemExit("Usage: python3 bt_echo_pi.py <HC-05 MAC>")

MAC = sys.argv[1]

# An arrow key arrives from the terminal as ESC [ A (or ESC O A), and so on
KEYS = {
    b"A": ("up", "1"),
    b"B": ("down", "2"),
    b"C": ("right", "3"),
    b"D": ("left", "4"),
    b" ": ("space", "5"),
}
KEY_PATTERN = re.compile(rb"\x1b[\[O]([ABCD])|( )")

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

keyboard = sys.stdin.fileno()
old_settings = termios.tcgetattr(keyboard)
received = b""

try:
    # Read each key straight away, without waiting for Enter
    tty.setcbreak(keyboard)
    print("Use the arrow keys and space. Ctrl+C to stop.")
    while True:
        # Wait until a key is pressed or the PIC sends something
        ready, _, _ = select.select([keyboard, sock], [], [])

        if keyboard in ready:
            typed = os.read(keyboard, 64)
            for match in KEY_PATTERN.finditer(typed):
                name, number = KEYS[match.group(1) or match.group(2)]
                sock.sendall(f"{number}\n".encode())
                print(f"{name}: sent {number}")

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
    termios.tcsetattr(keyboard, termios.TCSADRAIN, old_settings)
    sock.close()
