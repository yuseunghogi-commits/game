# Things that make a plan hard to read: pieces of the map turned and set back in, halls set in askew,
# slanting ways, folded passages that come out somewhere else, and doors through walls at any angle.
import math,random,numpy as np
from PIL import Image,ImageDraw
import lib
from lib import *
def disc(s,cx,cy,r,i):
    if i==0 and r<1.4: s.cols.append((cx,cy,r))
    y0,y1=max(0,int((cy-r)*PX)-1),min(s.H,int((cy+r)*PX)+2); x0,x1=max(0,int((cx-r)*PX)-1),min(s.W,int((cx+r)*PX)+2)
    yy,xx=np.ogrid[y0:y1,x0:x1]; s.L[y0:y1,x0:x1][(xx-cx*PX)**2+(yy-cy*PX)**2<=(r*PX)**2]=i
Map.disc=disc
def zone(m,sl,k):
    if not hasattr(m,'Z'): m.Z=np.zeros_like(m.L); m.nz=0
    m.nz+=1; t=m.Z[sl]; t[k]=m.nz
def zones(m,B):
    for b in B: x0,y0,x1,y1=[max(0,int(v*PX)) for v in b]; sl=(slice(y0,y1),slice(x0,x1)); zone(m,sl,np.ones(m.L[sl].shape,bool))
    return B
def poly(m,P,v=1,w=0):
    """mask of a polygon (its outline when w is given), with the window it lies in"""
    xs=[p[0]*PX for p in P]; ys=[p[1]*PX for p in P]; x0,y0=max(0,int(min(xs))-4),max(0,int(min(ys))-4); x1,y1=min(m.W,int(max(xs))+5),min(m.H,int(max(ys))+5)
    if x1-x0<4 or y1-y0<4: return None
    im=Image.new('L',(x1-x0,y1-y0)); D=ImageDraw.Draw(im); Q=[(x-x0,y-y0) for x,y in zip(xs,ys)]
    D.polygon(Q,fill=1)
    if w: im=Image.new('L',(x1-x0,y1-y0)); D=ImageDraw.Draw(im); D.line(Q+[Q[0],Q[1]],fill=1,width=w)
    return np.array(im)>0,(slice(y0,y1),slice(x0,x1)),x0,y0
def blob(r,cx,cy,R,n=None):
    n=n or r.randint(5,8); a0=r.uniform(0,6.28); return [(cx+R*k*math.cos(a),cy+R*k*math.sin(a)) for i in range(n) for a,k in [(a0+(i+r.uniform(-.28,.28))*6.2832/n,r.uniform(.68,1.12))]]
def grab(m,src,P,sc,ang,cols=None):
    """fill polygon P with what lies round the point sc of src, turned by ang; a wall runs round it"""
    q=poly(m,P)
    if q is None: return
    k,sl,x0,y0=q; cx=sum(p[0] for p in P)/len(P); cy=sum(p[1] for p in P)/len(P); yy,xx=np.nonzero(k); X=(xx+x0+.5)/PX-cx; Y=(yy+y0+.5)/PX-cy; c,s=math.cos(ang),math.sin(ang)
    U=((c*X+s*Y+sc[0])*PX).astype(int); V=((-s*X+c*Y+sc[1])*PX).astype(int); H,W=src.shape
    U=np.abs(U); U=np.where(U>=W,2*W-1-U,U).clip(0,W-1); V=np.abs(V); V=np.where(V>=H,2*H-1-V,V).clip(0,H-1); m.L[sl][yy,xx]=src[V,U]; zone(m,sl,k)
    e=poly(m,P,w=3); m.L[e[1]][e[0]]=0
    inside=lambda x,y:0<=int(y*PX)-y0<k.shape[0] and 0<=int(x*PX)-x0<k.shape[1] and k[int(y*PX)-y0,int(x*PX)-x0]
    old=cols if cols is not None else list(m.cols); m.cols=[q for q in m.cols if not inside(q[0],q[1])]
    for x,y,w in old:
        a,b=x-sc[0],y-sc[1]; x,y=cx+c*a-s*b,cy+s*a+c*b
        if inside(x,y): m.cols.append((x,y,w))
def adopt(m,h):
    b=len(m.kind); m.kind+=h.kind; m.box+=h.box; return np.where(h.L>0,h.L+b,0)
def rect(cx,cy,w,h,a): c,s=math.cos(a),math.sin(a); return [(cx+c*x-s*y,cy+s*x+c*y) for x,y in((-w/2,-h/2),(w/2,-h/2),(w/2,h/2),(-w/2,h/2))]
def tangle(m,n,size,own,tex,ang=None,keep=.55):
    """n pieces of the map are lifted out, turned and set down elsewhere, or filled with one of the odd textures"""
    r=m.r; made=[]; g=max(1,int(math.sqrt(m.w*m.d/n)))
    for t in range(n):
        for tr in range(30):
            cx,cy=r.uniform(12,m.w-12),r.uniform(12,m.d-12); R=r.uniform(*size)
            if all(math.hypot(cx-x,cy-y)>(R+q)*.62 for x,y,q in made): break
        made.append((cx,cy,R)); a=r.choice((-1,1))*math.radians(ang(r) if ang else r.choice((r.uniform(8,20),r.uniform(20,45),r.uniform(20,45),0))); P=blob(r,cx,cy,R)
        if r.random()<keep: grab(m,m.L.copy(),P,(r.uniform(20,m.w-20),r.uniform(20,m.d-20)),a)
        else:
            D=int(R*2.6)+4; h=Map(D,D,r.randint(0,10**6)); r.choice(tex)(h); L=adopt(m,h); grab(m,L,P,(D/2,D/2),a,h.cols)
def warren(k,odd='odd',mx=3.7,mn=1.8):
    def f(h):
        S=[]; split((0,0,h.w,h.d),mx,mn,h.r,S,pin=.5,stop=.2)
        for s in S: h.room(s,k if h.r.random()<.93 else odd,1)
    return f
def onion(k,cor=1.6,core=None,kind='hall'):
    def f(h):
        c=h.w/2; a,b=h.r.uniform(3,6),h.r.uniform(3,6); h.room((0,0,h.w,h.d),k,0); ringed(h,(c-a,c-b,c+a,c+b),core or 'odd',cor,kind,n=int((h.w/2-6)/(cor+3.1)))
    return f
def comb(k,kind='hall',cor=1.4,band=(2.6,4.4)):
    def f(h):
        def fill(b):
            S=[]; split(b,5.5,2.2,h.r,S,pin=0,stop=.3)
            for s in S: h.room(s,k if h.r.random()<.94 else 'odd',1)
        bands(h,(0,0,h.w,h.d),dict(cor=(cor,cor+.5),band=band,chunk=(5,15),cross=(1.2,1.6),pc=.8,absorb=.18,door=.5,stub=.45),fill,kind)
    return f
def stamp(m,h,cx,cy,a,mask=None):
    L=adopt(m,h); P=rect(cx,cy,h.w,h.d,a); q=poly(m,P)
    if q is None: return
    k,sl,x0,y0=q; yy,xx=np.nonzero(k); X=(xx+x0+.5)/PX-cx; Y=(yy+y0+.5)/PX-cy; c,s=math.cos(a),math.sin(a)
    U=((c*X+s*Y+h.w/2)*PX).astype(int); V=((-s*X+c*Y+h.d/2)*PX).astype(int); z=(U>=0)&(V>=0)&(U<h.W)&(V<h.H)
    if mask is not None: z[z]=mask[V[z],U[z]]
    m.L[sl][yy[z],xx[z]]=L[V[z],U[z]]
    in_=np.zeros_like(k); in_[yy[z],xx[z]]=1; zone(m,sl,in_); ins=lambda x,y:0<=int(y*PX)-y0<k.shape[0] and 0<=int(x*PX)-x0<k.shape[1] and in_[int(y*PX)-y0,int(x*PX)-x0]
    m.cols=[q for q in m.cols if not ins(q[0],q[1])]+[(cx+c*(x-h.w/2)-s*(y-h.d/2),cy+s*(x-h.w/2)+c*(y-h.d/2),w) for x,y,w in h.cols]
def hall(m,sizes,dress,cor,kind='hall',gap=12,edge=14,rings=lambda k,r:1,ang=lambda r:r.choice((0,0,r.uniform(8,38),-r.uniform(8,38)))):
    """big rooms with passages round them, most of them standing askew"""
    r=m.r; out=[]
    for w,h,k in sizes:
        n=rings(k,r); g=n*(cor+.5)+(n-1)*2.6+.5
        for t in range(300):
            x,y=r.uniform(edge,m.w-edge),r.uniform(edge,m.d-edge); R=math.hypot(w+2*g,h+2*g)/2
            if all(math.hypot(x-X,y-Y)>(R+Q)*.86+gap*.4 for X,Y,Q in out) and R*.8<x<m.w-R*.8 and R*.8<y<m.d-R*.8: break
        else: continue
        out.append((x,y,R)); q=Map(math.ceil((w+2*g)*PX)/PX,math.ceil((h+2*g)*PX)/PX,r.randint(0,10**6)); b=(q.w/2-w/2,q.d/2-h/2,q.w/2+w/2,q.d/2+h/2); ringed(q,b,k,cor,kind,n); dress(q,b,k); q.frame(1); stamp(m,q,x,y,ang(r))
def avenue(m,p,q,w,kind,cut=(26,50),bend=.0):
    """a way that cuts slantwise through everything; it stops now and then"""
    r=m.r; zn=None; d=math.dist(p,q); a=math.atan2(q[1]-p[1],q[0]-p[0]); t=0
    while t<d-6:
        l=min(r.uniform(*cut),d-t); X,Y=p[0]+math.cos(a)*(t+l/2),p[1]+math.sin(a)*(t+l/2); i=m.new(kind); o=poly(m,rect(X,Y,l+.5,w+1,a)); s=poly(m,rect(X,Y,l-.25,w,a))
        if o and s: m.L[o[1]][o[0]]=0; m.L[s[1]][s[0]]=i; zone(m,s[1],s[0]); zn=zn or m.nz; m.Z[s[1]][s[0]]=zn
        t+=l
        if bend: a+=r.uniform(-bend,bend); 
        if bend: p=(X+math.cos(a)*l/2-math.cos(a)*t,Y+math.sin(a)*l/2-math.sin(a)*t)
def folds(m,n,avoid,gap=34):
    """Folded passages (three lanes, two U-turns). Each is paired with one far away: go in here, come out there."""
    r=m.r; F=[]; bad={i for i,k in enumerate(m.kind) if k in avoid}; badm=np.isin(m.L,list(bad)) if bad else np.zeros_like(m.L,bool); m.noc=np.zeros_like(m.L,bool); m.mouth=[]
    for t in range(n*60):
        if len(F)>=n*2: break
        x,y=r.uniform(12,m.w-12),r.uniform(12,m.d-12); a=r.choice((0,1.5708,3.1416,4.7124))+r.choice((0,0,r.uniform(-.5,.5)))
        if any(math.hypot(x-f[0],y-f[1])<gap for f in F): continue
        k=poly(m,rect(x,y,10,9,a))
        if badm[k[1]][k[0]].any(): continue
        ms=[]
        for sx,sy in((-1,-1),(1,1)): # both mouths must meet a room
            for g in(4.6,5.0,5.5): 
                u,v=sx*g,sy*2.0; X,Y=x+math.cos(a)*u-math.sin(a)*v,y+math.sin(a)*u+math.cos(a)*v
                if m.L[int(Y*PX),int(X*PX)]>0 : ms.append((sx,sy,g)); break
        if len(ms)<2: continue
        h=Map(8,6.5,0); L=1/PX; i=h.new('fold'); W=h.W
        for j in range(3): h.L[2+j*8:8+j*8,2:W-2]=i
        h.L[8:10,W-8:W-2]=i; h.L[16:18,2:8]=i; stamp(m,h,x,y,a); k=poly(m,rect(x,y,8.6,7.1,a)); m.noc[k[1]]|=k[0]
        for sx,sy,g in ms: m.mouth.append((x,y,a,sx,sy,g))
        F.append([x,y,a,0])
    r.shuffle(F); F=F[:len(F)//2*2]; left=list(range(len(F))); no=0
    while left:
        i=left.pop(0); no+=1; j=max(left,key=lambda j:min(math.dist(F[i][:2],F[j][:2]),.42*math.hypot(m.w,m.d))+r.uniform(0,40)); left.remove(j); F[i][3]=F[j][3]=no
    m.folds=F
def mouths(m):
    for x,y,a,sx,sy,g in m.mouth:
        c,s=math.cos(a),math.sin(a); X,Y=x+c*sx*3-s*sy*2,y+s*sx*3+c*sy*2; i=m.L[int(Y*PX),int(X*PX)]; q=poly(m,rect(x+c*sx*(3+g)/2-s*sy*2,y+s*sx*(3+g)/2+c*sy*2,g-3+.4,1.05,a)); t=m.L[q[1]]; z=q[0]&(t==0); t[z]=i; m.doors[q[1]][z]=1
def connect(m,extra,width,weight=lambda a,b:1,tmax=5,skip=lambda a,b:False,cross=.05,inner=1.0):
    """doors: a random spanning tree first, then more; works through walls at any angle"""
    L=m.L; r=m.r; ZL=np.zeros(len(m.kind),np.int64)
    if hasattr(m,'Z'): u,i=np.unique(L,return_index=True); ZL[u]=m.Z.ravel()[i]
    far=lambda e:ZL[e[0]]!=ZL[e[1]]
    YS=[];XS=[];AX=[];T=[];PP=[];QQ=[]; noc=getattr(m,'noc',np.zeros_like(L,bool))
    for ax in(0,1):
        A=L if ax==0 else L.T; N=noc if ax==0 else noc.T
        for t in range(1,tmax+1):
            a=A[:,:-t-1]; b=A[:,t+1:]; k=(a>0)&(b>0)&(a!=b)
            for j in range(1,t+1): k&=A[:,j:A.shape[1]-t-1+j]==0
            k&=~N[:,1:A.shape[1]-t]; y,x=np.nonzero(k); p=a[y,x]; q=b[y,x]; YS.append(y if ax==0 else x+1); XS.append(x+1 if ax==0 else y); AX.append(np.full(len(y),ax,np.uint8)); T.append(np.full(len(y),t,np.uint8)); PP.append(np.minimum(p,q)); QQ.append(np.maximum(p,q))
    Y,X,AX,T,PP,QQ=map(np.concatenate,(YS,XS,AX,T,PP,QQ)); o=np.lexsort((QQ,PP)); Y,X,AX,T,PP,QQ=(v[o] for v in(Y,X,AX,T,PP,QQ)); CX=X+np.where(AX==0,T/2,.5); CY=Y+np.where(AX==0,.5,T/2)
    br=np.r_[0,np.nonzero((np.diff(PP)!=0)|(np.diff(QQ)!=0))[0]+1,len(PP)]; par=list(range(len(m.kind)))
    def f(i):
        while par[i]!=i: par[i]=par[par[i]]; i=par[i]
        return i
    for A in(L,L.T):
        a=A[:,:-1]; b=A[:,1:]; k=(a>0)&(b>0)&(a!=b)
        if k.any():
            for p,q in np.unique(np.stack([a[k],b[k]],1),axis=0): par[f(p)]=f(q)
    E=[(int(PP[s]),int(QQ[s]),s,e) for s,e in zip(br[:-1],br[1:]) if e-s>=4]; E=[e for e in E if not skip(m.kind[e[0]],m.kind[e[1]])]
    E.sort(key=lambda e:(r.random()+(5 if far(e) else 0))/weight(m.kind[e[0]],m.kind[e[1]])+(100 if far(e) else 0)); n=0
    def cut(e):
        p,q,s,t=e; w=max(4,round(width(m.kind[p],m.kind[q])*PX)); cx,cy=CX[s:t],CY[s:t]; best=None
        for tr in range(7):
            i=r.randrange(t-s); k=(cx-cx[i])**2+(cy-cy[i])**2<=(w/2+.1)**2; c=k.sum()
            if best is None or c>best[0]: best=(c,k)
            if c>=w: break
        if best[0]<4: return False
        d=1 if w<=1.3*PX else 2
        for j in np.nonzero(best[1])[0]+s:
            sl=(slice(Y[j],Y[j]+1),slice(X[j],X[j]+T[j])) if AX[j]==0 else (slice(Y[j],Y[j]+T[j]),slice(X[j],X[j]+1)); L[sl]=p; m.doors[sl]=d
        return True
    rest=[]
    for e in E:
        if f(e[0])!=f(e[1]):
            if cut(e): par[f(e[0])]=f(e[1]); n+=1
        else: rest.append(e)
    for e in rest:
        if r.random()<extra(m.kind[e[0]],m.kind[e[1]])*(cross if far(e) else inner): n+=cut(e)
    return n
def finish(m,extra,width,weight=lambda a,b:1,tmax=5,mn=1.7,cross=.12,inner=.6):
    m.frame(4); relabel(m,mn); mouths(m); connect(m,extra,width,weight,tmax,cross=cross,inner=inner)
