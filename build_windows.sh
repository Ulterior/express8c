#!/bin/bash
# Part of express8c. License: GPL-3.0-only, see LICENSE; credits and additional terms: see NOTICE.
# build_windows.sh — build the FT8 decoder and encoder
# for 64-bit Windows with MinGW-w64 gcc. Visual Studio's compiler is not
# supported (the code uses C99 complex numbers and gcc extensions).
#
#   In an MSYS2 UCRT64 shell
#       pacman -S mingw-w64-ucrt-x86_64-gcc
#   in an MSYS2 MINGW64 shell
#       pacman -S mingw-w64-x86_64-gcc
#   or cross-compiling on Linux
#       sudo apt-get install gcc-mingw-w64-x86-64
#   and then
#       git submodule update --init
#       ./build_windows.sh
#
# Builds express8c_decode_c.exe and express8c_encode.exe. They are
# statically linked and need no DLLs beyond those of Windows.
#
# Environment: FT8_THREADS, CC and CFLAGS, as in build_linux.sh.
set -euo pipefail
cd "$(dirname "$0")"

FT8_THREADS="${FT8_THREADS:-2}"
OBJ=build_win

# the native compiler in an MSYS2 shell, the cross compiler elsewhere
if [ -z "${CC:-}" ]; then
    if command -v gcc >/dev/null 2>&1 && gcc -dumpmachine | grep -qi mingw; then CC=gcc
    else CC=x86_64-w64-mingw32-gcc; fi
fi
command -v "$CC" >/dev/null 2>&1 || {
    echo "no C compiler ($CC); see the top of build_windows.sh" >&2; exit 1; }

CF="-DFT8_THREADS=$FT8_THREADS -std=gnu17 -ffp-contract=off -Wno-psabi ${CFLAGS:--O3 -fomit-frame-pointer}"
LIBS="-lm -lpthread -static"

. ./build_common.sh
build_all .exe
echo
echo "  express8c_decode_c.exe wavs\\240822_182015.wav 2"
