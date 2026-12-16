#!/usr/bin/env python3
"""Drive the f2mc-16-dumper Pico over USB serial (preliminary, untested).

    dump.py run  [--port /dev/ttyACM0] [-o rom.bin]   dump the ROM
    dump.py log  [--port /dev/ttyACM0]                print the bus log
    dump.py status / hold

`run` resets the MCU, collects both passes of FC0000-FFFFFF, checks each
block's sum and that the two passes agree, and writes the 256 KB image
only if everything matches. Needs pyserial.
"""
import argparse
import sys
import time

import serial

BASE, SIZE = 0xFC0000, 0x40000


def lines(port, quiet_s):
    """Yield lines until nothing arrives for quiet_s seconds."""
    buf = b""
    last = time.monotonic()
    while time.monotonic() - last < quiet_s:
        chunk = port.read(4096)
        if chunk:
            last = time.monotonic()
            buf += chunk
            while b"\n" in buf:
                line, buf = buf.split(b"\n", 1)
                yield line.decode("ascii", "replace").rstrip("\r")


def command(port, c, quiet_s=1.0):
    port.reset_input_buffer()
    port.write(c.encode())
    for line in lines(port, quiet_s):
        print(line)


def run(port, out):
    passes = [dict(), dict()]           # address -> bytes, per pass
    port.reset_input_buffer()
    port.write(b"r")
    bad = 0
    done = False
    t0 = time.monotonic()
    for line in lines(port, 5.0):
        if line.startswith("B "):
            _, a, data, ok = line.split()
            a = int(a, 16)
            data = bytes.fromhex(data)
            if ok != "ok" or len(data) != 256 or not BASE <= a < BASE + SIZE:
                bad += 1
                print(f"bad block {a:06x}", file=sys.stderr)
                continue
            p = 0 if a not in passes[0] else 1
            passes[p][a] = data
            n = len(passes[0]) + len(passes[1])
            if n % 64 == 0:
                print(f"\r{n}/2048 blocks, {time.monotonic() - t0:.0f} s", end="", file=sys.stderr)
        elif line == "E":
            done = True
            print(file=sys.stderr)
        else:
            print(line)
            if line.startswith("# ") and " blocks, " in line:
                break
    want = SIZE // 256
    if not done or bad or any(len(p) != want for p in passes):
        sys.exit(f"incomplete: pass 1 {len(passes[0])}/{want}, pass 2 {len(passes[1])}/{want}, "
                 f"{bad} bad blocks, end marker {'seen' if done else 'missing'}")
    diff = [a for a in passes[0] if passes[0][a] != passes[1][a]]
    if diff:
        sys.exit(f"passes differ in {len(diff)} blocks, first {diff[0]:06x}; nothing written")
    image = b"".join(passes[0][BASE + i * 256] for i in range(want))
    with open(out, "wb") as f:
        f.write(image)
    print(f"wrote {out}: {len(image)} bytes, both passes identical")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("cmd", choices=["run", "log", "status", "hold"])
    ap.add_argument("--port", default="/dev/ttyACM0")
    ap.add_argument("-o", "--out", default="rom.bin")
    a = ap.parse_args()
    with serial.Serial(a.port, 115200, timeout=0.1) as port:
        if a.cmd == "run":
            run(port, a.out)
        else:
            command(port, {"log": "l", "status": "s", "hold": "h"}[a.cmd])


if __name__ == "__main__":
    main()
