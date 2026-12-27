# Draws the back layer styles from the slowest and second slowest lap of a recording: python3 back-layer-styles.py <file.ibt> <out.html>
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
MA=15
X=lambda k:W-.5-(N-1-k)*SP; Y=lambda v:1+min(1,max(0,1-v))*(H-2)
def pts(v): return ' '.join(f'{X(k):.1f},{Y(x):.2f}' for k,x in enumerate(v))
def line(v,c,o,wd=2,dash=''): return f'<polyline points="{pts(v)}" fill="none" stroke="{c}" stroke-opacity="{o}" stroke-width="{wd}" stroke-linejoin="round"'+(f' stroke-dasharray="{dash}"' if dash else '')+'/>'
OR,BL,GR,RD,WH='#ff8000','#3380ff','#61e84f','#ed0821','#ffffff'
f=[S[i][0] for i in idx]; r=[S[i][1] for i in idx]; bf=[S[i][0] for i in back]; br=[S[i][1] for i in back]
thr=[C['Throttle'][i] for i in idx]; brk=[C['Brake'][i] for i in idx]; steer=[max(0,min(1,.5+math.degrees(C['SteeringWheelAngle'][i])/360)) for i in idx]
def fills(ma):
    s=''
    for sign,c in((1,OR),(-1,BL)):
        seg=[]
        for i in range(N+1):
            if i<N and sign*(f[i]-r[i])>1: seg.append(i)
            elif seg:
                s+='<polygon points="'+' '.join(f'{X(j):.1f},{Y(f[j]/ma):.2f}' for j in seg)+' '+' '.join(f'{X(j):.1f},{Y(r[j]/ma):.2f}' for j in reversed(seg))+f'" fill="{c}" fill-opacity=".4"/>'; seg=[]
    return s
n=lambda v,ma=MA:[x/ma for x in v]
zones=lambda ma:f'<rect y="{Y(10/ma):.1f}" width="{W}" height="{Y(5/ma)-Y(10/ma):.1f}" fill="#0f0" fill-opacity=".1"/>'+(f'<rect width="{W}" height="{Y(12/ma):.1f}" fill="#cc331a" fill-opacity=".15"/>' if ma>12 else '')
front=lambda ma=MA:fills(ma)+line(n(f,ma),OR,.9)+line(n(r,ma),BL,.9)
halo=lambda ma=MA:line(n(f,ma),'#000',.7,5)+line(n(r,ma),'#000',.7,5)
two=lambda c1,c2,o,wd=1.5,d='',ma=MA:line(n(bf,ma),c1,o,wd,d)+line(n(br,ma),c2,o,wd,d)
three=lambda g,rd,wh,o,wd=1.5,d='':line(thr,g,o,wd,d)+line(brk,rd,o,wd,d)+line(steer,wh,o*.8,wd,d)
blur=lambda b,d:f'<g filter="url(#b{d})">{b}</g>'
defs='<defs><filter id="b2" x="-5%" y="-20%" width="110%" height="140%"><feGaussianBlur stdDeviation="2"/></filter><filter id="b5" x="-5%" y="-20%" width="110%" height="140%"><feGaussianBlur stdDeviation="5"/></filter></defs>'
def head(b,c):
    a='Me: Slip angle'; x=15+len(a)*9.7+14; wd=x+len(b)*9.7+6
    return f'<rect x="5" y="5" width="{wd-5:.0f}" height="28" fill="#000" fill-opacity=".75"/><text x="15" y="24" fill="#fff" fill-opacity=".9">{a}</text><text x="{x:.0f}" y="24" fill="{c}" fill-opacity=".7">{b}</text>'
def svg(a,mid,b='',c=WH,ma=MA): return f'<svg viewBox="0 0 {W} {H}" role="img"><rect width="{W}" height="{H}" fill="#3a3f44"/>{defs}{zones(ma)}{a}{mid}{front(ma)}{head(b,c) if b else ""}</svg>'
HL=halo()
V=[('0: today','No back layer.','','','',WH),
('1: faded','Same colors, thinner, 45%.',two(OR,BL,.45),three(GR,RD,WH,.45),'',WH),
('2: faded, front layer outlined','The live lines get a dark outline.',two(OR,BL,.6),three(GR,RD,WH,.55),HL,WH),
('3: own colors for the back layer','Slip in the back is yellow (front) and pink (rear). Inputs keep their colors.',two('#ffe14d','#ff7ad9',.8),three(GR,RD,WH,.55),'','#ffe14d'),
('4: pastel','The same colors, washed out toward white.',two('#ffd0a0','#b5d0ff',.8),three('#c4f5bb','#f7a3ad',WH,.65),'','#ffd0a0'),
('5: glow','The back layer is out of focus.',blur(two(OR,BL,.8,4),2),blur(three(GR,RD,WH,.8,4),2),'',WH),
('6: soft trail','Wide and strongly blurred.',blur(two(OR,BL,.7,11),5),blur(three(GR,RD,WH,.6,11),5),'',WH),
('7: dashed','Same colors, dashed. Would flicker while scrolling.',two(OR,BL,.8,1.5,'6 5'),three(GR,RD,WH,.65,1.5,'6 5'),'',WH)]
body=''
for t,d,a,b,mid,c in V:
    pics=svg('','') if not a else svg(a,mid,'My best lap: Slip angle',c)+svg(b,mid,'Me: Inputs',c)
    body+=f'<article><h3>{t}</h3><p>{d}</p><div>{pics}</div></article>'
Z=8
body+=f'<article><h3>Extra: styles 1 and 3 with a 0 to 8 degree scale</h3><p>Today the scale is 0 to 15 degrees, so real laps use only the bottom third. This is the existing max_angle_deg setting, which has no control in the window.</p><div>{svg(two(OR,BL,.45,ma=Z),"","My best lap: Slip angle",WH,Z)}{svg(two("#ffe14d","#ff7ad9",.8,ma=Z),"","My best lap: Slip angle","#ffe14d",Z)}</div></article>'
open(sys.argv[2],'w').write('''<!doctype html><meta charset="utf-8"><title>Back layer styles, real laps</title><style>
:root{color-scheme:light dark;--bg:#f7f7f3;--ink:#191b1d}@media(prefers-color-scheme:dark){:root{--bg:#131417;--ink:#e9e9e4}}
body{background:var(--bg);color:var(--ink);font:16px/1.45 system-ui;max-width:1500px;margin:2rem auto;padding:0 1rem}
div{display:grid;grid-template-columns:repeat(auto-fit,minmax(min(100%,560px),1fr));gap:12px}svg{width:100%;max-width:731px;display:block;border-radius:3px}svg text{font:bold 16px Menlo,Consolas,monospace}h3{margin:1.6rem 0 .1rem}p{margin:.1rem 0 .5rem}</style>
<main><h1>Back layer styles, with real laps</h1><p>Road America, Mercedes-AMG GT3, December 24. Live: 2:09.2. Behind it: 2:06.9, lined up by track position (first picture), or the live lap's inputs (second picture). Panel size and scroll speed are the ones set on the Sim PC: 731 x 128, about 24 seconds wide.</p>'''+body+'</main>')
