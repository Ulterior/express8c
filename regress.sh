#!/bin/bash
# Part of express8c. License: GPL-3.0-only, see LICENSE; credits and additional terms: see NOTICE.
# regress.sh -- decode the 54 test recordings and compare every line with the
# references. Run this on every change; regress3.sh does the same at depth 3.
#
# goldens/ is the depth-2 output of the original express8 decoder, goldens3/ the
# depth-3 output of the byte-exact C port. The decoder now rounds differently in
# places and sorts equal values in another order (see OPTIMIZATIONS.md), so a file
# passes if messages, SNR, time, frequency and AP type are all the same, the sync
# strength is within 0.2 and the quality within 0.04. The files that are not
# byte-identical are listed.
set -uo pipefail
BIN="${BIN:-./express8c_decode_c}"
DIRS="${DIRS:-wavs contwav}"
DEPTH="${DEPTH:-2}"
REF=goldens; [ "$DEPTH" = 3 ] && REF=goldens3
T="$(mktemp -d)"; trap 'rm -rf "$T"' EXIT
same=0; close=0; fail=0
for w in $(for d in $DIRS; do ls "$d"/*.wav; done); do
  b=$(basename "$w" .wav)
  "$BIN" "$w" "$DEPTH" 2>/dev/null | tr -d '\r' | sed -E 's#^[^,]*/##' | grep -E '^[0-9]{6}_' > "$T/new"
  if cmp -s "$REF/$b.txt" "$T/new"; then same=$((same+1)); continue; fi
  if paste -d'|' "$REF/$b.txt" "$T/new" | awk -F'|' '
      function d(x,y){x-=y; return x<0?-x:x}
      { n=split($1,a,", "); m=split($2,b,", "); if(n!=9||m!=9) exit 1
        for(i=2;i<=8;i++) if(i!=4 && a[i]!=b[i]) exit 1
        if(d(a[4],b[4])>0.2001 || d(a[9],b[9])>0.0401) exit 1 }'; then close=$((close+1)); echo "sync or quality differs: $b"
  else fail=$((fail+1)); echo "FAIL $b:"; diff "$REF/$b.txt" "$T/new" | head; fi
done
echo "regress (depth $DEPTH): $same identical, $close differ slightly in sync or quality, $fail FAIL"
[ $fail -eq 0 ]
