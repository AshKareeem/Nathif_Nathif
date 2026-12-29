"""
Sends AAAA, EEEE, UUUU to the PIC over the HC-05, one every 2 seconds, in a loop.
The PIC shows each on its 7-segment displays and echoes it back.

Usage: python3 bt_display_pi.py 98:DA:50:02:BF:D0      (Ctrl+C to stop)
"""
import socket
import sys
import time

if len(sys.argv) != 2:
    raise SystemExit("Usage: python3 bt_display_pi.py <HC-05 MAC>")

MAC = sys.argv[1]
MESSAGES = ["AAEE", "EEAA", "AUUE"]

sock = socket.socket(socket.AF_BLUETOOTH, socket.SOCK_STREAM, socket.BTPROTO_RFCOMM)
sock.settimeout(15.0)
sock.connect((MAC, 1))
print(f"Connected to {MAC}")

# Drop any junk the HC-05 buffered before we connected
sock.settimeout(0.5)
try:
    while sock.recv(256):
        pass
except socket.timeout:
    pass

sock.settimeout(1.0)


def read_line():
    data = b""
    while not data.endswith(b"\n"):
        chunk = sock.recv(1)
        if not chunk:
            raise RuntimeError("Connection closed by HC-05")
        data += chunk
    return data


try:
    i = 0
    while True:
        msg = MESSAGES[i % len(MESSAGES)]
        sock.sendall(f"{msg}\n".encode())
        try:
            reply = read_line().decode(errors="replace").strip()
            status = "OK" if reply == msg else f"MISMATCH (got {reply!r})"
        except socket.timeout:
            status = "NO REPLY"
        print(f"sent {msg}: {status}")
        i += 1
        time.sleep(2)
except KeyboardInterrupt:
    pass
finally:
    sock.close()
