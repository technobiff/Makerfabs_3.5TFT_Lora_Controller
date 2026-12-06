"""Save the gateway's screen as a PNG over the USB serial port.

Usage: python3 -I tools/screenshot.py <port> <out.png> [command ...]
Each command (for example "demo" or "p3") is sent before the screenshot.
Uses only the standard library. Close the Arduino serial monitor first.
"""
import os
import struct
import sys
import termios
import time
import zlib

port, out = sys.argv[1], sys.argv[2]
commands = sys.argv[3:]

fd = os.open(port, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
attrs = termios.tcgetattr(fd)
attrs[0] = 0
attrs[1] = 0
attrs[2] = termios.CS8 | termios.CREAD | termios.CLOCAL
attrs[3] = 0
attrs[4] = attrs[5] = termios.B115200
termios.tcsetattr(fd, termios.TCSANOW, attrs)


def send(line):
    os.write(fd, (line + "\n").encode())


def read_some(timeout=0.05):
    try:
        return os.read(fd, 65536)
    except BlockingIOError:
        time.sleep(timeout)
        return b""


for c in commands:
    send(c)
    time.sleep(1.5)
termios.tcflush(fd, termios.TCIFLUSH)
send("shot")

buf = b""
deadline = time.time() + 15
while b"SHOT " not in buf or b"\n" not in buf[buf.index(b"SHOT "):]:
    buf += read_some()
    if time.time() > deadline:
        sys.exit("No SHOT header from the gateway")
start = buf.index(b"SHOT ")
header_end = buf.index(b"\n", start)
w, h = map(int, buf[start + 5:header_end].split())
data = buf[header_end + 1:]
need = w * h * 2
deadline = time.time() + need / 9000 + 20
while len(data) < need:
    data += read_some()
    if time.time() > deadline:
        sys.exit(f"Timed out after {len(data)} of {need} bytes")
os.close(fd)
data = data[:need]

rows = []
for y in range(h):
    row = bytearray([0])
    for x in range(w):
        i = (y * w + x) * 2
        c = (data[i] << 8) | data[i + 1]  # RGB565, big-endian
        r, g, b = (c >> 11) & 31, (c >> 5) & 63, c & 31
        row += bytes(((r << 3) | (r >> 2), (g << 2) | (g >> 4), (b << 3) | (b >> 2)))
    rows.append(bytes(row))


def chunk(kind, payload):
    body = kind + payload
    return struct.pack(">I", len(payload)) + body + struct.pack(">I", zlib.crc32(body) & 0xFFFFFFFF)


png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
png += chunk(b"IDAT", zlib.compress(b"".join(rows), 9)) + chunk(b"IEND", b"")
open(out, "wb").write(png)
print(f"Saved {out} ({w}x{h})")
