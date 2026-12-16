#!/bin/sh
# Build the dumper program with fasm907, flnk907 and f2ms from
# https://github.com/andrewandneil/f2mc-16-compiler (on PATH), then write
# dumper.bin and firmware/dumper_image.h.
set -e
cd "$(dirname "$0")"
fasm907 -o dumper.obj dumper.asm
flnk907 -o dumper.abs dumper.obj
f2ms -o dumper.mhx dumper.abs
python3 mkheader.py
