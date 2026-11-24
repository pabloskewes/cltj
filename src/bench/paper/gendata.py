# Summaries of the final run (Wikidata subset) -> paperdata4.json
import glob, re, math, json, statistics, sys
from collections import defaultdict
S='/tmp/claude-0/-home-claude/900f096a-381a-54f9-88a8-2e58a400c040/scratchpad'
R=sys.argv[1] if len(sys.argv)>1 else S+'/fin/sub/res'
src=open('/home/claude/pablo-cltj/src/bench/hcltj-compare.py').read(); exec(src.split('def main')[0])
Q=[l for i,l in enumerate(open(S+'/efclk/Queries/Queries-bgps-limit1000.txt').read().splitlines(),1) if i not in (276,419)]
assert len(Q)==1293
TY=[qtype(q) for q in Q]
N=81426573; TO=594e9; MINT=1e5
size={l.split()[0]:int(l.split()[1])/N for l in open(R+'/sizes.txt')}
best=defaultdict(dict); reps=defaultdict(int)
for f in glob.glob(R+'/*.L*.r*.txt'):
    m=re.match(r'(.+)\.L(\d+)\.r\d+\.txt$',f.split('/')[-1]); v,L=m.group(1),m.group(2)
    d=load(f)
    if len(d)<1293: continue
    reps[(v,L)]+=1
    for q,(c,t) in d.items():
        b=best[(v,L)]; b[q]=min(t,b.get(q,1<<62))
out={'size':size,'reps':{f'{v}.L{L}':n for (v,L),n in reps.items()}}
for L in ('0','1000'):
    if ('xcltj',L) not in best: continue
    V=sorted(v for (v,l) in best if l==L)
    fin=[q for q in range(1293) if all(best[(v,L)].get(q,1<<62)<TO for v in V)]
    # only the queries that take at least MINT ns in the median variant: below that, per-process
    # effects of 1-2 us make the ratios noise
    allfin=fin
    base=best[('xcltj',L)]
    o={}
    for v in V:
        b=best[(v,L)]; x={}
        # the ratio of a query counts only if this variant or xcltj takes at least MINT ns
        fin=[q for q in allfin if max(b[q],base[q])>=MINT]
        x['n']=len(fin); x['types']={ty:sum(1 for q in fin if TY[q]==ty) for ty in ('I','II','III')}
        for ty in ('I','II','III','all'):
            qs=[q for q in fin if ty=='all' or TY[q]==ty]
            x[ty]=math.exp(sum(math.log(max(b[q],1)/max(base[q],1)) for q in qs)/len(qs))
        x['med']=statistics.median(b[q] for q in allfin)/1000
        x['timeouts']=sum(1 for q in range(1293) if b.get(q,1<<62)>=TO)
        o[v]=x
    o['_fin']=len(allfin); o['_variants']=V
    out[L]=o
json.dump(out,open(S+'/paperdata4.json','w'),indent=1)
for L in [l for l in ('0','1000') if l in out]:
    print('limit',L,'fin',out[L]['_fin'])
    for v in out[L]['_variants']:
        x=out[L][v]; print(f"  {v:18s} {size[v]:6.2f}  I {x['I']:.3f} II {x['II']:.3f} III {x['III']:.3f} all {x['all']:.3f} med {x['med']:.1f} n {x['n']} {x['types']} TO {x['timeouts']} reps {out['reps'][v+'.L'+L]}")
