#!/bin/bash
# Part of express8c. License: GPL-3.0-only, see LICENSE; credits and additional terms: see NOTICE.
# build_linux.sh — build the FT8 decoder and encoder.
#
#   sudo apt-get install gcc                   (Debian, Ubuntu)
#   git submodule update --init
#   ./build_linux.sh
#
# Builds express8c_decode_c and express8c_encode.
#
# Environment:
#   FT8_THREADS=N   decoder threads (default 2, like the cores of the board). 1 builds without threading.
#                   At run time FT8_NTHREADS=1..N selects fewer.
#   CC, CFLAGS      compiler and optimisation flags (default gcc, -O3)
set -euo pipefail
cd "$(dirname "$0")"

CC="${CC:-gcc}"
FT8_THREADS="${FT8_THREADS:-2}"
OBJ=build
CF="-DFT8_THREADS=$FT8_THREADS -std=gnu17 -ffp-contract=off -Wno-psabi ${CFLAGS:--O3 -fomit-frame-pointer}"
LIBS="-lm -lpthread"

command -v "$CC" >/dev/null 2>&1 || { echo "no C compiler ($CC): apt-get install gcc" >&2; exit 1; }

. ./build_common.sh
build_all ""
echo
echo "  ./express8c_decode_c wavs/240822_182015.wav 2"
echo "  ./regress.sh"
