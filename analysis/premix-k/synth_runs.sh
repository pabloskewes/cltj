#!/bin/sh
# Synthetic peeling runs (q sweep, c sweep, eps sweep, structured keys). Usage: sh synth_runs.sh <bin dir> <results dir>
B=$1; R=$2; mkdir -p "$R"
# 1. residual vs Q = 2^w / p, linear family (one mixer) vs one mixer per segment vs fully random; retry 0, c = 1.25
{
for n in 1000000 4000000 16000000; do
  for w in 20 21 22 23 24 25 26 27 28 29 30 31 32; do
    U=$(echo "2^$w" | bc); [ "$U" -lt $((n + n / 20)) ] && continue
    "$B/peel_ab" $n $w 1.25 lin 3 1
    "$B/peel_ab" $n $w 1.25 lin3 2 1
    [ $n -eq 1000000 ] && "$B/peel_ab" $n $w 1.25 rnd 2 1
  done
done
"$B/peel_ab" 1000000 22 1.25 lin 2 4   # a_j, b_j do not change the peeled count
} > "$R/q_sweep.txt" 2>&1
# 2. structured key sets through the real MPHF (retries, fallback, contains, reconstruction)
{
for n in 1000000 10000000; do
  for fam in "consec 12345678" "arith 3" "arith 1024" "near 2" "near 3" "near 10" "near 100" "random 29"; do
    set -- $fam
    for m in p32 w29 range paper paperrange; do
      U=$(( n * $2 )); [ "$1" = near ] && [ $m != p32 ] && [ $(( n * $2 / 2 )) -ge 536870912 ] && continue
      [ "$1" = arith ] && [ $(( 1000 + n * $2 )) -ge 4294967296 ] && continue   # would wrap around 2^32
      [ "$1" = arith ] && [ $(( 1000 + n * $2 )) -ge 536870912 ] && [ $m = w29 -o $m = paper ] && continue
      "$B/peel_synth" $1 $n $2 $m 1
    done
  done
done
"$B/peel_synth" consec 1048576 0 range 1
"$B/peel_synth" consec 1048000 0 range 1
} > "$R/structured.txt" 2>&1
