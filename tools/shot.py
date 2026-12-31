#!/usr/bin/env python3
"""Drive and screenshot Nib: shot.py command ... shot:out.png. Stop the nib service first."""
import os, subprocess, sys, time
import serial

p = serial.Serial()
p.port, p.baudrate, p.timeout = os.environ.get("NIB_PORT", "/dev/serial/by-id/usb-1a86_USB_Serial-if00-port0"), 460800, 3
p.dtr = p.rts = False
p.open()
time.sleep(1.5)
def shot(out):
    p.reset_input_buffer()
    p.write(b"shot\n")
    while True:
        line = p.readline()
        if not line:
            sys.exit("no answer")
        if line.startswith(b"SHOT "):
            break
    raw = p.read(int(line.split()[1]))
    rgb = bytearray()  # the board sends big-endian RGB565
    for i in range(0, len(raw), 2):
        v = raw[i] << 8 | raw[i + 1]
        rgb += bytes(((v >> 11) * 255 // 31, (v >> 5 & 63) * 255 // 63, (v & 31) * 255 // 31))
    subprocess.run(["magick", "-size", "240x240", "-depth", "8", "rgb:-", out], input=bytes(rgb), check=True)

for c in sys.argv[1:]:
    if c.startswith("sleep:"):
        time.sleep(float(c[6:]))
    elif c.startswith("shot:"):
        shot(c[5:])
    else:
        p.reset_input_buffer()
        p.write((c + "\n").encode())
        if c == "info":
            print(p.readline().decode(errors="replace").strip())
        time.sleep(0.15)
