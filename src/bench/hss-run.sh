#!/bin/bash
# Rerun of H-CLTJ with Pablo's two query-time fixes (LTJ26_MIXED_MIN: the smallest list produces the
# candidates; LTJ26_SORTED_SCAN: candidates sorted before descending when the next step switches
# tries), binary bench-query-hcltj-c-rb-ss, on the H-CLTJ indices already built by the final runs.
# The new variants are hcss-t<N>; hcnm-t1024 is the same with the native modulo (A/B of FastMod).
#
#   1. Wikidata subset: hcss with t = 2^10..2^16, hcnm-t1024; limits 1000 and none, 3 runs
#   2. DBpedia (one query per template): hcss-t1024 and -t65536; limit 1000 x3, no limit x1
#   3. full Wikidata: hcss-t1024 and -t65536; limit 1000 x3, no limit x1
#
# Usage: nohup src/bench/hss-run.sh [phases="1 2 3"] > ~/runs/hss-run.log 2>&1 &
# Environment: NEW (folder with bench-query-hcltj-c-rb-ss and -ss-nm), RUNS, SUB, FULL, DBP
set -e
PHASES=${1:-"1 2 3"}
RUNS=${RUNS:-$HOME/runs}
NEW=${NEW:-$HOME/hcltj-ss/build/bench}
SUB=${SUB:-/home/jcazorla/wiki_dataset/wikidata-filtered-enumerated.dat}
FULL=${FULL:-/home/jcazorla/wiki_dataset/wikidata-enumerated.dat}
DBP=${DBP:-$HOME/dbpedia}
HERE=$(cd "$(dirname "$0")" && pwd)
log() { echo "[$(date '+%F %T')] $*"; }
for b in bench-query-hcltj-c-rb-ss bench-query-hcltj-c-rb-ss-nm; do
    [ -x "$NEW/$b" ] || { echo "missing $NEW/$b" >&2; exit 1; }
done
export NEW
cmp() {  # work dataset queries reps limits thresholds tag suffix
    VARIANTS=none THRESHOLDS="$6" EF_THRESHOLDS="" HC_TAG="$7" HC_QSUFFIX="$8" \
        "$HERE/hcltj-compare.sh" "$1" "$2" "$3" "$4" "$5" 600
}
for P in $PHASES; do
    case $P in
    1) log "phase 1: Wikidata subset"
       cmp "$RUNS/final/sub" "$SUB" "$RUNS/final/queries.txt" 3 "1000 0" "1024 4096 16384 65536" hcss -ss
       cmp "$RUNS/final/sub" "$SUB" "$RUNS/final/queries.txt" 3 "1000 0" "1024" hcnm -ss-nm ;;
    2) log "phase 2: DBpedia"
       cmp "$RUNS/dbpedia" "$DBP/triples.txt" "$DBP/queries-tmpl.txt" 3 "1000" "1024 65536" hcss -ss
       cmp "$RUNS/dbpedia" "$DBP/triples.txt" "$DBP/queries-tmpl.txt" 1 "0" "1024 65536" hcss -ss ;;
    3) log "phase 3: full Wikidata"
       cmp "$RUNS/final/full" "$FULL" "$RUNS/final/queries.txt" 3 "1000" "1024 65536" hcss -ss
       cmp "$RUNS/final/full" "$FULL" "$RUNS/final/queries.txt" 1 "0" "1024 65536" hcss -ss ;;
    esac
done
log "all phases done"
