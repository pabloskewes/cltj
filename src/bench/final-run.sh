#!/bin/bash
# Final runs of the paper, one after the other on an otherwise idle machine:
#   phase 1: Wikidata subset, 23 indices (original and improved CLTJ/xCLTJ, CLTJ-EF and xCLTJ-EF with
#            t = 2^6..2^16, H-CLTJ with t = 2^6..2^16 and no hashing), limits 1000 and none, 3 runs;
#   phase 2: full Wikidata, the 10 indices of the paper, same limits and runs.
# The queries are the 1295 of the log minus the 2 that time out in every index (lines 276 and 419).
# While it runs, the processes of other users above 50% CPU are logged every 5 minutes.
#
# Usage: src/bench/final-run.sh [phases="1 2"]      (run it with nohup; it can be resumed)
#
# Environment (defaults are the folders on shannon):
#   RUNS NEW UP UP_ORIG SUB FULL QS

set -e
PHASES=${1:-"1 2"}
RUNS=${RUNS:-$HOME/runs/final}
NEW=${NEW:-$HOME/hcltj-new/build/bench}
UP=${UP:-$HOME/cltj-ef-clock/build/bench}
UP_ORIG=${UP_ORIG:-$HOME/cltj-orig-clock/build/bench}
SUB=${SUB:-/home/jcazorla/wiki_dataset/wikidata-filtered-enumerated.dat}
FULL=${FULL:-/home/jcazorla/wiki_dataset/wikidata-enumerated.dat}
QS=${QS:-$HOME/cltj-ef-clock/Queries/Queries-bgps-limit1000.txt}
HERE=$(cd "$(dirname "$0")" && pwd)
mkdir -p "$RUNS"
log() { echo "[$(date '+%F %T')] $*"; }

# queries without the two that never finish
awk 'NR != 276 && NR != 419' "$QS" > "$RUNS/queries.txt"
[ "$(wc -l < "$RUNS/queries.txt")" -eq 1293 ] || { echo "expected 1293 queries" >&2; exit 1; }

# neighbors: other users' processes above 50% CPU, every 5 minutes, until this script ends
( while sleep 300; do
    echo "$(date '+%F %T') $(ps -eo user,psr,pcpu,comm --sort=-pcpu | awk -v me="$USER" '$1 != me && $3 > 50' | tr '\n' ';')"
  done ) >> "$RUNS/cpu-neighbors.log" 2>&1 &
NEIGH=$!
trap 'kill $NEIGH 2>/dev/null' EXIT

export NEW UP UP_ORIG
for P in $PHASES; do
    case $P in
    1)
        log "phase 1: Wikidata subset"
        VARIANTS="cltj-orig xcltj-orig cltj xcltj cltj-ef xcltj-ef hc-nohash" \
        THRESHOLDS="64 256 1024 4096 16384 65536" EF_THRESHOLDS="64 256 4096 16384 65536" \
            "$HERE/hcltj-compare.sh" "$RUNS/sub" "$SUB" "$RUNS/queries.txt" 3 "1000 0" 600
        ;;
    2)
        log "phase 2: full Wikidata"
        VARIANTS="cltj-orig xcltj-orig cltj xcltj cltj-ef-t4096 xcltj-ef xcltj-ef-t16384 hc-nohash" \
        THRESHOLDS="1024 65536" EF_THRESHOLDS="" \
            "$HERE/hcltj-compare.sh" "$RUNS/full" "$FULL" "$RUNS/queries.txt" 3 "1000 0" 600
        ;;
    esac
done
log "all phases done"
