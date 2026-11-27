import glob,re,math,statistics,sys
from collections import defaultdict,Counter
S='/tmp/claude-0/-home-claude/900f096a-381a-54f9-88a8-2e58a400c040/scratchpad'
W=sys.argv[1]; R=W+'/res'
src=open('/home/claude/pablo-cltj/src/bench/hcltj-compare.py').read(); exec(src.split('def main')[0])
Q=open(W+'/queries.txt').read().splitlines(); NQ=len(Q)
TY=[qtype(q) for q in Q]
print('NQ',NQ,Counter(TY),'patterns',sorted(Counter(q.count(' . ')+1 for q in Q).items()))
TO=594e9; MINT=float(sys.argv[2]) if len(sys.argv)>2 else 1e5; N=1026411897
size={l.split()[0]:int(l.split()[1]) for l in open(R+'/sizes.txt')}
best=defaultdict(dict); cnt=defaultdict(dict); reps=defaultdict(int)
for f in glob.glob(R+'/*.L*.r*.txt'):
    v,L=re.match(r'(.+)\.L(\d+)\.r\d+\.txt$',f.split('/')[-1]).groups()
    d=load(f)
    if len(d)<NQ: continue
    reps[(v,L)]+=1
    for q,(c,t) in d.items():
        best[(v,L)][q]=min(t,best[(v,L)].get(q,1<<62)); cnt[(v,L)][q]=c
for L in ('1000','0'):
    if ('xcltj',L) not in best: continue
    V=sorted(v for (v,l) in best if l==L); base=best[('xcltj',L)]
    fin=[q for q in range(NQ) if all(best[(v,L)][q]<TO for v in V)]
    print('limit',L,'all-finished',len(fin))
    bad=[(v,q,cnt[(v,L)][q],cnt[('xcltj',L)][q]) for v in V for q in fin if cnt[(v,L)][q]!=cnt[('xcltj',L)][q]]
    print(' count mismatches',len(bad),bad[:8])
    print(' xcltj median %.3f ms; >=0.1ms: %d'%(statistics.median(base.values())/1e6, sum(1 for q in fin if base[q]>=MINT)))
    for v in V:
        b=best[(v,L)]
        f2=[q for q in fin if max(b[q],base[q])>=MINT]
        g={ty:(math.exp(statistics.mean(xs)) if (xs:=[math.log(max(b[q],1)/max(base[q],1)) for q in f2 if ty=='all' or TY[q]==ty]) else float('nan')) for ty in ('I','II','III','all')}
        nt=Counter(TY[q] for q in f2)
        to=sum(1 for q in range(NQ) if b[q]>=TO)
        avgf=statistics.mean(b[q] for q in fin)/1e6
        slow=sum(1 for q in f2 if b[q]>=2*base[q]); s10=sum(1 for q in f2 if b[q]>=10*base[q])
        print(f"  {v:16s} {size[v]/N:6.2f}B/t geo all {g['all']:.3f} I {g['I']:.2f} II {g['II']:.2f} III {g['III']:.2f} n {len(f2)} {dict(nt)} TO {to} avg {avgf:8.2f}ms  >=2x {slow} >=10x {s10} reps {reps[(v,L)]}")
