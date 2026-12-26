#!/bin/bash
# Part of express8c. License: GPL-3.0-only, see LICENSE; credits and additional terms: see NOTICE.
# build_windows.sh — build the FT8 decoder and encoder
# for 64-bit Windows with MinGW-w64 gcc. Visual Studio's compiler is not
# supported (the code uses C99 complex numbers and gcc extensions).
#
#   In an MSYS2 UCRT64 shell
#       pacman -S mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-fftw
#       ./build_windows.sh
#
#   In an MSYS2 MINGW64 shell
#       pacman -S mingw-w64-x86_64-gcc mingw-w64-x86_64-fftw
#       ./build_windows.sh
#
#   Cross-compiling on Linux
#       sudo apt-get install gcc-mingw-w64-x86-64
#       FFTW_DIR=/path/to/fftw-win ./build_windows.sh
#     FFTW_DIR needs include/fftw3.h and lib/libfftw3f.a built for Windows:
#       ./configure --host=x86_64-w64-mingw32 --enable-float --enable-sse2 --enable-avx \
#           CC="x86_64-w64-mingw32-gcc -Wa,-muse-unaligned-vector-move" \
#           --with-our-malloc --prefix=/path/to/fftw-win
#       make && make install
#
# Builds express8c_decode_c.exe and express8c_encode.exe. They are
# statically linked and need no DLLs beyond those of Windows.
#
# Environment: FT8_THREADS, CC and CFLAGS, as in build_linux.sh.
set -euo pipefail
cd "$(dirname "$0")"

FT8_THREADS="${FT8_THREADS:-4}"
OBJ=build_win

# the native compiler in an MSYS2 shell, the cross compiler elsewhere
if [ -z "${CC:-}" ]; then
    if command -v gcc >/dev/null 2>&1 && gcc -dumpmachine | grep -qi mingw; then CC=gcc
    else CC=x86_64-w64-mingw32-gcc; fi
fi
command -v "$CC" >/dev/null 2>&1 || {
    echo "no C compiler ($CC); see the top of build_windows.sh" >&2; exit 1; }

# MSYS2 shells set MINGW_PREFIX (/ucrt64, /mingw64). gcc there is a native
# Windows program that does not know such paths, so convert them.
FFTW_DIR="${FFTW_DIR:-${MINGW_PREFIX:-}}"
if [ -z "$FFTW_DIR" ] || [ ! -f "$FFTW_DIR/lib/libfftw3f.a" ]; then
    echo "no Windows FFTW (lib/libfftw3f.a) in '${FFTW_DIR}'." >&2
    echo "Install the fftw package or set FFTW_DIR; see the top of build_windows.sh" >&2
    exit 1
fi
if command -v cygpath >/dev/null 2>&1; then FFTW_DIR="$(cygpath -m "$FFTW_DIR")"; fi

CF="-DFT8_THREADS=$FT8_THREADS -std=gnu17 -ffp-contract=off -Wno-psabi ${CFLAGS:--O3 -fomit-frame-pointer} -I$FFTW_DIR/include"
LIBS="$FFTW_DIR/lib/libfftw3f.a -lm -lpthread -static"

# gcc for Windows does not keep 32-byte values aligned on the stack, but would
# address them as if it did; have the assembler use unaligned moves instead
if echo 'nop' | "$CC" -Wa,-muse-unaligned-vector-move -c -x assembler - -o /dev/null 2>/dev/null; then
    CF="$CF -Wa,-muse-unaligned-vector-move"
else
    echo "this assembler is too old for safe AVX2 code (binutils 2.38 or newer is needed)" >&2; exit 1
fi

. ./build_common.sh
build_all .exe
echo
echo "  express8c_decode_c.exe wavs\\240822_182015.wav 2"
echo "  examples\\kiwi-sdr-skimmer\\kiwi-sdr-skimmer.exe 14074"
