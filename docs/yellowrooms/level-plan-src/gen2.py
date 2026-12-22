import sys,time; from lib import *; from tangle import *; import gen
from gen import districts as D0,pick
def districts(m,a,b): return zones(m,D0(m,a,b))
H=frozenset; SEED=int(sys.argv[2]) if len(sys.argv)>2 else 0
def posts(q,b,sp=4.5,rd=.35,hole=False):
    w,h=b[2]-b[0],b[3]-b[1]
    for x in np.linspace(b[0]+3,b[2]-3,max(3,int(w/sp))):
        for y in np.linspace(b[1]+3,b[3]-3,max(3,int(h/sp))):
            if hole and b[0]+w*.3<x<b[2]-w*.3 and b[1]+h*.3<y<b[3]-h*.3: continue
            q.wall((x-rd,y-rd,x+rd,y+rd))
def core(q,b,u,v,k='odd'): w,h=b[2]-b[0],b[3]-b[1]; c=(b[0]+w*u,b[1]+h*v,b[2]-w*u,b[3]-h*v); q.wall(c); q.room(c,k,1)
def rnd(r,k,n,a,b): return [(round(r.uniform(*a)),round(r.uniform(*b)),k) for i in range(n)]
def hotel():
    m=Map(480,380,5+SEED); r=m.r
    def guest(b):
        S=[]; split(b,r.uniform(5.2,7.4),2.9,r,S,pin=.3,stop=.35)
        for s in S:
            w,h=s[2]-s[0],s[3]-s[1]
            if r.random()<.05: m.room(s,'odd',1); continue
            m.room(s,'room',1)
            if w>4.2 and h>4.2 and r.random()<.6: x=s[0] if r.random()<.5 else s[2]-2.1; y=s[1] if r.random()<.5 else s[3]-1.8; c=(x,y,x+2.1,y+1.8); m.wall(c); m.room(c,'bath',1)
    def staff(b):
        S=[]; split(b,r.uniform(4,8),2.2,r,S,pin=.3,stop=.35)
        for s in S: m.room(s,'staff',1)
    for n,b in enumerate(districts(m,74,34)):
        if n%5==3: bands(m,b,dict(cor=(1.2,1.6),band=(4,8),chunk=(7,17),cross=(1.2,1.5),pc=.85,absorb=.35,door=.35,stub=.35),staff)
        else: bands(m,b,dict(cor=(1.6,2.5),band=(5,11.5),chunk=(8,20),cross=(1.4,2.2),pc=.8,absorb=.36,door=.4,stub=.35),guest)
    tangle(m,46,(17,42),'room',[warren('room'),onion('room',1.7),comb('room'),warren('staff'),comb('staff')])
    for i in range(7): a=r.uniform(.2,1.3)*r.choice((-1,1)); x,y=r.uniform(60,420),r.uniform(50,330); l=r.uniform(50,120); avenue(m,(x-l*math.cos(a),y-l*math.sin(a)),(x+l*math.cos(a),y+l*math.sin(a)),2.4,'hall',bend=.22)
    tangle(m,16,(9,20),'room',[warren('room'),comb('room')],keep=.8)
    def dress(q,b,k): posts(q,b,hole=k=='ball'); k=='ball' and core(q,b,.36,.36)
    hall(m,[(30,22,'ball')]*5+rnd(r,'dining',4,(20,26),(12,17))+rnd(r,'lounge',13,(12,19),(10,14)),dress,2.2,rings=lambda k,r:3 if k=='ball' else r.choice((1,2)),gap=8)
    folds(m,14,('ball','dining','lounge','hall2'))
    finish(m,pick({H(('hall','room')):.36,H(('hall',)):.8,H(('room',)):.13,H(('hall','ball')):.8,H(('hall','staff')):.36,H(('staff',)):.26,H(('hall','odd')):.6,H(('room','bath')):.04,H(('hall','bath')):0,H(('bath',)):.05,H(('niche','hall')):.5},.22),lambda a,b:1.5 if a==b=='hall' else 2 if 'ball' in(a,b) or 'dining' in(a,b) else 1,lambda a,b:9 if a==b=='hall' else 3 if 'hall' in(a,b) else .4 if 'bath' in(a,b) else 1); return m
def school():
    m=Map(500,320,3+SEED); r=m.r
    def cls(b):
        S=[]; split(b,r.uniform(8,10.4),4.6,r,S,pin=.2,stop=.45)
        for s in S:
            k='class' if r.random()<.92 else 'odd'; m.room(s,k,1); w,h=s[2]-s[0],s[3]-s[1]
            if k=='class' and w>7.5 and r.random()<.28: c=(s[2]-2.3,s[1],s[2],s[3]); m.wall(c); m.room(c,'store',1)
            elif k=='class' and w>8 and h>8 and r.random()<.35: c=(s[0]+w*.3,s[1]+h*.3,s[2]-w*.3,s[3]-h*.3); m.wall(c); m.room(c,'class',1)
    for b in districts(m,84,38): bands(m,b,dict(cor=(2.2,3.6),band=(7,11),chunk=(13,28),cross=(2,3),pc=.8,absorb=.28,door=.35,stub=.35),cls)
    tangle(m,40,(20,46),'class',[onion('class',2.2),comb('class','hall',1.8,(4,7)),warren('store','odd',4.4,2.2),comb('class','hall',2,(5,8))])
    for i in range(6): a=r.uniform(.2,1.3)*r.choice((-1,1)); x,y=r.uniform(60,440),r.uniform(50,270); l=r.uniform(50,110); avenue(m,(x-l*math.cos(a),y-l*math.sin(a)),(x+l*math.cos(a),y+l*math.sin(a)),3.2,'hall',bend=.18)
    tangle(m,14,(11,22),'class',[warren('store','odd',4.4,2.2)],keep=.85)
    def dress(q,b,k):
        w,h=b[2]-b[0],b[3]-b[1]
        if k=='yard':
            for x in np.arange(b[0],b[2],2.6):
                for y in(b[1]-.3,b[3]-.1): q.wall((x,y,x+.5,y+.4))
            core(q,b,.36,.34)
        if k=='library':
            for y in np.arange(b[1]+1.8,b[3]-1.5,1.9):
                x=b[0]+1.2
                while x<b[2]-2.6: l=r.uniform(2,6); q.wall((x,y,min(x+l,b[2]-1.2),y+.5)); x+=l+r.uniform(1.1,2)
        if k in('gym','hall2'):
            for t in range(9): x,y=r.uniform(b[0]+2,b[2]-6),r.uniform(b[1]+2,b[3]-2); q.wall((x,y,x+r.uniform(2,5),y+.4))
    hall(m,[(30,20,'yard'),(26,18,'yard'),(24,16,'gym'),(24,16,'gym')]+rnd(r,'library',4,(18,24),(13,17))+rnd(r,'yard',11,(10,18),(9,14))+rnd(r,'hall2',3,(16,20),(12,15)),dress,2.8,rings=lambda k,r:r.choice((1,2,2)) if k=='yard' else 1,gap=8)
    folds(m,12,('yard','gym','library','hall2'))
    finish(m,pick({H(('hall','class')):.5,H(('hall',)):.85,H(('class',)):.26,H(('hall','yard')):1,H(('hall','odd')):.55,H(('niche','hall')):.5},.3),lambda a,b:2 if a==b=='hall' else 1.5 if 'yard' in(a,b) else 1.0,lambda a,b:9 if a==b=='hall' else 3 if 'hall' in(a,b) else 1); return m
def mall():
    m=Map(520,340,8+SEED); r=m.r
    def shops(b):
        S=[];c=[]; split(b,12,4.6,r,S,lambda d:1.5,c,pin=.5,stop=.5)
        for q in c: m.room(q,'service')
        for s in S:
            T=[]; split(s,r.uniform(6,11),3,r,T,pin=.2,stop=.4)
            for t in T:
                k='shop' if r.random()<.9 else 'odd'; m.room(t,k,1); tw,th=t[2]-t[0],t[3]-t[1]
                if tw>6.5 and th>6.5 and r.random()<.5: c0=(t[0]+tw*.3,t[1]+th*.3,t[2]-tw*.28,t[3]-th*.28); m.wall(c0); m.room(c0,'odd' if r.random()<.35 else 'shop',1)
                elif tw>5 and th>5 and r.random()<.35:
                    for z in np.arange(t[1]+1.5,t[3]-1.2,1.9): m.wall((t[0]+1.2,z,t[2]-1.4,z+.5))
    for b in districts(m,96,46): bands(m,b,dict(cor=(3.2,6),band=(11,19),chunk=(15,32),cross=(2.2,4.4),pc=.85,absorb=.35,door=.35,stub=.38),shops,'way')
    tangle(m,42,(20,50),'shop',[onion('shop',2.4,'odd','way'),comb('shop','way',2.4,(4,8)),warren('service','odd',4,2),comb('service','service',1.4,(2.4,4)),warren('shop','odd',5,2.6)])
    for i in range(9): a=r.uniform(.2,1.3)*r.choice((-1,1)); x,y=r.uniform(70,450),r.uniform(60,280); l=r.uniform(60,130); avenue(m,(x-l*math.cos(a),y-l*math.sin(a)),(x+l*math.cos(a),y+l*math.sin(a)),r.uniform(3.6,6),'way',bend=.2)
    tangle(m,16,(12,24),'shop',[warren('service','odd',4,2)],keep=.8)
    def dress(q,b,k):
        w,h=b[2]-b[0],b[3]-b[1]
        if k=='market':
            for x in np.arange(b[0]+2,b[2]-1.8,2.2):
                y=b[1]+1.6
                while y<b[3]-3: l=r.uniform(2.5,8); q.wall((x,y,x+.8,min(y+l,b[3]-1.6))); y+=l+r.uniform(1.4,2.4)
        elif k=='court': core(q,b,.3,.3)
        else:
            for t in range(26 if k=='food' else 12): x,y=r.uniform(b[0]+1.5,b[2]-1.5),r.uniform(b[1]+1.5,b[3]-1.5); s=r.uniform(.4,1.2); q.wall((x-s,y-.4,x+s,y+.4))
    hall(m,rnd(r,'market',5,(24,36),(16,23))+rnd(r,'food',5,(18,28),(13,19))+rnd(r,'cinema',2,(20,24),(15,18))+rnd(r,'court',7,(12,17),(11,15)),dress,3.4,'way',gap=8)
    folds(m,14,('market','food','cinema','court'))
    finish(m,pick({H(('way','shop')):.5,H(('way',)):.85,H(('service',)):.8,H(('shop',)):.2,H(('service','shop')):.3,H(('service','way')):.42,H(('market','way')):.9},.3),lambda a,b:3.2 if a==b=='way' else r.choice((1.2,2.4,3.4)) if 'way' in(a,b) else 1.0,lambda a,b:9 if a==b=='way' else 3 if 'way' in(a,b) else 1); return m
def pools():
    m=Map(500,450,4+SEED); r=m.r; B=[]; A=[]; split((1,1,499,449),70,32,r,A,pin=.8); zones(m,A)
    for a in A: q=r.choice((11,14,17,21,28)); split(a,q,max(3,q*.30),r,B,pin=.45,stop=.35)
    for b in B:
        w,h=b[2]-b[0],b[3]-b[1]; t=r.random(); k='deep' if t<.10 else 'dry' if t<.27 else 'dark' if t<.35 else 'water'; mn=min(w,h)
        if mn>9 and r.random()<.26 and max(w,h)<mn*1.5:
            m.wall(b); i=m.new(k,b); R=mn/2-.8; c=((b[0]+b[2])/2,(b[1]+b[3])/2); m.disc(*c,R,i)
            if R>5: m.disc(*c,R*.45,0); m.disc(*c,R*.45-.6,m.new('deep' if r.random()<.5 else 'odd',b)); m.cols=[q for q in m.cols if math.dist(q[:2],c)>.1]
            continue
        m.room(b,k,2)
        if mn>9 and r.random()<.75:
            sx,sy=r.uniform(2.8,5),r.uniform(2.8,5); rd=r.uniform(.28,.6); ox,oy=r.uniform(1.6,sx),r.uniform(1.6,sy); sq=r.random()<.5
            for x in np.arange(b[0]+ox,b[2]-1,sx):
                for y in np.arange(b[1]+oy,b[3]-1,sy):
                    if r.random()<.08: continue
                    if sq: m.wall((x-rd,y-rd,x+rd,y+rd))
                    else: m.disc(x,y,rd,0)
        if mn>12 and r.random()<.65: core(m,b,r.uniform(.2,.36),r.uniform(.2,.36),'odd' if r.random()<.5 else 'deep')
        elif mn>7 and r.random()<.65:
            for z in range(r.randint(1,4)):
                x,y=r.uniform(b[0]+1.6,b[2]-1.6),r.uniform(b[1]+1.6,b[3]-1.6); l=r.uniform(2.6,mn*.6); m.wall((x,y,min(x+l,b[2]-1.3),y+.5) if r.random()<.5 else (x,y,x+.5,min(y+l,b[3]-1.3)))
    def cellar(h):
        S=[]; split((0,0,h.w,h.d),6,2.6,h.r,S,pin=.55,stop=.3)
        for s in S: h.room(s,h.r.choice(('water','water','water','dry','dark','deep')),1)
    tangle(m,40,(18,46),'water',[cellar,onion('dry',2.2,'deep','water'),cellar])
    for t in range(26):
        x,y=r.uniform(30,470),r.uniform(30,420); R=r.uniform(9,36); a0=r.uniform(0,360); e=a0+r.uniform(110,250); X0,Y0=max(0,int((x-R-4)*PX)),max(0,int((y-R-4)*PX)); X1,Y1=min(m.W,int((x+R+4)*PX)),min(m.H,int((y+R+4)*PX)); im=Image.new('L',(X1-X0,Y1-Y0)); D=ImageDraw.Draw(im)
        bx=lambda g:[(x-R-g)*PX-X0,(y-R-g)*PX-Y0,(x+R+g)*PX-X0,(y+R+g)*PX-Y0]; D.arc(bx(1.8),a0,e,fill=1,width=int(3.6*PX)); D.arc(bx(1.2),a0-1,e+1,fill=2,width=int(2.4*PX)); q=np.array(im); s=m.L[Y0:Y1,X0:X1]; s[q==1]=0; s[q==2]=m.new('ring')
        z=[c for c in m.cols if 0<=int(c[0]*PX)-X0<q.shape[1] and 0<=int(c[1]*PX)-Y0<q.shape[0] and q[int(c[1]*PX)-Y0,int(c[0]*PX)-X0]]; m.cols=[c for c in m.cols if c not in z]
    tangle(m,14,(9,20),'water',[cellar],keep=.8)
    folds(m,14,('ring',))
    finish(m,lambda a,b:.27 if 'ring' not in(a,b) else .10,lambda a,b:r.choice((1.1,1.4,2,2.8,4)) if 'odd' not in(a,b) else 1.1,tmax=6); return m
def court():
    m=Map(360,300,6+SEED); r=m.r
    def cells(b):
        S=[]; split(b,r.uniform(3.6,5.8),2,r,S,pin=.3,stop=.4)
        for s in S: m.room(s,'cell' if r.random()<.94 else 'odd',1)
    for b in districts(m,56,26): bands(m,b,dict(cor=(1.2,2),band=(3.6,9),chunk=(5,16),cross=(1.1,1.7),pc=.82,absorb=.38,door=.38,stub=.38),cells)
    tangle(m,44,(13,32),'cell',[warren('cell','odd',3.3,1.6),onion('cell',1.3),comb('cell','hall',1.2,(2.2,3.6))])
    for i in range(6): a=r.uniform(.2,1.3)*r.choice((-1,1)); x,y=r.uniform(50,310),r.uniform(50,250); l=r.uniform(35,80); avenue(m,(x-l*math.cos(a),y-l*math.sin(a)),(x+l*math.cos(a),y+l*math.sin(a)),1.6,'hall',(18,36),bend=.25)
    out=[]
    for a,b in [(30,24),(23,17),(19,21),(17,13)]+[(r.uniform(5,13),r.uniform(5,12)) for i in range(26)]:
        for t in range(300):
            x,y=r.uniform(12,348),r.uniform(12,288); R=math.hypot(a,b)+4
            if all(math.hypot(x-X,y-Y)>(R+Q)*.95+3 for X,Y,Q in out) and R*.85<x<360-R*.85 and R*.85<y<300-R*.85: break
        else: continue
        out.append((x,y,R)); h=Map(math.ceil(2*a+13),math.ceil(2*b+13),r.randint(0,10**6)); cx,cy=h.w/2,h.d/2; mk=np.zeros((h.H,h.W),bool); P=[(cx-a,cy-b*.62,cx+a,cy+b*.7),(cx-a*.7,cy-b,cx+a*.55,cy+b),(cx-a*.2,cy-b*.8,cx+a*.86,cy+b*.9)]
        def paint(g,i,A=None):
            for q in P: x0,y0,x1,y1=[int(v*PX) for v in (q[0]-g,q[1]-g,q[2]+g,q[3]+g)]; (h.L if A is None else A)[max(0,y0):y1,max(0,x0):x1]=i
        paint(5.4,1,mk); paint(5.0,h.new('hall')); paint(3.7,0); w=h.new('win'); paint(3.4,w); paint(.25,0); paint(0,h.new('court')); M0=h.L==w
        for q in range(-40,41):
            u=int((cx+q*3.3)*PX); v=int((cy+q*3.3)*PX)
            if 0<=u<h.W: z=h.L[:,u:u+2]; z[M0[:,u:u+2]]=0
            if 0<=v<h.H: z=h.L[v:v+2]; z[M0[v:v+2]]=0
        stamp(m,h,x,y,r.choice((0,0,r.uniform(-.75,.75),r.uniform(-.75,.75))),mk)
    folds(m,12,('court','win'))
    finish(m,pick({H(('hall','cell')):.3,H(('hall',)):.8,H(('cell',)):.2,H(('hall','win')):.45,H(('win','court')):.05,H(('win',)):.3},.25),lambda a,b:1.1 if a==b=='hall' else .9,lambda a,b:9 if a==b=='hall' else .3 if 'court' in(a,b) else 3 if 'hall' in(a,b) else 1); return m
def pipes():
    S=500; m=Map(S,S,2+SEED); r=m.r; im=Image.new('L',(m.W,m.H),0); D=ImageDraw.Draw(im); kd=dict(boiler=(9.5,2.3),tank=(10,2.2),elec=(5.6,1.5),store=(7.6,1.9),brick=(7,2.3)); order=['boiler','elec','tank','store','brick']
    seeds=[]
    for i in range(5):
        for j in range(4): seeds.append(((i+.5+r.uniform(-.3,.3))*S/5,(j+.5+r.uniform(-.3,.3))*S/4,order[(i*2+j*3+r.randint(0,1))%5],math.radians(r.choice((0,0,15,22,30,37,-15,-25)))))
    def dist(x,y): return min(range(len(seeds)),key=lambda k:math.hypot(x-seeds[k][0],y-seeds[k][1])+9*math.sin(x/19+k)+9*math.sin(y/23+2*k))
    def line(p,q,w):
        m.lines.append((*p,*q,w)); D.line([p[0]*PX,p[1]*PX,q[0]*PX,q[1]*PX],fill=255,width=int(w*PX))
        for a in(p,q): D.ellipse([(a[0]-w/2)*PX,(a[1]-w/2)*PX,(a[0]+w/2)*PX,(a[1]+w/2)*PX],fill=255)
    ends=[]
    for k,(cx,cy,kn,an) in enumerate(seeds):
        s,w=kd[kn]; N={}; g=int(105/s); c,sn=math.cos(an),math.sin(an)
        for i in range(-g,g+1):
            for j in range(-g,g+1):
                x,y=cx+c*i*s-sn*j*s,cy+sn*i*s+c*j*s
                if 6<x<S-6 and 6<y<S-6 and dist(x,y)==k and r.random()>.06: N[i,j]=(x,y)
        E=set(); used=set()
        def ok(a,b):
            dx,dy=b[0]-a[0],b[1]-a[1]; return b in N and not (dx and dy and (((a[0]+dx,a[1]),(a[0],a[1]+dy)) in used or ((a[0],a[1]+dy),(a[0]+dx,a[1])) in used))
        def add(a,b): used.add((a,b)); used.add((b,a)); E.add((a,b))
        seen=set()
        for st in N:
            if st in seen: continue
            seen.add(st); Q=[(st,None)]
            while Q:
                a,d=Q[-1]; O=[(dx,dy) for dx in(-1,0,1) for dy in(-1,0,1) if (dx or dy) and (a[0]+dx,a[1]+dy) not in seen and ok(a,(a[0]+dx,a[1]+dy))]
                if not O: Q.pop(); continue
                O.sort(key=lambda o:r.random()+(0 if d is None else .55*(abs(o[0]-d[0])+abs(o[1]-d[1])>1)+.05*(o!=d))); o=O[0]; b=(a[0]+o[0],a[1]+o[1]); add(a,b); seen.add(b); Q.append((b,o))
        deg={}
        for a,b in E: deg[a]=deg.get(a,0)+1; deg[b]=deg.get(b,0)+1
        for a in list(N):
            for dx,dy in((1,0),(0,1),(1,1),(1,-1),(-1,0),(0,-1),(-1,-1),(-1,1)):
                b=(a[0]+dx,a[1]+dy)
                if b in N and (a,b) not in used and ok(a,b) and r.random()<(.34 if deg.get(a,0)<2 else .035): add(a,b); deg[a]=deg.get(a,0)+1; deg[b]=deg.get(b,0)+1
        for a,b in E: line(N[a],N[b],w*r.choice((.8,1,1,1.12)))
        ends.append(N)
    P=[(p,k) for k,N in enumerate(ends) for p in N.values()]; XY=np.array([p for p,k in P]); KK=np.array([k for p,k in P])
    pairs={}
    for i,(p,k) in enumerate(P): # seams between districts, some knitted, some with one single way through
        d=np.hypot(XY[:,0]-p[0],XY[:,1]-p[1]); 
        for j in np.nonzero((KK!=k)&(d>2.5)&(d<11))[0]: pairs.setdefault((min(k,KK[j]),max(k,KK[j])),[]).append((d[j],i,int(j)))
    for v in pairs.values():
        for t in range(r.choice((1,1,1,2))): d,i,j=r.choice(v); line(P[i][0],P[j][0],1.7)
    m.L[np.array(im)>0]=m.new('tunnel')
    rg={'boiler':(9,17),'tank':(8,16),'elec':(4,7),'store':(4,10),'brick':(5,10)}; T=[]
    for t in range(9000):
        if len(T)>=330: break
        x,y=r.uniform(12,S-12),r.uniform(12,S-12); k=dist(x,y); kn,an=seeds[k][2:]; a,b=rg[kn]; w,h=r.uniform(a,b),r.uniform(a*.8,b*.8); R=math.hypot(w,h)/2
        if any(math.hypot(x-X,y-Y)<R+Q+1 for X,Y,Q in T): continue
        T.append((x,y,R)); h_=Map(math.ceil(w*PX)/PX,math.ceil(h*PX)/PX,t); mk=None
        if kn=='tank' and r.random()<.6: yy,xx=np.ogrid[:h_.H,:h_.W]; mk=((xx-h_.W/2)/(h_.W/2))**2+((yy-h_.H/2)/(h_.H/2))**2<1
        h_.L[:]=h_.new(kn); q=(w,h)
        if kn in('boiler','tank','brick') and min(q)>8 and r.random()<.5: # machines boxed in: a lane runs round them
            u,v=r.uniform(1.5,2.2),r.uniform(1.5,2.2); h_.wall((u,v,w-u,h-v)); 
            if min(w-2*u,h-2*v)>3: h_.L[int((v+.5)*PX):int((h-v-.5)*PX),int((u+.5)*PX):int((w-u-.5)*PX)]=h_.new(kn)
        elif kn!='elec':
            for c in range(r.randint(1,5)):
                X,Y=r.uniform(1.6,w-1.6),r.uniform(1.6,h-1.6)
                if r.random()<.6 and min(q)>6: h_.disc(X,Y,r.uniform(.6,1.3),0)
                else: h_.wall((X-1.2,Y-.5,X+1.2,Y+.5))
        stamp(m,h_,x,y,an+r.choice((0,0,.785)),mk)
    folds(m,14,('boiler','tank')); finish(m,lambda a,b:.06,lambda a,b:1.0,cross=.5); return m
def suburb():
    S=700; m=Map(S,S,9+SEED); r=m.r; cor=[]; B=[]
    split((-10,-10,S+10,S+10),70,30,r,B,lambda d:(8,7,6,6,5,4,4)[min(d,6)],cor,pin=.8,stop=.4)
    def warp(x,y): return x+9*math.sin(y/21+1)+8*math.sin(x/43+y/27),y+9*math.sin(x/23+2)+8*math.sin(y/41-x/29)
    im=Image.new('L',(m.W,m.H),0); D=ImageDraw.Draw(im); roads=[]
    for c in cor:
        hor=c[2]-c[0]>c[3]-c[1]; w=min(c[2]-c[0],c[3]-c[1]); n=max(c[2]-c[0],c[3]-c[1]); k=int(n/2)
        roads.append(([warp(c[0]+n*t/k,(c[1]+c[3])/2) if hor else warp((c[0]+c[2])/2,c[1]+n*t/k) for t in range(k+1)],w))
    for b in B: # a cul-de-sac or two into every block
        for t in range(r.choice((1,1,2))):
            x0,y0,x1,y1=b; s=r.randint(0,3); u=r.uniform(.3,.7); l=r.uniform(.42,.6)
            p,q=[((x0+(x1-x0)*u,y0-3),(x0+(x1-x0)*u,y0+(y1-y0)*l)),((x0+(x1-x0)*u,y1+3),(x0+(x1-x0)*u,y1-(y1-y0)*l)),((x0-3,y0+(y1-y0)*u),(x0+(x1-x0)*l,y0+(y1-y0)*u)),((x1+3,y0+(y1-y0)*u),(x1-(x1-x0)*l,y0+(y1-y0)*u))][s]
            roads.append(([warp(p[0]+(q[0]-p[0])*i/20,p[1]+(q[1]-p[1])*i/20) for i in range(21)],6)); e=roads[-1][0][-1]; D.ellipse([(e[0]-8)*PX,(e[1]-8)*PX,(e[0]+8)*PX,(e[1]+8)*PX],fill=1)
    for p,w in roads: 
        D.line([(a*PX,b*PX) for a,b in p],fill=1,width=int(w*PX),joint='curve')
    road=np.array(im)>0; m.road=road; grass=m.new('yard'); m.L[:]=grass; 
    # houses along the streets, some of them grown together
    from collections import deque
    occ=Image.fromarray((road*255).astype(np.uint8)); OD=ImageDraw.Draw(occ); H=[]; hid=Image.new('I',(m.W,m.H),0); HD=ImageDraw.Draw(hid)
    cand=[]
    for p,w in roads:
        acc=0
        for i in range(1,len(p)):
            acc+=math.dist(p[i],p[i-1])
            if acc>1.5:
                acc=0; a=math.atan2(p[i][1]-p[i-1][1],p[i][0]-p[i-1][0])
                for s in(-1,1): cand.append((p[i],a,s,w))
    r.shuffle(cand); oc=np.array(occ)
    def corners(cx,cy,a,w,d): ca,sa=math.cos(a),math.sin(a); return [(cx+ca*x-sa*y,cy+sa*x+ca*y) for x,y in((-w/2,-d/2),(w/2,-d/2),(w/2,d/2),(-w/2,d/2))]
    cand+=[((r.uniform(4,S-4),r.uniform(4,S-4)),r.uniform(0,6.28),1,None) for q in range(42000)]
    BG=[]
    while len(BG)<26:
        x,y=r.uniform(40,S-40),r.uniform(40,S-40)
        if all(math.dist((x,y),q)>78 for q in BG): BG.append((x,y))
    cand=[((x,y),r.uniform(0,6.28),1,-1) for x,y in BG]+cand
    for (x,y),a,s,rw in cand:
        gp=r.choice((.8,1.6,2.6,3.2)) if rw else r.choice((1.6,2.4,3))
        w,d=r.choice(((10,9),(12,9),(13,10),(9,9),(15,9))) if rw!=-1 else (r.uniform(30,78),r.uniform(20,42))
        if rw==-1: rw=None; big=True
        else: big=False
        g=(rw/2+r.choice((2.5,3.5,5))+d/2) if rw else 0; cx,cy=x-math.sin(a)*s*g,y+math.cos(a)*s*g
        if not(8<cx<S-8 and 8<cy<S-8): continue
        t=Image.new('1',(int(w+9)*PX*2,int(d+9)*PX*2)); ox,oy=int(cx*PX)-t.size[0]//2,int(cy*PX)-t.size[1]//2
        ImageDraw.Draw(t).polygon([(u*PX-ox,v*PX-oy) for u,v in corners(cx,cy,a,w+gp,d+gp)],fill=1); T=np.array(t)
        y0,x0=max(0,oy),max(0,ox); y1,x1=min(m.H,oy+T.shape[0]),min(m.W,ox+T.shape[1]); Q=T[y0-oy:y1-oy,x0-ox:x1-ox]
        if big: # the street gives way to it
            road[y0:y1,x0:x1][Q]=False
        elif (oc[y0:y1,x0:x1][Q]>0).any(): continue
        oc[y0:y1,x0:x1][Q]=255; H.append((cx,cy,a if s<0 else a+math.pi,w,d))
    # fences: the lines halfway between neighbouring houses, open here and there
    xs=np.arange(0,m.W,2)/PX; ys=np.arange(0,m.H,2)/PX; X,Y=np.meshgrid(xs,ys); best=np.full(X.shape,1e9); own=np.zeros(X.shape,np.int32)
    for i,(cx,cy,a,w,d) in enumerate(H):
        g=w/2+34; sl=(slice(max(0,int((cy-g)*PX/2)),int((cy+g)*PX/2)),slice(max(0,int((cx-g)*PX/2)),int((cx+g)*PX/2))); ca,sa=math.cos(a),math.sin(a); dx,dy=X[sl]-cx,Y[sl]-cy; u=np.maximum(np.abs(ca*dx+sa*dy)-w/2,0); v=np.maximum(np.abs(-sa*dx+ca*dy)-d/2,0); q=np.hypot(u,v); z=q<best[sl]; best[sl][z]=q[z]; own[sl][z]=i+1
    own=np.kron(own,np.ones((2,2),np.int32))[:m.H,:m.W]; e=np.zeros_like(own,bool); e[:,1:]|=own[:,1:]!=own[:,:-1]; e[1:]|=own[1:]!=own[:-1]
    near=np.zeros_like(road)
    rd=np.array(Image.fromarray((road*255).astype(np.uint8)).resize((m.W//4,m.H//4)).filter(__import__('PIL.ImageFilter',fromlist=['x']).MaxFilter(5)).resize((m.W,m.H)))>127
    gap=np.zeros((m.H,m.W),bool)
    for t in range(1500): x,y=r.uniform(0,S),r.uniform(0,S); q=r.uniform(.7,1.6); gap[int((y-q)*PX):int((y+q)*PX),int((x-q)*PX):int((x+q)*PX)]=1
    pairs=(np.minimum(own[:,1:],own[:,:-1])*7919+np.maximum(own[:,1:],own[:,:-1])*104729)%100; pr=np.zeros_like(own); pr[:,1:]=pairs
    pr[1:]=np.maximum(pr[1:],((np.minimum(own[1:],own[:-1])*7919+np.maximum(own[1:],own[:-1])*104729)%100)*(own[1:]!=own[:-1]))
    m.L[e&~rd&~gap&(pr>6)]=0
    # tall hedges between garden and street, open where the front path runs
    dil=np.array(Image.fromarray((road*255).astype(np.uint8)).filter(__import__('PIL.ImageFilter',fromlist=['x']).MaxFilter(13)))>127; dil2=np.array(Image.fromarray((road*255).astype(np.uint8)).filter(__import__('PIL.ImageFilter',fromlist=['x']).MaxFilter(17)))>127
    ha=np.array([(0,0,0,0)]+[(h[0],h[1],math.cos(h[2]),math.sin(h[2])) for h in H]); hh=np.array([0]+[r.random()<.84 for h in H]); yy,xx=np.nonzero(dil2&~dil); o=own[yy,xx]; q=ha[o]; u=(xx/PX-q[:,0])*q[:,2]+(yy/PX-q[:,1])*q[:,3]; z=(hh[o]>0)&(np.abs(u)>1.1)&~gap[yy,xx]; hedge=np.zeros_like(road); hedge[yy[z],xx[z]]=1; m.L[hedge]=0
    sh=m.new('shut'); N0=0
    for t in range(9000):
        if N0>=430: break
        x,y=r.uniform(8,S-8),r.uniform(8,S-8); a=r.uniform(0,3.14); w,d=r.choice(((3,2.4),(4,3),(2.4,2.4),(6,3.4))); k=poly(m,rect(x,y,w+1.6,d+1.6,a))
        if k is None or (oc[k[1]][k[0]]>0).any(): continue
        k=poly(m,rect(x,y,w,d,a)); m.L[k[1]][k[0]]=sh; N0+=1
    for t in range(1500):
        x,y=r.uniform(8,S-8),r.uniform(8,S-8); a=r.uniform(0,3.14); k=poly(m,rect(x,y,r.uniform(3,9),.6,a))
        if k is not None and not (oc[k[1]][k[0]]>0).any(): m.L[k[1]][k[0]]=0
    m.L[road]=m.new('road')
    # houses: real rooms inside, every one with a front and a back door
    OP=[]
    for i,(cx,cy,a,w,d) in enumerate(H):
        h=Map(w,d,1000+i); R=[]; opened=r.random()<.42 or w>28; OP.append(opened); h.L[:]=0
        if w>28: bands(h,(0,0,w,d),dict(cor=(1.1,1.8),band=(5,9.5),chunk=(6,14),cross=(1.1,1.5),pc=.6,absorb=.6,door=.4,stub=.3),lambda q:split(q,h.r.uniform(4,6),2.2,h.r,R,pin=.3,stop=.3),'in')
        else: split((0,0,w,d),r.uniform(4.6,6),2.2,h.r,R,pin=.3,stop=.3)
        for b in R: h.room(b,'in' if opened else 'shut',1)
        h.frame(1)
        if w>28: tangle(h,3,(7,12),'in',[warren('in','in',4,1.9)],keep=.7); relabel(h,1.5)
        h.noc=np.zeros_like(h.L,bool); connect(h,lambda p,q:.4,lambda p,q:.95)
        n=0
        for side in((0,1)*(9 if w>28 else 2)) if opened else (): # doors
            for t in range(30):
                x=h.r.randint(6,h.W-8)
                Y=slice(h.H-3,h.H) if side==0 else slice(0,3); k=h.L[h.H-4,x] if side==0 else h.L[3,x]; k2=h.L[h.H-4,x+3] if side==0 else h.L[3,x+3]
                if k and k==k2: h.L[Y,x:x+4]=k; break
        base=len(m.kind); m.kind+=['in' if opened else 'shut']*len(h.kind); m.box+=[None]*len(h.kind)
        ca,sa=math.cos(a),math.sin(a); x0,x1=int((cx-w)*PX),int((cx+w)*PX); y0,y1=int((cy-w)*PX),int((cy+w)*PX); x0,y0=max(0,x0),max(0,y0); x1,y1=min(m.W,x1),min(m.H,y1)
        yy,xx=np.mgrid[y0:y1,x0:x1]; dx,dy=(xx+.5)/PX-cx,(yy+.5)/PX-cy; u=((ca*dx+sa*dy+w/2)*PX).astype(int); v=((-sa*dx+ca*dy+d/2)*PX).astype(int)
        q=(ca*dx+sa*dy>-w/2)&(ca*dx+sa*dy<w/2)&(-sa*dx+ca*dy>-d/2)&(-sa*dx+ca*dy<d/2); z=np.where(q,h.L[np.clip(v,0,h.H-1),np.clip(u,0,h.W-1)],-1); t=m.L[y0:y1,x0:x1]; t[q]=np.where(z[q]>0,z[q]+base,0)
    m.houses=H; m.frame(4); relabel(m,.3); m.noc=np.zeros_like(m.L,bool); connect(m,lambda a,b:.03,lambda a,b:1.0,lambda a,b:1,4,lambda a,b:'shut' in(a,b) or (a!=b and 'in' in(a,b)),cross=1)
    T=[(h[0],h[1],h[2]) for h,o in zip(H,OP) if o and h[3]<20]; r.shuffle(T); F=[]
    for t in T:
        if len(F)<28 and all(math.dist(t[:2],f[:2])>60 for f in F): F.append([*t,0])
    left=list(range(len(F))); no=0
    while len(left)>1: i=left.pop(0); no+=1; j=r.choice(left[len(left)//2:]); left.remove(j); F[i][3]=F[j][3]=no
    m.folds=F; return m
if __name__=='__main__':
    n=sys.argv[1]; t0=time.time(); m=globals()[n](); K=sorted(set(m.kind)); code=np.array([K.index(k) for k in m.kind],np.uint8); a=np.where(m.L>0,code[m.L]+1,0).astype(np.uint8); b=a.copy()
    if n=='suburb': b[a==K.index('shut')+1]=0
    (b>0).astype(np.uint8).tofile(n+'.bin'); np.savez_compressed(n+'.npz',a=a,K=np.array(K),L=m.L.astype(np.int32),doors=m.doors,cols=np.array(m.cols or [(0,0,0)]),lines=np.array(m.lines or [(0,)*5]),houses=np.array(getattr(m,'houses',[(0,)*5])),folds=np.array(getattr(m,'folds',[(0,)*4]))); c={}
    u,i=np.unique(m.L,return_index=True)
    for l in u:
        if l: c[m.kind[l]]=c.get(m.kind[l],0)+1
    print(n,m.W,m.H,c,'houses',len(getattr(m,'houses',[])),'folds',len(getattr(m,'folds',[])),f'{time.time()-t0:.0f}s')
