#!/bin/sh
# Build the hash-variants prototypes (header-only, no cltj headers). Usage: sh build.sh <out dir>
set -e
D=$(dirname "$0"); mkdir -p "$1"
for p in hv_real gen_keys hv_bench; do
  ${CXX:-g++} -std=c++17 -O3 -DNDEBUG -w -pthread "$D/$p.cpp" -o "$1/$p"
done
