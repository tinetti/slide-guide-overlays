# Back layer styles behind the slip graph as it is since #17: python3 back-layer-new-look.py <file.ibt> <out.html>
import math,bisect,sys
from ibt import C,laps
W,H,N,SP=731,128,1462,.5
live,best=sorted(laps,key=lambda l:-l[2])[:2]
def slips(i):
    vx,vy,y,st=(C[k][i] for k in('VelocityX','VelocityY','YawRate','SteeringWheelAngle'))
    if vx*vx+vy*vy<=1:return 0,0
    return abs(math.degrees(math.atan2(vy+y*1.3,vx)-st/14)),abs(math.degrees(math.atan2(vy-y*1.4,vx)))
S={i:slips(i) for l in(live,best) for i in range(l[0],l[1])}
w=max(range(live[0]+N,live[1],30),key=lambda e:sum(sum(S[j]) for j in range(e-N,e,5)))
idx=list(range(w-N,w)); P=C['LapDistPct']; bi=list(range(best[0],best[1])); bp=[P[i] for i in bi]
back=[bi[min(len(bi)-1,bisect.bisect_left(bp,P[i]))] for i in idx]
def smooth(v):  # smoothed() in Rows.h
    K=(1,1,1,.5); o=[]
    for i in range(len(v)):
        r=range(max(0,i-3),min(len(v),i+4)); o.append(sum(K[abs(k-i)]*v[k] for k in r)/sum(K[abs(k-i)] for k in r))
    return o
X=lambda k:W-.5-(N-1-k)*SP; Y=lambda v:1+min(1,max(0,1-v))*(H-2)
pts=lambda v:' '.join(f'{X(k):.1f},{Y(x):.2f}' for k,x in enumerate(v))
line=lambda v,c,o,wd=2:f'<polyline points="{pts(v)}" fill="none" stroke="{c}" stroke-opacity="{o}" stroke-width="{wd}" stroke-linejoin="round"/>'
area=lambda v,c,o:f'<polygon points="{X(0):.1f},{H} {pts(v)} {X(N-1):.1f},{H}" fill="{c}" fill-opacity="{o}"/>'
def gap(a,b,c,o):  # where a is above b
    top=[max(x,y) for x,y in zip(a,b)]
    return f'<polygon points="{pts(top)} '+' '.join(f'{X(k):.1f},{Y(b[k]):.2f}' for k in reversed(range(N)))+f'" fill="{c}" fill-opacity="{o}"/>'
slip=lambda I:[smooth([min(1,S[i][a]/8) for i in I]) for a in(0,1)]
inp=lambda I:[[C['Throttle'][i] for i in I],[C['Brake'][i] for i in I],[max(0,min(1,.5+math.degrees(C['SteeringWheelAngle'][i])/360)) for i in I]]
OR,BL,GR,RD,WH='#ff8000','#3380ff','#61e84f','#ed0821','#ffffff'
f,r=slip(idx); bs=slip(back); mi=inp(idx); bin_=inp(back)
zone=f'<rect y="{Y(1):.1f}" width="{W}" height="{Y(3/8)-Y(1):.1f}" fill="#0f0" fill-opacity=".1"/>'
FS=gap(f,r,OR,.5)+gap(r,f,BL,.5)+line(f,OR,.9)+line(r,BL,.9)
FSL=gap(f,r,OR,.25)+gap(r,f,BL,.25)+line(f,OR,.9)+line(r,BL,.9)
FI=area(mi[1],RD,.25)+line(mi[0],GR,.9)+line(mi[1],RD,.9)+line(mi[2],WH,.8)
def head(a,b,c):
    x=15+len(a)*9.7+14; wd=x+len(b)*9.7+6
    return f'<rect x="5" y="5" width="{wd-5:.0f}" height="28" fill="#000" fill-opacity=".75"/><text x="15" y="24" fill="#fff" fill-opacity=".9">{a}</text><text x="{x:.0f}" y="24" fill="{c}" fill-opacity=".75">{b}</text>'
svg=lambda z,b,fr,h:f'<svg viewBox="0 0 {W} {H}" role="img"><rect width="{W}" height="{H}" fill="#3a3f44"/>{z}{b}{fr}{h}</svg>'
many=lambda v,cs,o,wd=1.5:''.join(line(x,c,o,wd) for x,c in zip(v,cs))
def bslip(ln,wd,fill,c=(OR,BL)): return lambda v:(gap(v[0],v[1],c[0],fill)+gap(v[1],v[0],c[1],fill) if fill else '')+(many(v,c,ln,wd) if ln else '')
def binp(ln,wd,fill,c=(GR,RD,WH)): return lambda v:(area(v[1],c[1],fill) if fill else '')+many(v,c,ln,wd)
PS,PI=('#f09a45','#6398ee'),('#85df78','#e34a5b','#eaecee')  # halfway to washed out
BS,BI=bslip(0,0,.25,PS),binp(.45,1.5,.15,PI)
L=line(f,OR,.9)+line(r,BL,.9)
fill=lambda o:gap(f,r,OR,o)+gap(r,f,BL,o)
STY=[('F1: 50%','As it is today.',fill(.5),0),('F2: 35%','A little lighter.',fill(.35),0),('F3: 25%','The same strength as the back.',fill(.25),0),
('F4: 12%','Only a hint of color.',fill(.12),0),('F5: no fill','Your lap is lines, the reference lap is areas.','',0),
('F6: 75%','Stronger, so your lap stands out more and covers more of the back.',fill(.75),0),
('F7: 50%, back layer above the fill','Your fill stays at 50%, but the back layer is drawn over it and under your lines.',fill(.5),1)]
body=''
for t,d,fl,over in STY:
    pic=lambda bk,h:svg(zone,fl+bk if over else bk+fl,L,h)
    body+=f'<article><h2>{t}</h2><p>{d}</p><div>'+pic(BS(bs),head('Me: Slip angle','Reference lap: Slip angle',WH))+pic(BI(mi),head('Me: Slip angle','Me: Inputs',WH))+'</div></article>'
body+='<article><h2>Inputs in front</h2><p>The same for every option: the front fill only concerns slip.</p><div>'+svg('',BI(bin_),FI,head('Me: Inputs','Reference lap: Inputs',WH))+'</div></article>'
open(sys.argv[2],'w').write('''<!doctype html><meta charset="utf-8"><title>Faded back layer, new slip graph</title><style>
:root{color-scheme:light dark;--bg:#f7f7f3;--ink:#191b1d}@media(prefers-color-scheme:dark){:root{--bg:#131417;--ink:#e9e9e4}}
body{background:var(--bg);color:var(--ink);font:16px/1.45 system-ui;max-width:1500px;margin:2rem auto;padding:0 1rem}
div{display:grid;grid-template-columns:repeat(auto-fit,minmax(min(100%,560px),1fr));gap:12px}svg{width:100%;max-width:731px;display:block;border-radius:3px}svg text{font:bold 16px Menlo,Consolas,monospace}h2{font-size:1.15rem;margin:1.6rem 0 .1rem}p{margin:.1rem 0 .5rem}</style>
<main><h1>Front fill options</h1><p>Your real laps at Road America: live 2:09.2, reference 2:06.9, lined up by track position. Behind: slip as a fill only, 25%, slightly washed out; inputs as faded lines. Left: slip over the reference lap's slip. Right: slip over your own inputs. Same size as on the Sim PC, 731 x 128.</p>'''+body+'</main>')
