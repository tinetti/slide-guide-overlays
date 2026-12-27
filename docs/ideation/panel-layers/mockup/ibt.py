# Reads slip inputs and complete laps from an iRacing .ibt file: python3 ibt.py <file.ibt>
import struct,math,sys
d=open(sys.argv[1],'rb').read()
h=struct.unpack_from('<10i',d,0); nv,vo,bl=h[6],h[7],h[9]; off=struct.unpack_from('<i',d,52)[0]
V={}
for i in range(nv):
    t,o,c=struct.unpack_from('<3i',d,vo+i*144); n=d[vo+i*144+16:vo+i*144+48].split(b'\0')[0].decode(); V[n]=(t,o)
F={0:'c',1:'?',2:'i',3:'I',4:'f',5:'d'}
n=(len(d)-off)//bl
def col(k):
    t,o=V[k]; return [struct.unpack_from('<'+F[t],d,off+i*bl+o)[0] for i in range(n)]
K=['VelocityX','VelocityY','YawRate','SteeringWheelAngle','Throttle','Brake','LapDistPct','SessionTime','OnPitRoad','Lap']
C={k:col(k) for k in K}
laps=[];s=None
for i in range(1,n):
    if C['LapDistPct'][i]<.05 and C['LapDistPct'][i-1]>.95:
        if s is not None: laps.append((s,i,C['SessionTime'][i]-C['SessionTime'][s],any(C['OnPitRoad'][s:i])))
        s=i
if __name__=='__main__':
    print('tick',h[2],'rows',n)
    for l in laps: print(l)
    for l in laps:
        sl=[]
        for i in range(l[0],l[1]):
            vx,vy,y,st=(C[k][i] for k in K[:4])
            sl.append((abs(math.degrees(math.atan2(vy+y*1.3,vx)-st/14)),abs(math.degrees(math.atan2(vy-y*1.4,vx)))) if vx*vx+vy*vy>1 else (0,0))
        for a in (0,1):
            q=sorted(x[a] for x in sl); print('front' if a==0 else 'rear ',[round(q[int(p*(len(q)-1))],1) for p in (.5,.9,.95,.99,1)])
