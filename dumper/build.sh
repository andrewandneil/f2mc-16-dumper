#!/bin/sh
# Build the dumper program with fcc907, fasm907, flnk907 and f2ms from
# https://github.com/andrewandneil/f2mc-16-compiler, then write dumper.bin
# and firmware/dumper_image.h.
#
#   F2MC16_COMPILER=/path/to/f2mc-16-compiler dumper/build.sh
#
# The tools are taken from $F2MC16_COMPILER/target/release (cargo build
# --release there first); mb90540.h and mb90540.asm from the same checkout.
set -e
: "${F2MC16_COMPILER:?set F2MC16_COMPILER to an f2mc-16-compiler checkout}"
T="$F2MC16_COMPILER/target/release"
cd "$(dirname "$0")"
mkdir -p build
"$T/fcc907" -cpu MB90F549G -model MEDIUM -O 1 -I "$F2MC16_COMPILER/include" -S dumper.c -o build/dumper.asm
"$T/fasm907" -o build/dumper.obj build/dumper.asm
"$T/fasm907" -o build/start.obj start.asm
"$T/fasm907" -o build/mb90540.obj "$F2MC16_COMPILER/asm/lib/io/mb90540.asm"
"$T/flnk907" -o build/dumper.abs -m build/dumper.map -sc CODE_start=0x800000,CODE_dumper \
    build/start.obj build/dumper.obj build/mb90540.obj
"$T/f2ms" -o dumper.mhx build/dumper.abs
python3 mkheader.py
