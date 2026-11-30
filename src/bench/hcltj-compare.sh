#!/bin/bash
# H-CLTJ (this tree, with and without hashing) vs. Pablo's original H-CLTJ vs. CLTJ, xCLTJ,
# CLTJ-EF and xCLTJ-EF (adriangbrandon/cltj with the level-width and EF patches).
#
# Usage:
#   src/bench/hcltj-compare.sh <work> <dataset> <queries> [reps=3] [limits="1000 0"] [timeout=600]
#
#   <work>     a folder of yours; everything (indices, logs, results) is written there and nowhere
#              else. The dataset is only read, through a symlink <work>/data.txt.
#   <dataset>  triples "s p o" per line; <queries> one query per line
#   limits     a limit of 0 means all the results (bounded by the timeout)
#
# Environment (folders with the binaries; a variant whose binaries are missing is skipped):
#   NEW   build-hcltj-c-rb and bench-query-hcltj-c-rb of this tree   (default ./build/bench)
#   ORIG  the same two binaries built from Pablo's branch, unpatched   (default: unset, skipped)
#   UP    build-{cltj,xcltj,cltj-ef,xcltj-ef} and bench-query-{...} of the patched upstream tree
#   THRESHOLD   min. children to hash a node (default 1000)
#   THRESHOLDS  extra thresholds to try, e.g. "100 300 3000 10000 100000"; each one adds a
#               variant hc-t<N> (index <work>/data.txt.hcltj-t<N>) to the ones being run
#   EF_THRESHOLDS  Elias-Fano thresholds to try besides 1024, e.g. "64 256 4096 16384 65536";
#               each adds cltj-ef-t<N> and xcltj-ef-t<N> (binaries build-/bench-query-{x,}cltj-ef-t<N>
#               in UP, compiled with CLTJ_EF_LONG=N)
#   NUMA        command prefix for builds and queries, e.g. "numactl --cpunodebind=0 --membind=0"
#               (pins each process and its memory to one socket, so that runs on a multi-socket
#               machine do not differ by where the index happens to be allocated)
#   UP_ORIG     build-{cltj,xcltj} and bench-query-{cltj,xcltj} of the original upstream tree,
#               for the variants cltj-orig and xcltj-orig
#   HC_TAG, HC_QSUFFIX  run the hc-t<N> indices (which must already exist) with the query binary
#               bench-query-hcltj-c-rb<HC_QSUFFIX> (e.g. -ss), as variants <HC_TAG>-t<N> (e.g. hcss)
#   VARIANTS    subset to run, among: hc hc-nohash hc-orig cltj xcltj cltj-ef xcltj-ef cltj-orig
#               xcltj-orig cltj-ef-t<N> xcltj-ef-t<N>
#
# Indices already present in <work> are reused (delete them to rebuild). Results go to
# <work>/res/<variant>.L<limit>.r<rep>.txt, one line "query;results;nanoseconds" per query;
# the repetitions are interleaved across variants. Summarize with hcltj-compare.py.

set -e
if [ $# -lt 3 ]; then sed -n 2,34p "$0"; exit 1; fi
WORK=$1; DATA=$2; QUERIES=$3
REPS=${4:-3}; LIMITS=${5:-"1000 0"}; TIMEOUT=${6:-600}
NEW=${NEW:-./build/bench}; THRESHOLD=${THRESHOLD:-1000}
VARIANTS=${VARIANTS:-"hc hc-nohash hc-orig cltj xcltj cltj-ef xcltj-ef"}
log() { echo "[$(date '+%F %T')] $*"; }
TIMEV=""; [ -x /usr/bin/time ] && TIMEV="/usr/bin/time -v"  # peak memory of the builds, if available

[ -f "$DATA" ] || { echo "No dataset $DATA" >&2; exit 1; }
[ -f "$QUERIES" ] || { echo "No queries $QUERIES" >&2; exit 1; }
mkdir -p "$WORK/res" "$WORK/logs"
# Never resolve the dataset path: its real folder may belong to someone else. The upstream
# builders write <input>.<ext> next to the input, so they get the symlink inside <work>.
[ -e "$WORK/data.txt" ] || ln -s "$(cd "$(dirname "$DATA")" && pwd)/$(basename "$DATA")" "$WORK/data.txt"
IN="$WORK/data.txt"
cp "$QUERIES" "$WORK/queries.txt"

# variant -> query binary and index
declare -A QBIN IDX
want() { [[ " $VARIANTS " == *" $1 "* ]]; }

build_hc() {  # name bindir index extra-args...
    local name=$1 dir=$2 idx=$3; shift 3
    if [ ! -x "$dir/build-hcltj-c-rb" ] || [ ! -x "$dir/bench-query-hcltj-c-rb" ]; then
        log "skip $name: no binaries in '$dir'"; return 0
    fi
    if [ ! -f "$idx" ]; then
        log "build $name -> $idx"
        $TIMEV $NUMA "$dir/build-hcltj-c-rb" "$IN" -o "$idx" "$@" > "$WORK/logs/build-$name.log" 2>&1
    fi
    QBIN[$name]="$dir/bench-query-hcltj-c-rb"; IDX[$name]="$idx"
}

want hc && build_hc hc "$NEW" "$IN.hcltj" -t "$THRESHOLD"
for T in $THRESHOLDS; do
    VARIANTS="$VARIANTS hc-t$T"
    build_hc "hc-t$T" "$NEW" "$IN.hcltj-t$T" -t "$T"
done
if [ -n "$HC_TAG" ]; then
    for T in $THRESHOLDS; do
        V="$HC_TAG-t$T"; VARIANTS="${VARIANTS/ hc-t$T/} $V"
        if [ -f "$IN.hcltj-t$T" ] && [ -x "$NEW/bench-query-hcltj-c-rb$HC_QSUFFIX" ]; then
            QBIN[$V]="$NEW/bench-query-hcltj-c-rb$HC_QSUFFIX"; IDX[$V]="$IN.hcltj-t$T"
        else log "skip $V: no index $IN.hcltj-t$T or no binary bench-query-hcltj-c-rb$HC_QSUFFIX"; fi
        unset "QBIN[hc-t$T]"
    done
fi
want hc-nohash && build_hc hc-nohash "$NEW" "$IN.hcltj-nohash" -t 4000000000
if want hc-orig; then
    if [ -n "$ORIG" ]; then build_hc hc-orig "$ORIG" "$IN.hcltj-orig" -t "$THRESHOLD"; else log "skip hc-orig: ORIG unset"; fi
fi
for N in $EF_THRESHOLDS; do VARIANTS="$VARIANTS cltj-ef-t$N xcltj-ef-t$N"; done
for V in $VARIANTS; do
    case $V in cltj|xcltj|cltj-ef|xcltj-ef|cltj-ef-t*|xcltj-ef-t*) ;; *) continue ;; esac
    if [ -z "$UP" ] || [ ! -x "$UP/build-$V" ] || [ ! -x "$UP/bench-query-$V" ]; then
        log "skip $V: no binaries in UP='$UP'"; continue
    fi
    if [ ! -f "$IN.$V" ]; then
        log "build $V -> $IN.$V"
        $TIMEV $NUMA "$UP/build-$V" "$IN" > "$WORK/logs/build-$V.log" 2>&1
    fi
    QBIN[$V]="$UP/bench-query-$V"; IDX[$V]="$IN.$V"
done

# Original CLTJ/xCLTJ (another build folder, UP_ORIG): their builders also write <input>.cltj and
# <input>.xcltj, so they get their own symlink to the dataset in <work>/orig.
for V in $VARIANTS; do
    case $V in cltj-orig|xcltj-orig) ;; *) continue ;; esac
    B=${V%-orig}
    if [ -z "$UP_ORIG" ] || [ ! -x "$UP_ORIG/build-$B" ] || [ ! -x "$UP_ORIG/bench-query-$B" ]; then
        log "skip $V: no binaries in UP_ORIG='$UP_ORIG'"; continue
    fi
    mkdir -p "$WORK/orig"
    [ -e "$WORK/orig/data.txt" ] || ln -s "$(readlink "$IN")" "$WORK/orig/data.txt"
    if [ ! -f "$WORK/orig/data.txt.$B" ]; then
        log "build $V -> $WORK/orig/data.txt.$B"
        $TIMEV $NUMA "$UP_ORIG/build-$B" "$WORK/orig/data.txt" > "$WORK/logs/build-$V.log" 2>&1
    fi
    QBIN[$V]="$UP_ORIG/bench-query-$B"; IDX[$V]="$WORK/orig/data.txt.$B"
done

log "variants: ${!QBIN[*]}${NUMA:+ (prefix: $NUMA)}"
# sizes.txt keeps the variants of earlier runs in the same <work>
{ for V in "${!QBIN[@]}"; do echo "$V $(stat -c %s "${IDX[$V]}")"; done
  [ -f "$WORK/res/sizes.txt" ] && cat "$WORK/res/sizes.txt"; } | sort -u -k1,1 > "$WORK/res/sizes.txt.new"
mv "$WORK/res/sizes.txt.new" "$WORK/res/sizes.txt"
for L in $LIMITS; do
    for r in $(seq 1 "$REPS"); do
        for V in $VARIANTS; do
            [ -n "${QBIN[$V]}" ] || continue
            OUTF="$WORK/res/$V.L$L.r$r.txt"
            if [ -s "$OUTF" ] && grep -q '^DONE$' "$OUTF"; then continue; fi
            log "run $V limit=$L rep=$r"
            $NUMA "${QBIN[$V]}" "${IDX[$V]}" "$WORK/queries.txt" "$L" star "$TIMEOUT" > "$OUTF.tmp" 2> "$WORK/logs/$V.L$L.r$r.err" || true
            echo DONE >> "$OUTF.tmp"; mv "$OUTF.tmp" "$OUTF"
        done
    done
done
log "done; summarize with: python3 $(dirname "$0")/hcltj-compare.py $WORK"
