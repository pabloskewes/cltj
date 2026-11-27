# DBpedia: table and space-time figure from the results of hcltj-compare.sh (argv[1] = workdir with res/, queries.txt)
import glob, re, math, statistics, sys
from collections import defaultdict
W=sys.argv[1]; R=W+'/res'; LIM=sys.argv[2] if len(sys.argv)>2 else '0'
src=open('/home/claude/pablo-cltj/src/bench/hcltj-compare.py').read(); exec(src.split('def main')[0])
Q=open(W+'/queries.txt').read().splitlines(); NQ=len(Q)
N=1026411897; TO=594e9
SZ={l.split()[0]:int(l.split()[1])/N for l in open(R+'/sizes.txt')}
best=defaultdict(dict)
for f in glob.glob(R+'/*.L*.r*.txt'):
    v,L=re.match(r'(.+)\.L(\d+)\.r\d+\.txt$',f.split('/')[-1]).groups()
    d=load(f)
    if len(d)<NQ: continue
    for q,(c,t) in d.items(): best[(v,L)][q]=min(t,best[(v,L)].get(q,1<<62))
def stats(L,MINT):
    V=[v for (v,l) in best if l==L]; base=best[('xcltj',L)]
    fin=[q for q in range(NQ) if all(best[(v,L)][q]<TO for v in V)]
    o={}
    for v in V:
        b=best[(v,L)]; f2=[q for q in fin if max(b[q],base[q])>=MINT]
        o[v]=(math.exp(statistics.mean(math.log(max(b[q],1)/max(base[q],1)) for q in f2)),len(f2),
              statistics.mean(b[q] for q in fin)/1e6, sum(1 for q in f2 if b[q]>=10*base[q]))
    return o
A=stats(LIM,1e5); B=stats(LIM,1e6)
def lab(t): return f'2^{{{int(round(math.log2(t)))}}}'
NAME={'cltj-orig':'\\cltj{} (orig.)','cltj':'\\cltj{}','cltj-ef-t4096':'\\efcltj{}, $t=2^{12}$','xcltj-orig':'\\xcltj{} (orig.)','xcltj':'\\xcltj{}',
      'xcltj-ef':'\\xefcltj{}, $t=2^{10}$','xcltj-ef-t16384':'\\xefcltj{}, $t=2^{14}$','hc-t1024':'\\hcltj{}, $t=2^{10}$','hc-t65536':'\\hcltj{}, $t=2^{16}$'}
ROWS=['cltj-orig','cltj','cltj-ef-t4096','mid','xcltj-orig','xcltj','xcltj-ef','xcltj-ef-t16384','hc-t1024','hc-t65536']
A=stats(LIM,1e5)
def gt(L,MINT,ty):
    V=[v for (v,l) in best if l==L]; base=best[('xcltj',L)]
    fin=[q for q in range(NQ) if all(best[(v,L)][q]<TO for v in V)]
    o={}
    for v in V:
        b=best[(v,L)]; xs=[math.log(max(b[q],1)/max(base[q],1)) for q in fin if max(b[q],base[q])>=MINT and TY[q]==ty]
        o[v]=math.exp(statistics.mean(xs))
    return o
TY=[qtype(q) for q in Q]
G={ty:gt(LIM,1e5,ty) for ty in ('I','II','III')}
o=['\\begin{table}[t]','\\caption{Results on DBpedia without a limit: size in bytes per triple (bpt), geometric mean of the time relative to \\xcltj{} over all the queries and over those of each type, and average time per query (s).}',
   '\\label{tab:dbpedia}','\\small','\\setlength{\\tabcolsep}{3pt}','\\begin{tabular}{lrrrrrr}','\\toprule',
   'Index & bpt & All & I & II & III & Avg.\\ s \\\\','\\midrule']
for v in ROWS:
    if v=='mid': o.append('\\midrule'); continue
    o.append(f'{NAME[v]} & {SZ[v]:.2f} & {A[v][0]:.2f} & {G["I"][v]:.2f} & {G["II"][v]:.2f} & {G["III"][v]:.2f} & {A[v][2]/1000:.2f} \\\\')
o+=['\\bottomrule','\\end{tabular}','\\end{table}']
open('tab-dbpedia.tex','w').write('\n'.join(o)+'\n')
B=A
for v in ROWS[:3]+ROWS[4:]: print(f'{v:16s} {SZ[v]:.2f} 0.1ms {A[v][0]:.3f} n{A[v][1]} >=10x {A[v][3]}  1ms {B[v][0]:.3f} n{B[v][1]} >=10x {B[v][3]} avg {A[v][2]:.2f}')
T=[1024,4096,16384,65536]
def ef(v,t): return v if t==1024 else f'{v}-t{t}'
ANC={'xcltj-ef':'north east','xcltj-ef-t16384':'north','cltj-ef-t4096':'west','hc-t1024':'east','hc-t65536':'west'}
def plot(D,title):
    d={v:x[0] for v,x in D.items()}
    pts=lambda vs:' '.join(f'({SZ[v]:.2f},{d[v]:.3f})' for v in vs if v in d)
    o=['\\begin{tikzpicture}\n\\begin{axis}[width=\\columnwidth, height=5.6cm,\n'
       f'  xlabel={{Bytes per triple}}, ylabel={{Time relative to \\xcltj{{}}}}, title={{{title}}},\n'
       '  xmin=16, xmax=35, ymode=log, ymin=0.28, ymax=3.2, ytick={0.3,0.4,0.5,0.7,1,1.4,2,3}, yticklabels={0.3,0.4,0.5,0.7,1,1.4,2,3}, minor ytick={},\n'
       '  title style={font=\\small}, tick label style={font=\\scriptsize}, label style={font=\\small},\n'
       '  legend style={font=\\scriptsize, at={(0.98,0.98)}, anchor=north east},\n'
       '  grid=major, grid style={gray!20}]']
    o.append(f'\\addplot[mark=square*, blue, mark size=1.4pt] coordinates {{{pts([ef("xcltj-ef",t) for t in T])}}};\n\\addlegendentry{{\\xefcltj{{}}}}')
    o.append(f'\\addplot[mark=triangle*, red, mark size=1.8pt] coordinates {{{pts([f"hc-t{t}" for t in T])}}};\n\\addlegendentry{{\\hcltj{{}}}}')
    o.append(f'\\addplot[mark=diamond*, teal, mark size=1.8pt] coordinates {{{pts([ef("cltj-ef",t) for t in T])}}};\n\\addlegendentry{{\\efcltj{{}}}}')
    o.append(f'\\addplot[only marks, mark=*, violet, mark size=2pt] coordinates {{{pts(["xcltj"])}}};\n\\addlegendentry{{\\xcltj{{}}}}')
    o.append(f'\\addplot[only marks, mark=square*, orange!90!black, mark size=2pt] coordinates {{{pts(["cltj"])}}};\n\\addlegendentry{{\\cltj{{}}}}')
    for orig,impr,mk,col in (('xcltj-orig','xcltj','o','violet'),('cltj-orig','cltj','square','orange!90!black')):
        a,b=(SZ[orig],d[orig]),(SZ[impr],d[impr])
        o.append(f'\\addplot[only marks, mark={mk}, {col}, thick, mark size=2pt, forget plot] coordinates {{({a[0]:.2f},{a[1]:.3f})}};')
        o.append(f'\\draw[->, {col}, thin, shorten >=3pt] (axis cs:{a[0]:.2f},{a[1]:.3f}) -- (axis cs:{b[0]:.2f},{b[1]:.3f});')
        o.append(f'\\node[font=\\tiny, anchor=south] at (axis cs:{a[0]:.2f},{a[1]:.3f}) {{orig.}};')
    for v in ANC:
        t=int(v.split('-t')[1]) if '-t' in v else 1024
        o.append(f'\\node[font=\\tiny, inner sep=1.5pt, anchor={ANC[v]}] at (axis cs:{SZ[v]:.2f},{d[v]:.3f}) {{${lab(t)}$}};')
    o.append('\\end{axis}\n\\end{tikzpicture}')
    return '\n'.join(o)
C=stats('1000',1e5)
open('fig-pareto-dbpedia.tex','w').write('\\begin{figure*}[t]\n\\centering\n'+plot(A,'No limit')+'\n\\hfill\n'+plot(C,'Limit 1,000')+"""
\\caption{Space--time tradeoffs on DBpedia, as in Figure~\\ref{fig:pareto}. Without a limit (left), each index was run once, and we
exclude the queries that time out in all the indices.}
\\label{fig:pareto-dbpedia}
\\end{figure*}
""")
