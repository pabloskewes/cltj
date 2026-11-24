#!/bin/bash
# DBpedia 2016-04 (LSQ sample): waits for final-run2.sh, then builds and runs the indices of the paper.
set -e
log() { echo "[$(date '+%F %T')] $*"; }
HERE=$(cd "$(dirname "$0")" && pwd)
W=$HOME/runs/dbpedia; D=$HOME/dbpedia
mkdir -p $W
while pgrep -u $USER -f final-run2.sh > /dev/null; do sleep 600; done
log "final-run2 done; starting DBpedia"
[ -s $D/triples.txt ] || zstd -d -T8 $D/triples.txt.zst -o $D/triples.txt
export NEW=$HOME/hcltj-new/build/bench UP=$HOME/cltj-ef-clock/build/bench UP_ORIG=$HOME/cltj-orig-clock/build/bench
( while sleep 300; do
    echo "$(date '+%F %T') $(ps -eo user,psr,pcpu,comm --sort=-pcpu | awk -v me="$USER" '$1 != me && $3 > 50' | tr '\n' ';')"
  done ) >> $W/cpu-neighbors.log 2>&1 &
NEIGH=$!; trap 'kill $NEIGH 2>/dev/null' EXIT
VARIANTS="cltj-orig xcltj-orig cltj xcltj cltj-ef-t4096 xcltj-ef xcltj-ef-t16384 hc-nohash" \
THRESHOLDS="1024 65536" EF_THRESHOLDS="" \
  "$HERE/hcltj-compare.sh" $W $D/triples.txt $D/queries-sample.txt 3 "1000 0" 600
log "DBpedia done"
