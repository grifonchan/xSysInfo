#!/bin/sh
# SPDX-License-Identifier: BSD-2-Clause
# Host test of libc.c against the PC's C library (needs a 32-bit host GCC).
set -e
cd "$(dirname "$0")"
out=${1:-../build/tests}
mkdir -p "$out"
names=""
for f in memcpy memmove memset memcmp strlen strcpy strncpy strncat strcmp strncmp strchr strrchr strstr strspn strcspn snprintf vsnprintf; do
    names="$names -D$f=x_$f"
done
gcc -m32 -O1 -fno-builtin -DXS_HOST_TEST $names -I../libc -c ../libc.c -o "$out/libc.o"
gcc -m32 -O1 -fno-builtin -w -c libc_test.c -o "$out/libc_test.o"
gcc -m32 "$out/libc.o" "$out/libc_test.o" -o "$out/libc_test"
"$out/libc_test"
