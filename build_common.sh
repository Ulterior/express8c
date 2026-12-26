# Part of express8c. License: GPL-3.0-only, see LICENSE; credits and additional terms: see NOTICE.
# build_common.sh — the compile and link steps shared by build_linux.sh and
# build_windows.sh, which set CC, CF, LIBS and OBJ and then source this file.

DECODER="decode_main decode_ft8 spectrogram"
KIWI="websocket kiwi raspberrypi_kiwi"      # Linux only
KIWI_DIR=examples/raspberrypi-kiwi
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
    for f in $(printf '%s\n' $DECODER $ENCODER | sort -u); do
        "$CC" $CF -c "$f.c" -o "$OBJ/$f.o"
    done
    link() { local out="$1"; shift; "$CC" $(printf "$OBJ/%s.o " "$@") $core -o "$out" $LIBS; echo "built $out"; }
    link "express8c_decode_c$1" $DECODER
    link "express8c_encode$1"   $ENCODER
    [ "$1" = .exe ] && return
    for f in $KIWI; do "$CC" $CF -c "$KIWI_DIR/$f.c" -o "$OBJ/$f.o"; done
    # never static: looking up names needs the C library of the system it runs on
    LIBS="${LIBS//-static/}" link "$KIWI_DIR/raspberrypi-kiwi" $KIWI decode_ft8 wav_write
}
