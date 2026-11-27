import sys,math,statistics
from collections import defaultdict,Counter
exec(open('/tmp/claude-0/-home-claude/900f096a-381a-54f9-88a8-2e58a400c040/scratchpad/dbpan.py').read().split("for L in ('1000','0')")[0])
def tmpl(q):
    out=[]
    for t in q.split(' . '):
        s,p,o=t.split()
        out.append(' '.join([s if s[0]=='?' else 'C', p, o if o[0]=='?' else 'C']))
    return ' . '.join(out)
TM=[tmpl(q) for q in Q]
print('templates',len(set(TM)),'singletons',sum(1 for t,n in Counter(TM).items() if n==1))
for L in ('1000','0'):
    V=sorted(v for (v,l) in best if l==L); base=best[('xcltj',L)]
    fin=[q for q in range(NQ) if all(best[(v,L)][q]<TO for v in V)]
    for M in (1e5,1e6):
        print('limit',L,'min',M/1e6,'ms; templates with queries for xcltj:',len({TM[q] for q in fin if base[q]>=M}))
        for v in V:
            b=best[(v,L)]; g=defaultdict(list)
            for q in fin:
                if max(b[q],base[q])>=M: g[TM[q]].append(math.log(max(b[q],1)/max(base[q],1)))
            tg=math.exp(statistics.mean(statistics.mean(x) for x in g.values()))
            print(f'   {v:16s} tmpl-geo {tg:.3f} over {len(g)} templates')
