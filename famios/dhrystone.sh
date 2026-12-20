#!/bin/sh
# SPDX-License-Identifier: BSD-2-Clause
# SPDX-FileCopyrightText: 2026 xSysInfo contributors
#
# Makes dhrystone.s again. Only needed when ../src/dhry* or the compiler that
# the classic program is calibrated with changes.
#
# xSysInfo compares Dhrystone results with stored ones of real Amigas, and the
# result depends on the compiler: the FamiOS toolchain's code scored 17% lower
# on the same machine. So the FamiOS version runs the classic program's own
# code: compiled by its compiler with its flags, then renamed for ELF.
set -e
cd "$(dirname "$0")"
image=${AMIGA_GCC_IMAGE:-stefanreinauer/amiga-gcc:gcc-v16.2}
docker run --rm --user "$(id -u):$(id -g)" -v "$(cd .. && pwd):/w" -w /w/famios "$image" sh -c '
    mkdir -p build
    for f in dhry_1 dhry_2; do
        m68k-amigaos-gcc -Os -m68000 -mtune=68020-60 -msoft-float -noixemul \
            -O2 -falign-functions=16 -falign-loops=16 -fno-lto -S ../src/$f.c -o build/$f.amiga.s
    done
    m68k-amigaos-gcc --version | head -1 > build/dhry.compiler'
python3 dhrystone.py build/dhry_1.amiga.s build/dhry_2.amiga.s "$(cat build/dhry.compiler)" > dhrystone.s
