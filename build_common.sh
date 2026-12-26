# Part of express8c. License: GPL-3.0-only, see LICENSE; credits and additional terms: see NOTICE.
# build_common.sh — the compile and link steps shared by build_linux.sh and
# build_windows.sh, which set CC, CF, LIBS and OBJ and then source this file.

# the FFT library, a submodule: single precision, plain C
PFFFT=third_party/pffft
CF="$CF -I$PFFFT/include/pffft -DPFFFT_STATIC_DEFINE -DPFFFT_SIMD_DISABLE -DPFFFT_COMMON_NO_DOUBLE"
[ -f "$PFFFT/src/pffft.c" ] || { echo "PFFFT is missing: git submodule update --init" >&2; exit 1; }

DECODER="decode_main decode_ft8 spectrogram"
ENCODER="encode_main encode_ft8 gen_ft8_wrapper options wav_write decode_ft8"

# shellcheck disable=SC2086,SC2154    # CF and LIBS hold several words
build_all() {   # build_all <executable suffix>
    local f core="" main
    rm -rf "$OBJ"; mkdir -p "$OBJ/csrc"
    echo "compiling with $CC, FT8_THREADS=$FT8_THREADS"
    for f in csrc/*.c; do
        "$CC" $CF -c "$f" -o "$OBJ/${f%.c}.o"
        core="$core $OBJ/${f%.c}.o"
    done
    for f in pffft pffft_common; do
        "$CC" $CF -w -c "$PFFFT/src/$f.c" -o "$OBJ/$f.o"
        core="$core $OBJ/$f.o"
    done
    for f in $(printf '%s\n' $DECODER $ENCODER | sort -u); do
        "$CC" $CF -c "$f.c" -o "$OBJ/$f.o"
    done
    link() { local out="$1"; shift; "$CC" $(printf "$OBJ/%s.o " "$@") $core -o "$out" $LIBS; echo "built $out"; }
    link "express8c_decode_c$1" $DECODER
    link "express8c_encode$1"   $ENCODER
}
