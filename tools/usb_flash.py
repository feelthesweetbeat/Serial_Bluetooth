#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 TSL
"""Flash the relay's app over its USB serial port, without the BOOT button.

The running firmware must contain the updater (src/usb_update.cpp). It writes
the new image to the other app slot, checks the MD5, and reboots into it. This
script then waits for the relay to report that it is running from that slot.

Only the app is updated. A change to the bootloader or partition table still
needs a full esptool flash in download mode (see TOOLCHAIN.md).

    python tools/usb_flash.py [--port COMx] [--baud 921600] [firmware.bin]
"""
import argparse
import hashlib
import sys
import time

import serial
import serial.tools.list_ports

CH340 = (0x1A86, 0x7523)
CHUNK = 4096
CONTROL_BAUD = 115200
DEFAULT_IMAGE = ".pio/build/relay/firmware.bin"


def find_port():
    ports = [p.device for p in serial.tools.list_ports.comports()
             if (p.vid, p.pid) == CH340]
    if len(ports) != 1:
        sys.exit(f"usb_flash: expected one CH340 port, found {ports or 'none'}; use --port")
    return ports[0]


def read_line(s, timeout):
    """Next line from the relay, or None on timeout."""
    end = time.time() + timeout
    buf = bytearray()
    while time.time() < end:
        b = s.read(1)
        if not b:
            continue
        if b == b"\n":
            return buf.decode("utf-8", "replace").rstrip("\r")
        buf += b
    return None


def wait_for(s, prefixes, timeout):
    """Skip other lines (heartbeat, boot text) until one starts with a prefix."""
    end = time.time() + timeout
    while time.time() < end:
        line = read_line(s, end - time.time())
        if line is not None and line.startswith(prefixes):
            return line
    return None


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("image", nargs="?", default=DEFAULT_IMAGE)
    ap.add_argument("--port")
    ap.add_argument("--baud", type=int, default=921600,
                    choices=(115200, 230400, 460800, 921600))
    args = ap.parse_args()

    data = open(args.image, "rb").read()
    md5 = hashlib.md5(data).hexdigest()
    port = args.port or find_port()
    print(f"usb_flash: {args.image}, {len(data)} bytes, md5 {md5}, on {port}")

    s = serial.Serial()
    s.port = port
    s.baudrate = CONTROL_BAUD
    s.timeout = 0.1
    # Keep RTS low: on the relay RTS drives EN, so RTS high holds it in reset.
    s.dtr = False
    s.rts = False
    s.open()
    try:
        time.sleep(0.1)
        s.reset_input_buffer()
        s.write(f"\nRELAY-UPDATE {len(data)} {md5} {args.baud}\n".encode())
        line = wait_for(s, ("UPDATE READY", "UPDATE ERR"), 5)
        if line is None:
            sys.exit("usb_flash: no answer. Is the updater on the relay? If not, "
                     "flash once in download mode (see TOOLCHAIN.md).")
        if line.startswith("UPDATE ERR"):
            sys.exit(f"usb_flash: relay refused: {line}")
        target = line.split()[2]
        print(f"usb_flash: writing to {target} at {args.baud} baud")

        s.baudrate = args.baud
        time.sleep(0.2)
        s.reset_input_buffer()
        t0 = time.time()
        sent = 0
        shown = 0
        while sent < len(data):
            chunk = data[sent:sent + CHUNK]
            s.write(chunk)
            sent += len(chunk)
            line = wait_for(s, ("OK ", "UPDATE ERR"), 5)
            if line is None:
                sys.exit(f"usb_flash: no ack after {sent} bytes; the relay keeps its old image")
            if line.startswith("UPDATE ERR"):
                sys.exit(f"usb_flash: {line}; the relay keeps its old image")
            if int(line.split()[1]) != sent:
                sys.exit(f"usb_flash: relay acked {line}, expected {sent}")
            pct = 100 * sent // len(data)
            if pct // 10 != shown // 10 or sent == len(data):
                shown = pct
                print(f"usb_flash: {pct:3d}% {sent}/{len(data)}", flush=True)
        print(f"usb_flash: sent in {time.time() - t0:.1f} s")

        line = wait_for(s, ("UPDATE DONE", "UPDATE ERR"), 10)
        if line is None or line.startswith("UPDATE ERR"):
            sys.exit(f"usb_flash: {line or 'no final answer'}; the relay keeps its old image")
        if line.split()[2] != md5:
            sys.exit(f"usb_flash: MD5 mismatch: {line}")
        print("usb_flash: image verified (MD5), relay rebooting")

        s.baudrate = CONTROL_BAUD
        s.reset_input_buffer()
        line = wait_for(s, ("relay: running from",), 10)
        if line is None:
            sys.exit("usb_flash: relay did not report after reboot")
        running = line.split()[-1]
        if running != target:
            sys.exit(f"usb_flash: relay booted {running}, not {target}")
        print(f"usb_flash: relay is running the new image from {running}")
    finally:
        s.close()


if __name__ == "__main__":
    main()
