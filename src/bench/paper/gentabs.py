# Tables 1-3 and Figure 3 from paperdata4.json (gendata.py) and the build logs.
import json, math, re, glob
S='/tmp/claude-0/-home-claude/900f096a-381a-54f9-88a8-2e58a400c040/scratchpad'
D=json.load(open(S+'/paperdata4.json')); SZ=D['size']; N=81426573
LOGS=S+'/fin/sub/logs'
def build(v):
    t=open(f'{LOGS}/build-{v}.log').read()
    el=re.search(r'Elapsed.*: (\S+)',t).group(1); kb=int(re.search(r'Maximum resident set size \(kbytes\): (\d+)',t).group(1))
    m,s=el.split(':'); return f'{int(m)}:{round(float(s)):02d}', kb*1024/1e6
def ef(v,t): return v if t==1024 else f'{v}-t{t}'
def lab(t): return f'$2^{{{int(round(math.log2(t)))}}}$'
NAME={'cltj-orig':('\\cltj{} (orig.)',None),'cltj':('\\cltj{}',None),'xcltj-orig':('\\xcltj{} (orig.)',None),'xcltj':('\\xcltj{}',None)}
def rowname(v):
    if v in NAME: return NAME[v][0]
    if v=='hc-nohash': return '\\hcltj{}, $t=\\infty$'
    m=re.match(r'(x?cltj-ef|hc)(?:-t(\d+))?$',v); base,t=m.group(1),int(m.group(2) or 1024)
    return {'cltj-ef':'\\efcltj{}','xcltj-ef':'\\xefcltj{}','hc':'\\hcltj{}'}[base]+f', $t={lab(t)[1:-1]}$'
ROWS=['cltj-orig','cltj','cltj-ef','cltj-ef-t4096','mid','xcltj-orig','xcltj','xcltj-ef','xcltj-ef-t4096','hc-t1024','hc-t65536']
SHOWN={'cltj-ef','cltj-ef-t65536','xcltj-ef','xcltj-ef-t65536'}  # labeled in the figure
# Table 1
o=['\\begin{tabular}{lrrrrr}','\\toprule','Index                  & bpt & MB & vs.\\ orig. & Build & Peak MB \\\\','\\midrule']
for v in ROWS:
    if v=='mid': o.append('\\midrule'); continue
    orig='cltj-orig' if v.startswith('cltj') else 'xcltj-orig'
    b,pk=build(v)
    c=lambda x: f'{x:,.0f}'.replace(',','{,}')
    o.append(f'{rowname(v)} & {SZ[v]:.2f} & {c(SZ[v]*N/1e6)} & {SZ[v]/SZ[orig]:.3f} & {b} & {c(pk)} \\\\')
o+=['\\bottomrule','\\end{tabular}']
open('tab-space-body.tex','w').write('\n'.join(o)+'\n')
# Tables 2-3
def table(L,label,cap):
    d=D[L]; o=['\\begin{table}[t]','\\caption{'+cap+'}','\\label{'+label+'}','\\small','\\setlength{\\tabcolsep}{4pt}','\\begin{tabular}{lrrrrr}','\\toprule',
       'Index & I & II & III & All & Queries \\\\','\\midrule']
    for v in ROWS:
        if v=='mid': o.append('\\midrule'); continue
        if v not in d: o.append(f'{rowname(v)} & \\multicolumn{{5}}{{c}}{{\\todo{{running}}}} \\\\'); continue
        x=d[v]; o.append(f'{rowname(v)} & {x["I"]:.2f} & {x["II"]:.2f} & {x["III"]:.2f} & {x["all"]:.2f} & {x["n"]} \\\\')
    o+=['\\bottomrule','\\end{tabular}','\\end{table}']
    open(f'tab-time{L}.tex','w').write('\n'.join(o)+'\n')
table('0','tab:time0','Time relative to \\xcltj{} (geometric mean of the per-query ratios) without a limit on the results, per query type and overall, over the queries where the index or \\xcltj{} take at least 0.1\\,ms; the last column is the number of such queries.')
table('1000','tab:time1000','The same as Table~\\ref{tab:time0}, with the limit of 1,000 results.')
# Figure 3
EFT=[1024,4096,16384,65536]
HT=[1024,4096,16384,65536]
ANC={'x':{64:'west',256:'north west',1024:'north east',4096:'south east',16384:'south east',65536:'west'},
     'c':{64:'south',256:'south',1024:'east',4096:'north',16384:'south',65536:'west'},
     'h':{64:'west',256:'south east',1024:'east',4096:'west',16384:'west',65536:'west','inf':'west'}}
def pts(d,vs): return ' '.join(f'({SZ[v]:.2f},{d[v]["all"]:.3f})' for v in vs if v in d)
def plot(L,title):
    d=D[L]; o=['\\begin{tikzpicture}\n\\begin{axis}[width=\\columnwidth, height=6.4cm,\n'
             f'  xlabel={{Bytes per triple}}, ylabel={{Time relative to \\xcltj{{}}}}, title={{{title}}},\n'
             '  xmin=17.5, xmax=38.8, ymode=log, ymin=0.35, ymax=4.2, ytick={0.4,0.5,0.7,1,1.4,2,3,4}, yticklabels={0.4,0.5,0.7,1,1.4,2,3,4}, minor ytick={},\n'
             '  title style={font=\\small}, tick label style={font=\\scriptsize}, label style={font=\\small},\n'
             '  legend style={font=\\scriptsize, at={(0.98,0.98)}, anchor=north east},\n'
             '  grid=major, grid style={gray!20}]']
    o.append(f'\\addplot[mark=square*, blue, mark size=1.4pt] coordinates {{{pts(d,[ef("xcltj-ef",t) for t in EFT])}}};\n\\addlegendentry{{\\xefcltj{{}}}}')
    o.append(f'\\addplot[mark=triangle*, red, mark size=1.8pt] coordinates {{{pts(d,[f"hc-t{t}" for t in HT])}}};\n\\addlegendentry{{\\hcltj{{}}}}')
    o.append(f'\\addplot[mark=diamond*, teal, mark size=1.8pt] coordinates {{{pts(d,[ef("cltj-ef",t) for t in EFT])}}};\n\\addlegendentry{{\\efcltj{{}}}}')
    o.append(f'\\addplot[only marks, mark=*, violet, mark size=2pt] coordinates {{{pts(d,["xcltj"])}}};\n\\addlegendentry{{\\xcltj{{}}}}')
    o.append(f'\\addplot[only marks, mark=square*, orange!90!black, mark size=2pt] coordinates {{{pts(d,["cltj"])}}};\n\\addlegendentry{{\\cltj{{}}}}')
    for orig,impr,mk,col in (('xcltj-orig','xcltj','o','violet'),('cltj-orig','cltj','square','orange!90!black')):
        a,b=(SZ[orig],d[orig]['all']),(SZ[impr],d[impr]['all'])
        o.append(f'\\addplot[only marks, mark={mk}, {col}, thick, mark size=2pt, forget plot] coordinates {{({a[0]:.2f},{a[1]:.3f})}};')
        o.append(f'\\draw[->, {col}, thin, shorten >=3pt] (axis cs:{a[0]:.2f},{a[1]:.3f}) -- (axis cs:{b[0]:.2f},{b[1]:.3f});')
        o.append(f'\\node[font=\\tiny, anchor=south] at (axis cs:{a[0]:.2f},{a[1]:.3f}) {{orig.}};')
    for key,vs in (('x',[(ef('xcltj-ef',t),t) for t in EFT]),('c',[(ef('cltj-ef',t),t) for t in EFT]),('h',[(f'hc-t{t}',t) for t in HT])):
        for v,t in vs:
            if v in d and (key=='h' or v in SHOWN):
                l='$\\infty$' if t=='inf' else lab(t)
                o.append(f'\\node[font=\\tiny, inner sep=1.5pt, anchor={ANC[key][t]}] at (axis cs:{SZ[v]:.2f},{d[v]["all"]:.3f}) {{{l}}};')
    o.append('\\end{axis}\n\\end{tikzpicture}')
    return '\n'.join(o)
open('fig-pareto.tex','w').write('\\begin{figure*}[t]\n\\centering\n'+plot('0','No limit')+'\n\\hfill\n'+plot('1000','Limit 1,000')+'''
\\caption{Space--time tradeoffs on the smaller Wikidata subset, without a limit on the results (left) and with the
limit of 1,000 results (right). Time is the geometric mean, over the queries, of the time relative to \\xcltj{}.
Each line joins the thresholds $t=2^{10},2^{12},2^{14},2^{16}$ of one variant; the values of $t$ are written next to the points of \\hcltj{} and next to the extremes of the other lines. Hollow marks are the original \\cltj{} and \\xcltj{}, with an arrow to their improved versions.}
\\label{fig:pareto}
\\end{figure*}
''')
