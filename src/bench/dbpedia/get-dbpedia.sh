#!/bin/bash
# Downloads the English core of a DBpedia snapshot and the LSQ 2.0 DBpedia query log, and builds
# triples.txt, nodes.dict, preds.dict and queries.txt for the CLTJ benchmarks.
#
# Usage: get-dbpedia.sh <workdir> [step]     steps: list, download, triples, lsq, queries (default: all)
#
# Environment:
#   COLLECTION  Databus collection (default: the first of dbpedia-snapshot-2022-12, -2022-09, -2022-03 found)
#   ARTIFACTS   regexp of the artifacts to keep (default below)
#   LITERALS    set to "no" to drop triples whose object is a literal
#   MAXQ        keep a random sample of at most MAXQ queries (default 0 = all)
# Needs: curl, wget, lbzip2 (or bzip2), g++, python3 with rdflib (pip install rdflib).
# Disk: ~30 GB of downloads, ~100 GB while building. RAM: ~60 GB for nt2ids on the full core.
set -e
W=${1:?workdir}; STEP=${2:-all}
HERE=$(cd "$(dirname "$0")" && pwd)
ARTIFACTS=${ARTIFACTS:-'/(instance-types|mappingbased-objects|mappingbased-literals|infobox-properties|labels|categories|redirects|disambiguations|persondata|geo-coordinates|homepages)/'}
BZ=$(command -v lbzip2 || command -v pbzip2 || echo bzip2)
mkdir -p "$W/dl" "$W/out"
log() { echo "[$(date '+%F %T')] $*"; }
step() { [ "$STEP" = all ] || [ "$STEP" = "$1" ]; }

if step list || step download; then
    if [ ! -s "$W/files.txt" ]; then
        for C in ${COLLECTION:-latest-core}; do
            Q=$(curl -sfL -H "Accept: text/sparql" "https://databus.dbpedia.org/dbpedia/collections/$C") || continue
            [ -n "$Q" ] || continue
            curl -sf -H "Accept: text/csv" --data-urlencode "query=$Q" https://databus.dbpedia.org/sparql \
                | tail -n +2 | tr -d '"\r' > "$W/all-files.txt"
            [ -s "$W/all-files.txt" ] && { echo "$C" > "$W/collection.txt"; break; }
        done
        [ -s "$W/all-files.txt" ] || { echo "could not read any collection" >&2; exit 1; }
        grep -E "$ARTIFACTS" "$W/all-files.txt" | grep -E 'lang=en[^/]*\.ttl\.bz2$' \
            | grep -v -E 'disjoint|_wkd_uris|_lhd' > "$W/files.txt"
    fi
    log "collection $(cat "$W/collection.txt"): $(wc -l < "$W/files.txt") files (list in $W/files.txt)"
    sed 's,.*/,  ,' "$W/files.txt"
fi

if step download; then
    log "downloading"
    (cd "$W/dl" && wget -q -c -i "$W/files.txt")
    du -sh "$W/dl"
fi

if step triples; then
    g++ -O3 -std=c++17 -o "$W/nt2ids" "$HERE/nt2ids.cpp"
    log "building triples"
    $BZ -dc "$W"/dl/*.ttl.bz2 | "$W/nt2ids" "$W/out" ${LITERALS:+$([ "$LITERALS" = no ] && echo --no-literals)} 2>&1 | tee "$W/triples.log"
    log "triples done: $(wc -l < "$W/out/triples.txt") triples"
fi

if step lsq; then
    log "downloading the LSQ 2.0 DBpedia dump"
    mkdir -p "$W/lsq"
    (cd "$W/lsq" && wget -q -c -r -np -nd -A '*dbpedia*' -R 'index.html*' https://hobbitdata.informatik.uni-leipzig.de/lsqv2/dumps/)
    ls -lh "$W/lsq"
fi

if step queries; then
    log "extracting queries"
    F=$(ls "$W"/lsq/*dbpedia* | head -1)
    case $F in *.bz2) D="$BZ -dc";; *.gz) D="gzip -dc";; *.xz) D="xz -dc";; *) D=cat;; esac
    $D "$F" | python3 "$HERE/lsq2bgps.py" extract > "$W/queries.sparql"
    python3 "$HERE/lsq2bgps.py" convert "$W/out" "$W/queries.sparql" "$(nproc)" 1 "${MAXQ:-0}"
    log "done: $W/out/triples.txt and $W/out/queries.txt"
fi
