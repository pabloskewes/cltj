import glob,re,math,statistics,sys
from collections import defaultdict
S='/tmp/claude-0/-home-claude/900f096a-381a-54f9-88a8-2e58a400c040/scratchpad'
R=S+'/full4/full/res'
src=open('/home/claude/pablo-cltj/src/bench/hcltj-compare.py').read(); exec(src.split('def main')[0])
Q=[l for i,l in enumerate(open(S+'/efclk/Queries/Queries-bgps-limit1000.txt').read().splitlines(),1) if i not in (276,419)]
TY=[qtype(q) for q in Q]
TO=594e9; MINT=1e5
N=17648271809/18.41
size={l.split()[0]:int(l.split()[1]) for l in open(R+'/sizes.txt')}
best=defaultdict(dict); cnt=defaultdict(dict); reps=defaultdict(int)
for f in glob.glob(R+'/*.L*.r*.txt'):
    v,L=re.match(r'(.+)\.L(\d+)\.r\d+\.txt$',f.split('/')[-1]).groups()
    d=load(f)
    if len(d)<1293: continue
    reps[(v,L)]+=1
    for q,(c,t) in d.items():
        best[(v,L)][q]=min(t,best[(v,L)].get(q,1<<62)); cnt[(v,L)][q]=c
for L in ('1000','0'):
    V=sorted(v for (v,l) in best if l==L)
    base=best[('xcltj',L)]
    fin=[q for q in range(1293) if all(best[(v,L)][q]<TO for v in V)]
    print('limit',L,'all-finished',len(fin))
    # result-count consistency
    bad=[(v,q) for v in V for q in fin if cnt[(v,L)][q]!=cnt[('xcltj',L)][q]]
    print(' count mismatches',len(bad),bad[:5])
    for v in V:
        b=best[(v,L)]
        f2=[q for q in fin if max(b[q],base[q])>=MINT]
        g={ty:math.exp(statistics.mean(math.log(b[q]/max(base[q],1)) for q in f2 if ty=='all' or TY[q]==ty)) for ty in ('I','II','III','all')}
        to=sum(1 for q in range(1293) if b[q]>=TO)
        avg=statistics.mean(min(b[q],600e9) for q in range(1293))/1e6
        avgf=statistics.mean(b[q] for q in fin)/1e6
        print(f"  {v:16s} {size[v]/N:6.2f}B/t geo all {g['all']:.3f} I {g['I']:.2f} II {g['II']:.2f} III {g['III']:.2f} n {len(f2)} TO {to} avg(cap) {avg:9.1f}ms avg(fin) {avgf:9.1f}ms reps {reps[(v,L)]}")
