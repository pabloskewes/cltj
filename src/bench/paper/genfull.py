# Appendix figure: space-time tradeoffs on the larger Wikidata (results of hcltj-compare.sh in argv[1])
import glob, re, math, statistics, sys
from collections import defaultdict
S='/tmp/claude-0/-home-claude/900f096a-381a-54f9-88a8-2e58a400c040/scratchpad'
R=sys.argv[1] if len(sys.argv)>1 else S+'/full4/full/res'
src=open('/home/claude/pablo-cltj/src/bench/hcltj-compare.py').read(); exec(src.split('def main')[0])
N=958844164; TO=594e9; MINT=1e5
SZ={l.split()[0]:int(l.split()[1])/N for l in open(R+'/sizes.txt')}
best=defaultdict(dict)
for f in glob.glob(R+'/*.L*.r*.txt'):
    v,L=re.match(r'(.+)\.L(\d+)\.r\d+\.txt$',f.split('/')[-1]).groups()
    d=load(f)
    if len(d)<1293: continue          # partial or skipped runs
    for q,(c,t) in d.items(): best[(v,L)][q]=min(t,best[(v,L)].get(q,1<<62))
D={}
for L in ('0','1000'):
    V=[v for (v,l) in best if l==L]; base=best[('xcltj',L)]
    fin=[q for q in range(1293) if all(best[(v,L)][q]<TO for v in V)]
    D[L]={}
    for v in V:
        b=best[(v,L)]; f2=[q for q in fin if max(b[q],base[q])>=MINT]
        D[L][v]=math.exp(statistics.mean(math.log(max(b[q],1)/max(base[q],1)) for q in f2))
    print(L,len(fin),{v:round(x,3) for v,x in sorted(D[L].items())})
def ef(v,t): return v if t==1024 else f'{v}-t{t}'
def lab(t): return f'$2^{{{int(round(math.log2(t)))}}}$'
T=[1024,4096,16384,65536]
ANC={'xcltj-ef':'south','xcltj-ef-t4096':'north','xcltj-ef-t16384':'west','cltj-ef-t4096':'west','hc-t1024':'east','hc-t65536':'west'}
def pts(d,vs): return ' '.join(f'({SZ[v]:.2f},{d[v]:.3f})' for v in vs if v in d)
def plot(L,title):
    d=D[L]; o=['\\begin{tikzpicture}\n\\begin{axis}[width=\\columnwidth, height=6.4cm,\n'
         f'  xlabel={{Bytes per triple}}, ylabel={{Time relative to \\xcltj{{}}}}, title={{{title}}},\n'
         '  xmin=17.5, xmax=38.8, ymode=log, ymin=0.35, ymax=4.2, ytick={0.4,0.5,0.7,1,1.4,2,3,4}, yticklabels={0.4,0.5,0.7,1,1.4,2,3,4}, minor ytick={},\n'
         '  title style={font=\\small}, tick label style={font=\\scriptsize}, label style={font=\\small},\n'
         '  legend style={font=\\scriptsize, at={(0.98,0.98)}, anchor=north east},\n'
         '  grid=major, grid style={gray!20}]']
    o.append(f'\\addplot[mark=square*, blue, mark size=1.4pt] coordinates {{{pts(d,[ef("xcltj-ef",t) for t in T])}}};\n\\addlegendentry{{\\xefcltj{{}}}}')
    o.append(f'\\addplot[mark=triangle*, red, mark size=1.8pt] coordinates {{{pts(d,[f"hc-t{t}" for t in T])}}};\n\\addlegendentry{{\\hcltj{{}}}}')
    o.append(f'\\addplot[mark=diamond*, teal, mark size=1.8pt] coordinates {{{pts(d,[ef("cltj-ef",t) for t in T])}}};\n\\addlegendentry{{\\efcltj{{}}}}')
    o.append(f'\\addplot[only marks, mark=*, violet, mark size=2pt] coordinates {{{pts(d,["xcltj"])}}};\n\\addlegendentry{{\\xcltj{{}}}}')
    o.append(f'\\addplot[only marks, mark=square*, orange!90!black, mark size=2pt] coordinates {{{pts(d,["cltj"])}}};\n\\addlegendentry{{\\cltj{{}}}}')
    for orig,impr,mk,col in (('xcltj-orig','xcltj','o','violet'),('cltj-orig','cltj','square','orange!90!black')):
        a,b=(SZ[orig],d[orig]),(SZ[impr],d[impr])
        o.append(f'\\addplot[only marks, mark={mk}, {col}, thick, mark size=2pt, forget plot] coordinates {{({a[0]:.2f},{a[1]:.3f})}};')
        o.append(f'\\draw[->, {col}, thin, shorten >=3pt] (axis cs:{a[0]:.2f},{a[1]:.3f}) -- (axis cs:{b[0]:.2f},{b[1]:.3f});')
        o.append(f'\\node[font=\\tiny, anchor=south] at (axis cs:{a[0]:.2f},{a[1]:.3f}) {{orig.}};')
    for v,t in [(ef('xcltj-ef',t),t) for t in T]+[(ef('cltj-ef',t),t) for t in T]+[(f'hc-t{t}',t) for t in T]:
        if v in d and v in ANC:
            o.append(f'\\node[font=\\tiny, inner sep=1.5pt, anchor={ANC[v]}] at (axis cs:{SZ[v]:.2f},{d[v]:.3f}) {{{lab(t)}}};')
    o.append('\\end{axis}\n\\end{tikzpicture}')
    return '\n'.join(o)
open('fig-pareto-full.tex','w').write('\\begin{figure*}[t]\n\\centering\n'+plot('0','No limit')+'\n\\hfill\n'+plot('1000','Limit 1,000')+'''
\\caption{Space--time tradeoffs on the larger Wikidata, as in Figure~\\ref{fig:pareto}. Without a limit (left), each index was run once, and we
exclude the queries that time out in some index. The values of $t$ are written next to the points of \\xefcltj{}, \\efcltj{}, and \\hcltj{}.}
\\label{fig:pareto-full}
\\end{figure*}
''')
