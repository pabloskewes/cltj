#!/bin/bash
# EXP-028/02: hash and quotienting variants over the C3 hashed nodes and synthetic key sets, and their microbench.
set -o pipefail
W=~/tesis/worktrees/x008-explore-premix-k
B=$W/build/hash-variants
E=~/tesis/data/experiments/EXP-028-paper-hash-or-leap/02-hash-variants
K=~/tesis/data/experiments/EXP-028-paper-hash-or-leap/01-premix-k-peeling
LOCK=~/tesis/data/.measure.lock
KINDS=H,Hn,M3,S3,L3,L3n,L3s,L3r,T,T3
cd $E
log() { echo "$(date '+%F %T') $*" >> progress.log; }
mem() { while sleep 30; do echo "$(date '+%F %T') $(ps -C "$1" -o rss= | awk '{s+=$1} END {print s/1048576 " GB"}') load=$(cut -d' ' -f1 /proc/loadavg)"; done >> mem_$1.log; }

# build (not part of the run): cd $W && sh analysis/hash-variants/build.sh build/hash-variants
sha256sum $B/* > binaries.sha256
log "start hv_bench (flock -x) load=$(cut -d' ' -f1 /proc/loadavg)"
for w in 29 32; do for n in 1000000 16000000; do
  flock -x $LOCK $B/hv_bench $w $n 5 > hv_bench_w${w}_n${n}.txt 2>&1
done; done
log "done hv_bench"

log "start synthetic keys"
S=$E/synth; mkdir -p $S
$B/gen_keys $S/keys_u29_1M.bin unif 1000000 29 3 1
$B/gen_keys $S/keys_u29_4M.bin unif 4000000 29 3 2
$B/gen_keys $S/keys_u29_16M.bin unif 16000000 29 2 3
$B/gen_keys $S/keys_u29_40M.bin unif 40000000 29 1 4
$B/gen_keys $S/keys_u29_85M.bin unif 85000000 29 1 5
for kd in consec arith:3 near:2 near:10; do
  t=${kd/:/}
  $B/gen_keys $S/keys_${t}_4M.bin $kd 4000000 29 1 6
  $B/gen_keys $S/keys_${t}_40M.bin $kd 40000000 29 1 7
done
$B/gen_keys $S/keys_u22_1M.bin unif 1000000 22 3 8
$B/gen_keys $S/keys_u24_4M.bin unif 4000000 24 2 9
log "done synthetic keys"

log "start hv_real synth (flock -s)"
mem hv_real & MP=$!
{ time flock -s $LOCK $B/hv_real synth_w29.csv 24 600000000 $KINDS 32,29 200000 $S/keys_u29_*.bin \
    $S/keys_consec_*.bin $S/keys_arith3_*.bin $S/keys_near2_*.bin $S/keys_near10_*.bin ; } > synth_w29.log 2>&1
{ time flock -s $LOCK $B/hv_real synth_small_q.csv 24 600000000 $KINDS 22,24 200000 $S/keys_u22_1M.bin \
    $S/keys_u24_4M.bin ; } > synth_small_q.log 2>&1
log "done hv_real synth rc=$?"

log "start hv_real C3 (flock -s)"
{ time flock -s $LOCK $B/hv_real real.csv 24 600000000 $KINDS 32,29,paper 200000 \
    $K/keys_SPO_L2.bin $K/keys_SOP_L1.bin $K/keys_POS_L1.bin $K/keys_POS_L2.bin $K/keys_PSO_L1.bin $K/keys_OSP_L1.bin ; } \
    > real.log 2>&1
log "done hv_real C3 rc=$?"; kill $MP

python3 -I $W/analysis/hash-variants/hv_analyze.py real.csv $K/peel_real.csv > analyze_real.txt 2>&1
python3 -I $W/analysis/hash-variants/hv_analyze.py synth_w29.csv > analyze_synth_w29.txt 2>&1
python3 -I $W/analysis/hash-variants/hv_analyze.py synth_small_q.csv > analyze_synth_small_q.txt 2>&1
log "done analyze"
