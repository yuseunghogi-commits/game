import numpy as np, random, math
from PIL import Image, ImageDraw
PX=4
class Map:
    def __init__(s,w,d,seed):
        s.w,s.d=w,d; s.W,s.H=int(w*PX),int(d*PX); s.L=np.zeros((s.H,s.W),np.int32); s.kind=['']; s.box=[None]; s.r=random.Random(seed); s.cols=[]; s.marks=[]; s.lines=[]; s.doors=np.zeros((s.H,s.W),np.uint8)
    def new(s,k,b=None): s.kind.append(k); s.box.append(b); return len(s.kind)-1
    def room(s,b,k,inset=0):
        x0,y0,x1,y1=[int(round(v*PX)) for v in b]; x0+=inset;y0+=inset;x1-=inset;y1-=inset
        if x1-x0<3 or y1-y0<3: return 0
        i=s.new(k,b); s.L[max(0,y0):y1,max(0,x0):x1]=i; return i
    def wall(s,b):
        x0,y0,x1,y1=[int(round(v*PX)) for v in b]; s.L[max(0,y0):y1,max(0,x0):x1]=0
    def disc(s,cx,cy,r,i):
        if i==0 and r<1.4: s.cols.append((cx,cy,r))
        yy,xx=np.ogrid[:s.H,:s.W]; m=(xx-cx*PX)**2+(yy-cy*PX)**2<=(r*PX)**2; s.L[m]=i
    def frame(s,t=2): s.L[:t]=0;s.L[-t:]=0;s.L[:,:t]=0;s.L[:,-t:]=0
    # shared walls -> doors: a random spanning tree first, then extra ones with probability extra(ka,kb)
    def connect(s,extra,width,weight=lambda a,b:1,tmax=3,skip=lambda a,b:False):
        L=s.L; runs={}
        for ax in (0,1):
            A=L if ax==0 else L.T
            for t in range(1,tmax+1):
                a=A[:,:-t-1]; b=A[:,t+1:]; m=(a>0)&(b>0)&(a!=b)
                for k in range(1,t+1): m&=A[:,k:A.shape[1]-t-1+k]==0
                y,x=np.nonzero(m); p=a[y,x]; q=b[y,x]; o=np.lexsort((y,x,np.maximum(p,q),np.minimum(p,q)))
                y,x,p,q=y[o],x[o],p[o],q[o]
                if not len(y): continue
                br=np.nonzero((np.diff(y)!=1)|(np.diff(x)!=0)|(np.diff(p)!=0)|(np.diff(q)!=0))[0]+1
                for st,en in zip(np.r_[0,br],np.r_[br,len(y)]):
                    runs.setdefault((min(p[st],q[st]),max(p[st],q[st])),[]).append((ax,int(x[st])+1,t,int(y[st]),int(en-st)))
        par=list(range(len(s.kind)))
        def f(i):
            while par[i]!=i: par[i]=par[par[i]]; i=par[i]
            return i
        for A in (L,L.T):
            a=A[:,:-1]; b=A[:,1:]; m=(a>0)&(b>0)&(a!=b)
            for p,q in np.unique(np.stack([a[m],b[m]],1),axis=0): par[f(p)]=f(q)
        E=[e for e in runs if not skip(s.kind[e[0]],s.kind[e[1]])]; r=s.r
        E.sort(key=lambda e:r.random()/weight(s.kind[e[0]],s.kind[e[1]])); n=0
        def cut(e):
            w=int(width(s.kind[e[0]],s.kind[e[1]])*PX); c=[q for q in runs[e] if q[4]>=w+2]
            if not c: c=[max(runs[e],key=lambda q:q[4])]
            if c[0][4]<4: return False
            ax,x,t,y,n0=r.choice(c); w=min(w,n0); y+=r.randint(0,n0-w)
            q=1 if w<=1.3*PX else 2
            if ax==0: L[y:y+w,x:x+t]=e[0]; s.doors[y:y+w,x:x+t]=q
            else: L[x:x+t,y:y+w]=e[0]; s.doors[x:x+t,y:y+w]=q
            return True
        rest=[]
        for e in E:
            if f(e[0])!=f(e[1]):
                if cut(e): par[f(e[0])]=f(e[1]); n+=1
            else: rest.append(e)
        for e in rest:
            if r.random()<extra(s.kind[e[0]],s.kind[e[1]]): n+=cut(e)
        return n
def split(b,mx,mn,r,out,corr=None,cor=None,depth=0,pin=.35,stop=0):
    """Recursive division; corr(depth) gives a corridor width (or None); 'cor' collects corridor boxes."""
    x0,y0,x1,y1=b; w,h=x1-x0,y1-y0
    if (w<=mx and h<=mx) or (w<2*mn and h<2*mn) or (max(w,h)<=mx*1.5 and r.random()<stop): out.append(b); return
    c=corr(depth) if corr else 0
    if w>3*mn+2*c and h>3*mn+2*c and r.random()<pin: # pinwheel: no corridor runs right through
        a=x0+w*r.uniform(.26,.42); e=x0+w*r.uniform(.58,.74); p=y0+h*r.uniform(.26,.42); q=y0+h*r.uniform(.58,.74); g=c/2
        if r.random()<.5:
            R=[(x0,y0,e-g,p-g),(e+g,y0,x1,q-g),(a+g,q+g,x1,y1),(x0,p+g,a-g,y1),(a+g,p+g,e-g,q-g)]
            C=[(x0,p-g,e+g,p+g),(e-g,y0,e+g,q+g),(a-g,q-g,x1,q+g),(a-g,p-g,a+g,y1)]
        else:
            R=[(a+g,y0,x1,p-g),(x0,y0,a-g,q-g),(x0,q+g,e-g,y1),(e+g,p+g,x1,y1),(a+g,p+g,e-g,q-g)]
            C=[(a-g,p-g,x1,p+g),(a-g,y0,a+g,q+g),(x0,q-g,e+g,q+g),(e-g,p-g,e+g,y1)]
        if c: cor+=C
        for q2 in R: split(q2,mx,mn,r,out,corr,cor,depth+1,pin,stop)
        return
    v=(w/h>r.uniform(.8,1.25)) if (w>=2*mn and h>=2*mn) else w>=2*mn
    if v: m=x0+w*r.uniform(.32,.68); A,B,C=(x0,y0,m-c/2,y1),(m+c/2,y0,x1,y1),(m-c/2,y0,m+c/2,y1)
    else: m=y0+h*r.uniform(.32,.68); A,B,C=(x0,y0,x1,m-c/2),(x0,m+c/2,x1,y1),(x0,m-c/2,x1,m+c/2)
    if c: cor.append(C)
    split(A,mx,mn,r,out,corr,cor,depth+1,pin,stop); split(B,mx,mn,r,out,corr,cor,depth+1,pin,stop)
def corridors(m,cor,kind,seg=(16,30),shift=0):
    """Long corridors are cut into pieces, a thin wall between them (the doors pass opens it off centre)."""
    r=m.r
    ids=[]
    for c in cor: ids.append(m.room(c,kind))
    for c in cor:
        x0,y0,x1,y1=c; hor=x1-x0>y1-y0; n=(x1-x0) if hor else (y1-y0); p=r.uniform(*seg)
        while p<n-8:
            q=(x0+p if hor else y0+p); 
            if hor:
                X=int(q*PX); Y0,Y1=int(round(y0*PX)),int(round(y1*PX)); ok=Y0>1 and Y1<m.H-1 and (m.L[Y0-1,X-3:X+4]==0).all() and (m.L[min(Y1,m.H-1),X-3:X+4]==0).all()
                if ok: i=m.new(kind,c); s=m.L[Y0:Y1,X:]; e=int(round(x1*PX))-X; old=m.L[Y0,X-1]; t=m.L[Y0:Y1,X:X+e]; t[t==old]=i; m.L[Y0:Y1,X]=0
            else:
                Y=int(q*PX); X0,X1=int(round(x0*PX)),int(round(x1*PX)); ok=X0>1 and X1<m.W-1 and (m.L[Y-3:Y+4,X0-1]==0).all() and (m.L[Y-3:Y+4,min(X1,m.W-1)]==0).all()
                if ok: i=m.new(kind,c); e=int(round(y1*PX))-Y; old=m.L[Y-1,X0]; t=m.L[Y:Y+e,X0:X1]; t[t==old]=i; m.L[Y,X0:X1]=0
            p+=r.uniform(*seg)

import subprocess,os
def relabel(m,mn=1.2):
    f=f'cc_{os.getpid()}.bin'; m.L.astype(np.int32).tofile(f); subprocess.run(['./cc',f,str(m.W),str(m.H),str(int(mn*PX*PX))],check=True)
    m.L=np.fromfile(f,np.int32).reshape(m.H,m.W).copy(); src=np.fromfile(f+'.map',np.int32); m.kind=[m.kind[i] for i in src]; m.box=[m.box[i] for i in src]; os.remove(f); os.remove(f+'.map')
def bands(m,b,st,fill,kind='hall'):
    """Rows of rooms with a passage between; the passage stops and starts, and the cross passages of one row never meet those of the next."""
    r=m.r; e=1/PX; swap=r.random()<.5; x0,y0,x1,y1=b
    if swap: x0,y0,x1,y1=y0,x0,y1,x1
    x0+=e;y0+=e;x1-=e;y1-=e
    B=lambda a,c,d,f:(a,c,d,f) if not swap else (c,a,f,d)
    v=y0; first=True
    while v<y1-1:
        w=r.uniform(*st['cor']); t=r.uniform(*st['band']); 
        if y1-(v+w+t)<st['band'][0]*.75+w: t=y1-v-w
        if t<2: break
        u=x0
        while u<x1-1:
            n=r.uniform(*st['chunk']); cw=r.uniform(*st['cross']) if r.random()<st['pc'] else 0
            if x1-(u+n+cw)<st['chunk'][0]*.7: n=x1-u; cw=0
            ab=r.random()<st['absorb']; g=e if r.random()<st['door'] else 0
            if not ab: m.room(B(u+g,v,min(u+n+cw,x1),v+w),kind)
            if cw:
                p=r.random()<st['stub']; top=v if ab else v+w
                if p and t>5: k=r.uniform(.35,.7)*t; m.room(B(u+n,top,u+n+cw,v+w+k),kind); m.room(B(u+n,v+w+k,u+n+cw,v+w+t),'odd',1)
                else: m.room(B(u+n,top,u+n+cw,v+w+t),kind)
            fill(B(u,v if ab else v+w,u+n,v+w+t)); u+=n+cw
        v+=w+t
def place(m,sizes,gap=8,tries=400,edge=8):
    out=[]; r=m.r
    for w,h,k in sizes:
        for t in range(tries):
            if r.random()<.5: w,h=h,w
            x,y=r.uniform(edge,m.w-edge-w),r.uniform(edge,m.d-edge-h)
            if all(x+w+gap<X or X+W+gap<x or y+h+gap<Y or Y+H+gap<y for X,Y,W,H,_ in out): out.append((x,y,w,h,k)); break
    return [((x,y,x+w,y+h),k) for x,y,w,h,k in out]
def ringed(m,b,k,cor,kind='hall',n=1):
    """A big room with n passages running round it, one outside the other."""
    x0,y0,x1,y1=b; e=1/PX
    for i in range(n,0,-1):
        g=i*(cor+e*2)+ (i-1)*2.6; q=(x0-g,y0-g,x1+g,y1+g); m.wall((q[0]-e,q[1]-e,q[2]+e,q[3]+e)); m.room(q,kind)
        q=(q[0]+cor,q[1]+cor,q[2]-cor,q[3]-cor); m.wall(q)
        if i>1: # a skin of small rooms between two rings
            d=2.6; 
            for (a,c,a1,c1) in ((q[0],q[1],q[2],q[1]+d),(q[0],q[3]-d,q[2],q[3]),(q[0],q[1]+d,q[0]+d,q[3]-d),(q[2]-d,q[1]+d,q[2],q[3]-d)):
                S=[]; split((a,c,a1,c1),7,3,m.r,S,pin=0,stop=.3)
                for s in S: m.room(s,'odd' if m.r.random()<.12 else 'niche',1)
    return m.room(b,k)
