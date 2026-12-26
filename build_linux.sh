#!/bin/bash
# Part of express8c. License: GPL-3.0-only, see LICENSE; credits and additional terms: see NOTICE.
# build_linux.sh — build the FT8 decoder and encoder.
#
#   sudo apt-get install gcc libfftw3-dev      (Debian, Ubuntu)
#   ./build_linux.sh
#
# Builds express8c_decode_c, express8c_encode and examples/raspberrypi-kiwi/raspberrypi-kiwi.
#
# Environment:
#   FT8_THREADS=N   decoder threads (default 4). 1 builds without threading.
#                   At run time FT8_NTHREADS=1..N selects fewer.
#   CC, CFLAGS      compiler and optimisation flags (default gcc, -O3)
#   FFTW_DIR        an FFTW outside the system paths, with include/ and lib/
#   LDFLAGS         linker flags, for example -static
set -euo pipefail
cd "$(dirname "$0")"

CC="${CC:-gcc}"
FT8_THREADS="${FT8_THREADS:-4}"
OBJ=build
CF="-DFT8_THREADS=$FT8_THREADS -std=gnu17 -ffp-contract=off -Wno-psabi ${CFLAGS:--O3 -fomit-frame-pointer}"
LIBS="-lfftw3f -lm -lpthread ${LDFLAGS:-}"
if [ -n "${FFTW_DIR:-}" ]; then
    CF="$CF -I$FFTW_DIR/include"
    LIBS="-L$FFTW_DIR/lib $LIBS"
fi

command -v "$CC" >/dev/null 2>&1 || { echo "no C compiler ($CC): apt-get install gcc" >&2; exit 1; }
# shellcheck disable=SC2086
echo '#include <fftw3.h>' | "$CC" $CF -E -x c - >/dev/null 2>&1 || {
    echo "fftw3.h not found: apt-get install libfftw3-dev, or set FFTW_DIR" >&2; exit 1; }

. ./build_common.sh
build_all ""
echo
echo "  ./express8c_decode_c wavs/240822_182015.wav 2"
echo "  ./regress.sh"
echo "  examples/raspberrypi-kiwi/raspberrypi-kiwi 14074"
