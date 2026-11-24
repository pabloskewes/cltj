#!/bin/bash
set -e
PHASES=${1:-"1 2"}
RUNS=${RUNS:-$HOME/runs/final}
NEW=${NEW:-$HOME/hcltj-new/build/bench}
UP=${UP:-$HOME/cltj-ef-clock/build/bench}
UP_ORIG=${UP_ORIG:-$HOME/cltj-orig-clock/build/bench}
SUB=${SUB:-/home/jcazorla/wiki_dataset/wikidata-filtered-enumerated.dat}
FULL=${FULL:-/home/jcazorla/wiki_dataset/wikidata-enumerated.dat}
HERE=$(cd "$(dirname "$0")" && pwd)
log() { echo "[$(date '+%F %T')] $*"; }
[ "$(wc -l < "$RUNS/queries.txt")" -eq 1293 ] || { echo "expected 1293 queries" >&2; exit 1; }
( while sleep 300; do
    echo "$(date '+%F %T') $(ps -eo user,psr,pcpu,comm --sort=-pcpu | awk -v me="$USER" '$1 != me && $3 > 50' | tr '\n' ';')"
  done ) >> "$RUNS/cpu-neighbors.log" 2>&1 &
NEIGH=$!; trap 'kill $NEIGH 2>/dev/null' EXIT
export NEW UP UP_ORIG
for P in $PHASES; do
  case $P in
  1) log "phase 1: subset"
     VARIANTS="cltj-orig xcltj-orig cltj xcltj cltj-ef cltj-ef-t4096 cltj-ef-t16384 cltj-ef-t65536 xcltj-ef xcltj-ef-t4096 xcltj-ef-t16384 xcltj-ef-t65536" \
     THRESHOLDS="" EF_THRESHOLDS="" "$HERE/hcltj-compare.sh" "$RUNS/sub" "$SUB" "$RUNS/queries.txt" 3 "1000 0" 600 ;;
  2) log "phase 2: full"
     VARIANTS="cltj-orig xcltj-orig cltj xcltj cltj-ef-t4096 xcltj-ef xcltj-ef-t4096 xcltj-ef-t16384 hc-nohash" \
     THRESHOLDS="1024 65536" EF_THRESHOLDS="" "$HERE/hcltj-compare.sh" "$RUNS/full" "$FULL" "$RUNS/queries.txt" 3 "1000 0" 600 ;;
  esac
done
log "all phases done"
