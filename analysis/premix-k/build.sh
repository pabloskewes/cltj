#!/bin/sh
# Build the premix-k prototypes against a cltj checkout (this branch).
# Usage: sh analysis/premix-k/build.sh <cltj checkout> <out dir>
set -e
W=$1; OUT=$2; D=$(dirname "$0"); mkdir -p "$OUT"
for p in peel_synth peel_real; do
  ${CXX:-clang++} -std=c++17 -O3 -DNDEBUG -DENABLE_LOGGING=0 -w -I"$W/include" -I"$W/lib/fastmod/include" -I"$W/lib/hybridBV/include" \
    -I"$HOME/include" -L"$HOME/lib" "$D/$p.cpp" -lsdsl -o "$OUT/$p"
done
${CXX:-clang++} -std=c++17 -O3 -w "$D/peel_ab.cpp" -o "$OUT/peel_ab"
${CXX:-clang++} -std=c++17 -O3 -w "$D/extract_nodes.cpp" -o "$OUT/extract_nodes"
for p in mixer_check mixer_bench; do
  ${CXX:-clang++} -std=c++17 -O3 -DNDEBUG -w -I"$W/include" "$D/$p.cpp" -o "$OUT/$p"
done
