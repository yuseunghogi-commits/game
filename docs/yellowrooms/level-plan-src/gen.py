import sys; from lib import *
def pipes():
    m=Map(300,300,int(sys.argv[2]) if len(sys.argv)>2 else 2); r=m.r; im=Image.new('L',(m.W,m.H),0); D=ImageDraw.Draw(im)
    # five districts, each with its own spacing and habits
    seeds=[(60,60,'boiler',11,2.3),(235,70,'tank',12.5,2.2),(150,150,'elec',6.2,1.6),(60,235,'store',9,2.0),(240,235,'brick',8,2.4),(150,30,'elec',6.8,1.6),(150,275,'boiler',11,2.3)]
    def dist(x,y): return min(range(len(seeds)),key=lambda k:math.hypot(x-seeds[k][0],y-seeds[k][1])+9*math.sin(x/19+k)+9*math.sin(y/23+2*k))
    def line(p,q,w,v=255):
        m.lines.append((*p,*q,w))
        D.line([p[0]*PX,p[1]*PX,q[0]*PX,q[1]*PX],fill=v,width=int(w*PX)); 
        for a in (p,q): D.ellipse([(a[0]-w/2)*PX,(a[1]-w/2)*PX,(a[0]+w/2)*PX,(a[1]+w/2)*PX],fill=v)
    ends=[]
    for k,(cx,cy,kd,s,w) in enumerate(seeds):
        ox,oy=r.uniform(0,s),r.uniform(0,s); N={}
        for i in range(int(300/s)+1):
            for j in range(int(300/s)+1):
                x,y=ox+i*s,oy+j*s
                if 6<x<294 and 6<y<294 and dist(x,y)==k and r.random()>.07: N[i,j]=(x,y)
        E=set(); used=set()
        def ok(a,b):
            dx,dy=b[0]-a[0],b[1]-a[1]
            return b in N and not (dx and dy and (((a[0]+dx,a[1]),(a[0],a[1]+dy)) in used or ((a[0],a[1]+dy),(a[0]+dx,a[1])) in used))
        def add(a,b): used.add((a,b)); used.add((b,a)); E.add((a,b))
        seen=set()
        for st in N:
            if st in seen: continue
            seen.add(st); S=[(st,None)]
            while S:
                a,d=S[-1]; O=[(dx,dy) for dx in(-1,0,1) for dy in(-1,0,1) if (dx or dy) and (a[0]+dx,a[1]+dy) not in seen and ok(a,(a[0]+dx,a[1]+dy))]
                if not O: S.pop(); continue
                O.sort(key=lambda o:r.random()+(0 if d is None else .55*(abs(o[0]-d[0])+abs(o[1]-d[1])>1)+.2*(o!=d))); o=O[0]; b=(a[0]+o[0],a[1]+o[1]); add(a,b); seen.add(b); S.append((b,o))
        deg={}
        for a,b in E: deg[a]=deg.get(a,0)+1; deg[b]=deg.get(b,0)+1
        for a in list(N):
            for dx,dy in ((1,0),(0,1),(1,1),(1,-1),(-1,0),(0,-1),(-1,-1),(-1,1)):
                b=(a[0]+dx,a[1]+dy)
                if b in N and (a,b) not in used and ok(a,b) and r.random()<(.75 if deg.get(a,0)<2 else .13): add(a,b); deg[a]=deg.get(a,0)+1; deg[b]=deg.get(b,0)+1
        for a,b in E: line(N[a],N[b],w*r.choice((.85,1,1,1.12)))
        # some tunnels run double, a wall apart
        ends.append((k,N,deg,s,w,kd))
    # trunks between the districts
    for a,b in ((0,2),(1,2),(3,2),(4,2),(0,3),(1,4),(5,1),(5,0),(6,3),(6,4),(5,2),(6,2)):
        A=min(ends[a][1].values(),key=lambda p:math.hypot(p[0]-(seeds[a][0]*.45+seeds[b][0]*.55),p[1]-(seeds[a][1]*.45+seeds[b][1]*.55))+r.uniform(0,14))
        B=sorted(ends[b][1].values(),key=lambda p:math.hypot(p[0]-A[0],p[1]-A[1])+r.uniform(0,12))[0]
        dx,dy=B[0]-A[0],B[1]-A[1]; g=min(abs(dx),abs(dy)); M=(A[0]+math.copysign(g,dx),A[1]+math.copysign(g,dy)); line(A,M,2.4); line(M,B,2.4)
    for k in range(6):
        for (a,N1) in [(k,ends[k][1])]:
            for t in range(26):
                p=r.choice(list(N1.values())); O=[q for e in ends if e[0]!=k for q in e[1].values() if 5<math.hypot(q[0]-p[0],q[1]-p[1])<13]
                if O: line(p,r.choice(O),1.8)
    tun=np.array(im)>0; m.L[tun]=m.new('tunnel')
    # machine rooms: walls round them, tunnels break in where they meet
    kinds={'boiler':(9,15),'tank':(8,14),'elec':(4,7),'store':(4,9),'brick':(5,9)}
    taken=[]
    for t in range(1400):
        x,y=r.uniform(10,290),r.uniform(10,290); kd=seeds[dist(x,y)][2]; a,b=kinds[kd]; w,h=r.uniform(a,b),r.uniform(a*.8,b*.8); lim=62
        if any(abs(x-X)<(w+W)/2+1.5 and abs(y-Y)<(h+H)/2+1.5 for X,Y,W,H in taken) or len(taken)>=110: continue
        taken.append((x,y,w,h)); x0,y0,x1,y1=[int(v*PX) for v in (x-w/2,y-h/2,x+w/2,y+h/2)]
        i=m.new(kd,(x-w/2,y-h/2,x+w/2,y+h/2)); s0=m.L[y0:y1,x0:x1]
        if kd=='tank' and r.random()<.6:
            yy,xx=np.ogrid[:y1-y0,:x1-x0]; q=((xx-(x1-x0)/2)/((x1-x0)/2))**2+((yy-(y1-y0)/2)/((y1-y0)/2))**2<1; s0[q]=i
        else: s0[:]=i
        for c in range(r.randint(1,4) if kd in('boiler','tank') else 0):
            cx,cy=r.uniform(x-w/2+2,x+w/2-2),r.uniform(y-h/2+2,y+h/2-2)
            if r.random()<.6: m.disc(cx,cy,r.uniform(.6,1.3),0)
            else: m.wall((cx-1.5,cy-.6,cx+1.5,cy+.6))
    m.frame(4); m.connect(lambda a,b:.10,lambda a,b:1.0,tmax=5)
    return m
def pools():
    m=Map(300,270,4); r=m.r; B=[]
    A=[]; split((1,1,299,269),70,34,r,A,pin=.8)
    for a in A:
        q=r.choice((13,17,21,26,34)); split(a,q,max(3.2,q*.30),r,B,pin=.42,stop=.35)
    for n,b in enumerate(B):
        w,h=b[2]-b[0],b[3]-b[1]; t=r.random(); k='deep' if t<.10 else 'dry' if t<.27 else 'dark' if t<.35 else 'water'; mn=min(w,h)
        if mn>9 and r.random()<.24 and max(w,h)<mn*1.5: # a round hall inside its block, small dry niches in the corners
            i=m.room(b,'dry',2); m.wall(b); i=m.new(k,b); R=mn/2-.8; m.disc((b[0]+b[2])/2,(b[1]+b[3])/2,R,i)
            if R>6: m.disc((b[0]+b[2])/2,(b[1]+b[3])/2,R*.42,0); j=m.new('deep' if r.random()<.5 else 'odd',b); m.disc((b[0]+b[2])/2,(b[1]+b[3])/2,R*.42-.7,j)
            continue
        i=m.room(b,k,2)
        if mn>9 and r.random()<.75: # posts: a grid that never quite fits the room
            sx,sy=r.uniform(3,5.2),r.uniform(3,5.2); rd=r.uniform(.28,.6); ox,oy=r.uniform(1.6,sx),r.uniform(1.6,sy); sq=r.random()<.5
            for x in np.arange(b[0]+ox,b[2]-1,sx):
                for y in np.arange(b[1]+oy,b[3]-1,sy):
                    if r.random()<.08: continue
                    if sq: m.wall((x-rd,y-rd,x+rd,y+rd))
                    else: m.disc(x,y,rd,0)
        if mn>13 and r.random()<.6: # a room standing in the room
            c=(b[0]+w*r.uniform(.2,.36),b[1]+h*r.uniform(.2,.36),b[2]-w*r.uniform(.2,.36),b[3]-h*r.uniform(.2,.36)); m.wall(c); m.room(c,'odd' if r.random()<.5 else 'deep',2)
        elif mn>8 and r.random()<.6: # loose walls
            for z in range(r.randint(1,3)):
                x,y=r.uniform(b[0]+2,b[2]-2),r.uniform(b[1]+2,b[3]-2); l=r.uniform(3,mn*.6)
                m.wall((x,y,min(x+l,b[2]-1.5),y+.5) if r.random()<.5 else (x,y,x+.5,min(y+l,b[3]-1.5)))
    m.frame(4)
    # round tunnels that cut corners through everything
    lab=[]
    for t in range(9):
        x,y=r.uniform(40,260),r.uniform(40,230); R=r.uniform(16,34); a0=r.uniform(0,360); im=Image.new('L',(m.W,m.H)); D=ImageDraw.Draw(im); e=a0+r.uniform(120,230)
        D.arc([(x-R-1.8)*PX,(y-R-1.8)*PX,(x+R+1.8)*PX,(y+R+1.8)*PX],a0,e,fill=1,width=int(3.6*PX)); D.arc([(x-R-1.2)*PX,(y-R-1.2)*PX,(x+R+1.2)*PX,(y+R+1.2)*PX],a0-1,e+1,fill=2,width=int(2.4*PX)); q=np.array(im); m.L[q==1]=0; i=m.new('ring'); m.L[q==2]=i
    m.frame(4); relabel(m)
    m.connect(lambda a,b:.34 if 'ring' not in(a,b) else .12,lambda a,b:r.choice((1.2,1.6,2.2,3.2,4.6)) if 'odd' not in(a,b) else 1.1,tmax=6); return m
def districts(m,mx,mn):
    A=[]; split((1,1,m.w-1,m.d-1),mx,mn,m.r,A,pin=.85,stop=.3); return A
def pick(P,d=.3): return lambda a,b:P.get(frozenset((a,b)),d)
def hotel():
    m=Map(270,210,5); r=m.r
    def guest(b):
        S=[]; split(b,r.uniform(5.6,7.6),3.1,r,S,pin=.25,stop=.35)
        for s in S:
            w,h=s[2]-s[0],s[3]-s[1]
            if r.random()<.05: m.room(s,'odd',1); continue
            m.room(s,'room',1)
            if w>4.2 and h>4.2 and r.random()<.6:
                x=s[0] if r.random()<.5 else s[2]-2.1; y=s[1] if r.random()<.5 else s[3]-1.8; c=(x,y,x+2.1,y+1.8); m.wall(c); m.room(c,'bath',1)
    def staff(b):
        S=[]; split(b,r.uniform(5,9),2.6,r,S,pin=.2,stop=.35)
        for s in S: m.room(s,'staff',1)
    for n,b in enumerate(districts(m,74,36)):
        if n%5==3: bands(m,b,dict(cor=(1.3,1.7),band=(5,9),chunk=(8,20),cross=(1.2,1.6),pc=.8,absorb=.3,door=.3,stub=.25),staff)
        else: bands(m,b,dict(cor=(1.7,2.6),band=(5.5,12.5),chunk=(9,24),cross=(1.5,2.3),pc=.75,absorb=.33,door=.35,stub=.25),guest)
    for b,k in place(m,[(30,22,'ball'),(24,17,'dining'),(30,22,'ball'),(18,14,'lounge'),(16,12,'lounge'),(14,14,'lounge'),(13,10,'lounge'),(20,12,'dining')],gap=17,edge=15):
        big=b[2]-b[0]>22 or b[3]-b[1]>22; ringed(m,b,k,2.4,n=3 if k=='ball' else 2 if r.random()<.5 else 1); w,h=b[2]-b[0],b[3]-b[1]
        for x in np.linspace(b[0]+3,b[2]-3,max(3,int(w/4.5))):
            for y in np.linspace(b[1]+3,b[3]-3,max(3,int(h/4.5))):
                if big and b[0]+w*.3<x<b[2]-w*.3 and b[1]+h*.3<y<b[3]-h*.3: continue
                m.wall((x-.35,y-.35,x+.35,y+.35))
        if k=='ball': c=(b[0]+w*.36,b[1]+h*.36,b[2]-w*.36,b[3]-h*.36); m.wall(c); m.room(c,'odd',1)
    m.frame(4); relabel(m); H=frozenset
    m.connect(pick({H(('hall','room')):.42,H(('hall',)):.9,H(('room',)):.13,H(('hall','ball')):.8,H(('hall','staff')):.4,H(('staff',)):.3,H(('hall','odd')):.6,H(('room','bath')):.04,H(('hall','bath')):0,H(('bath',)):.05,H(('niche','hall')):.6},.25),lambda a,b:1.5 if a==b=='hall' else 2 if 'ball' in(a,b) or 'dining' in(a,b) else .9,lambda a,b:9 if a==b=='hall' else 3 if 'hall' in(a,b) else .4 if 'bath' in(a,b) else 1,tmax=5); return m
def school():
    m=Map(280,160,3); r=m.r
    def cls(b):
        S=[]; split(b,r.uniform(8.6,10.6),5.2,r,S,pin=.15,stop=.45)
        for s in S:
            k='class' if r.random()<.92 else 'odd'; m.room(s,k,1); w,h=s[2]-s[0],s[3]-s[1]
            if k=='class' and w>7.5 and r.random()<.28: c=(s[2]-2.3,s[1],s[2],s[3]); m.wall(c); m.room(c,'store',1)
            elif k=='class' and w>8 and h>8 and r.random()<.35: c=(s[0]+w*.3,s[1]+h*.3,s[2]-w*.3,s[3]-h*.3); m.wall(c); m.room(c,'class',1)
    for n,b in enumerate(districts(m,84,40)): bands(m,b,dict(cor=(2.6,4.0),band=(8,11.5),chunk=(16,34),cross=(2.2,3.2),pc=.8,absorb=.22,door=.3,stub=.3),cls)
    for b,k in place(m,[(30,20,'yard'),(24,16,'gym'),(22,15,'library'),(18,14,'yard'),(15,12,'yard'),(13,10,'yard'),(17,13,'hall2'),(10,10,'yard')],gap=13,edge=9):
        ringed(m,b,k,2.8,n=2 if k=='yard' and b[2]-b[0]>16 else 1); w,h=b[2]-b[0],b[3]-b[1]
        if k=='yard':
            for x in np.arange(b[0],b[2],2.6):
                for y in(b[1]-.3,b[3]-.1): m.wall((x,y,x+.5,y+.4))
            c=(b[0]+w*.36,b[1]+h*.34,b[2]-w*.36,b[3]-h*.34); m.wall(c); m.room(c,'odd',1)
        if k=='library':
            for y in np.arange(b[1]+1.8,b[3]-1.5,1.9):
                x=b[0]+1.2
                while x<b[2]-2.6: l=r.uniform(2,6); m.wall((x,y,min(x+l,b[2]-1.2),y+.5)); x+=l+r.uniform(1.1,2)
        if k in('gym','hall2'):
            for t in range(9): x,y=r.uniform(b[0]+2,b[2]-6),r.uniform(b[1]+2,b[3]-2); m.wall((x,y,x+r.uniform(2,5),y+.4))
    m.frame(4); relabel(m); H=frozenset
    m.connect(pick({H(('hall','class')):.6,H(('hall',)):.95,H(('class',)):.3,H(('hall','yard')):1,H(('hall','odd')):.6,H(('niche','hall')):.6},.35),lambda a,b:2 if a==b=='hall' else 1.5 if 'yard' in(a,b) else 1.0,lambda a,b:9 if a==b=='hall' else 3 if 'hall' in(a,b) else 1,tmax=5); return m
def mall():
    m=Map(300,180,8); r=m.r
    def shops(b):
        S=[];c=[]; split(b,13,5,r,S,lambda d:1.5,c,pin=.45,stop=.5)
        for q in c: m.room(q,'service')
        for s in S:
            T=[]; split(s,r.uniform(6.5,11.5),3.2,r,T,pin=.15,stop=.4)
            for t in T:
                k='shop' if r.random()<.9 else 'odd'; m.room(t,k,1); tw,th=t[2]-t[0],t[3]-t[1]
                if tw>6.5 and th>6.5 and r.random()<.5: c0=(t[0]+tw*.3,t[1]+th*.3,t[2]-tw*.28,t[3]-th*.28); m.wall(c0); m.room(c0,'odd' if r.random()<.35 else 'shop',1)
                elif tw>5 and th>5 and r.random()<.35:
                    for z in np.arange(t[1]+1.5,t[3]-1.2,1.9): m.wall((t[0]+1.2,z,t[2]-1.4,z+.5))
    for n,b in enumerate(districts(m,96,50)): bands(m,b,dict(cor=(3.6,7),band=(13,21),chunk=(18,38),cross=(2.4,5),pc=.85,absorb=.3,door=.25,stub=.3),shops,'way')
    # two ways cut slantwise through everything, their shopfronts stepped like saw teeth
    for (x,y),(dx,dy),n in (((18,30),(3,1.5),66),((250,14),(-1.5,3),46),((40,168),(3,-1.5),46)):
        way=m.new('way')
        for i in range(n):
            q=(x+dx*i,y+dy*i); X0,Y0,X1,Y1=[int(v*PX) for v in (q[0]-3.2,q[1]-3.2,q[0]+3.2,q[1]+3.2)]
            if i and i%13==0: way=m.new('way')
            if X0<8 or Y0<8 or X1>m.W-8 or Y1>m.H-8: continue
            t=m.L[Y0-1:Y1+1,X0-1:X1+1]; mk=np.array([m.kind[k]!='way' or k<way-9 for k in range(len(m.kind))])
            keep=np.isin(t,getattr(m,'ws',[-1])); t[~keep]=0; u=m.L[Y0:Y1,X0:X1]; u[:]=way; m.ws=getattr(m,'ws',[])+[way]
    for b,k in place(m,[(34,22,'market'),(26,18,'food'),(22,16,'cinema'),(22,18,'market'),(15,15,'court'),(18,12,'food'),(12,12,'court')],gap=14,edge=9):
        ringed(m,b,k,4 if k!='market' else 3,'way',n=1); w,h=b[2]-b[0],b[3]-b[1]
        if k=='market':
            for x in np.arange(b[0]+2,b[2]-1.8,2.2):
                y=b[1]+1.6
                while y<b[3]-3: l=r.uniform(2.5,8); m.wall((x,y,x+.8,min(y+l,b[3]-1.6))); y+=l+r.uniform(1.4,2.4)
        elif k=='court': c=(b[0]+w*.3,b[1]+h*.3,b[2]-w*.3,b[3]-h*.3); m.wall(c); m.room(c,'odd',1)
        else:
            for t in range(26 if k=='food' else 12): x,y=r.uniform(b[0]+1.5,b[2]-1.5),r.uniform(b[1]+1.5,b[3]-1.5); s=r.uniform(.4,1.2); m.wall((x-s,y-.4,x+s,y+.4))
    m.frame(4); relabel(m); H=frozenset
    m.connect(pick({H(('way','shop')):.6,H(('way',)):.95,H(('service',)):.95,H(('shop',)):.2,H(('service','shop')):.33,H(('service','way')):.5,H(('market','way')):.9},.35),lambda a,b:3.6 if a==b=='way' else r.choice((1.6,2.4,3.6)) if 'way' in(a,b) else 1.0,lambda a,b:9 if a==b=='way' else 3 if 'way' in(a,b) else 1,tmax=5); return m
def court():
    m=Map(200,160,6); r=m.r
    def cells(b):
        S=[]; split(b,r.uniform(3.8,6),2.2,r,S,pin=.25,stop=.4)
        for s in S: m.room(s,'cell' if r.random()<.94 else 'odd',1)
    for n,b in enumerate(districts(m,56,28)): bands(m,b,dict(cor=(1.2,2.2),band=(4,9.5),chunk=(6,18),cross=(1.1,1.8),pc=.8,absorb=.36,door=.35,stub=.3),cells)
    C=[(66,64,29,25),(148,44,19,15),(150,112,17,20),(40,128,15,11),(104,128,11,9),(18,30,8,12),(112,20,9,7),(182,82,7,7),(20,80,6,8),(112,92,7,6),(180,140,8,8)]
    for n,(x,y,a,b) in enumerate(C):
        P=[(x-a,y-b*.62,x+a,y+b*.7),(x-a*.7,y-b,x+a*.55,y+b),(x-a*.2,y-b*.8,x+a*.86,y+b*.9)]
        def paint(g,i):
            for q in P: x0,y0,x1,y1=[int(v*PX) for v in (q[0]-g,q[1]-g,q[2]+g,q[3]+g)]; m.L[max(0,y0):y1,max(0,x0):x1]=i
        paint(5.4,0); paint(5.1,m.new('hall')); paint(3.7,0); w=m.new('win'); paint(3.4,w); paint(.25,0); paint(0,m.new('court',(x,y,a,b)))
        M0=m.L==w
        for q in range(-40,41):
            u=int((x+q*3.3)*PX); v=int((y+q*3.3)*PX)
            for sl in ((slice(None),slice(u,u+1)),(slice(v,v+1),slice(None))): z=m.L[sl]; z[M0[sl]]=0
    m.frame(4); relabel(m); H=frozenset
    m.connect(pick({H(('hall','cell')):.35,H(('hall',)):.9,H(('cell',)):.22,H(('hall','win')):.5,H(('win','court')):.05,H(('win',)):.35}),lambda a,b:1.1 if a==b=='hall' else .9,lambda a,b:9 if a==b=='hall' else .3 if 'court' in(a,b) else 3 if 'hall' in(a,b) else 1,tmax=5); return m
def suburb():
    m=Map(400,400,9); r=m.r; cor=[]; B=[]
    split((-10,-10,410,410),74,36,r,B,lambda d:(8,7,6,5,4,4)[min(d,5)],cor,pin=.7,stop=.35)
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
    cand+=[((r.uniform(4,396),r.uniform(4,396)),r.uniform(0,6.28),1,None) for q in range(16000)]
    cand=[((x,y),r.uniform(-.5,.5)+a0,1,-1) for x,y,a0 in ((92,118,0),(300,96,1.2),(206,226,.3),(96,316,1.5),(322,300,.2),(212,352,.6),(196,40,.1))]*1+cand
    for (x,y),a,s,rw in cand:
        gp=r.choice((.8,1.6,2.6,3.2)) if rw else r.choice((1.6,2.4,3))
        w,d=r.choice(((10,9),(12,9),(13,10),(9,9),(15,9))) if rw!=-1 else (r.uniform(36,52),r.uniform(26,34))
        if rw==-1: rw=None; big=True
        else: big=False
        g=(rw/2+r.choice((2.5,3.5,5))+d/2) if rw else 0; cx,cy=x-math.sin(a)*s*g,y+math.cos(a)*s*g
        if not(8<cx<392 and 8<cy<392): continue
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
        ca,sa=math.cos(a),math.sin(a); dx,dy=X-cx,Y-cy; u=np.maximum(np.abs(ca*dx+sa*dy)-w/2,0); v=np.maximum(np.abs(-sa*dx+ca*dy)-d/2,0); q=np.hypot(u,v); z=q<best; best[z]=q[z]; own[z]=i+1
    own=np.kron(own,np.ones((2,2),np.int32))[:m.H,:m.W]; e=np.zeros_like(own,bool); e[:,1:]|=own[:,1:]!=own[:,:-1]; e[1:]|=own[1:]!=own[:-1]
    near=np.zeros_like(road)
    rd=np.array(Image.fromarray((road*255).astype(np.uint8)).resize((m.W//4,m.H//4)).filter(__import__('PIL.ImageFilter',fromlist=['x']).MaxFilter(5)).resize((m.W,m.H)))>127
    gap=np.zeros((m.H,m.W),bool)
    for t in range(620): x,y=r.uniform(0,400),r.uniform(0,400); q=r.uniform(.7,1.6); gap[int((y-q)*PX):int((y+q)*PX),int((x-q)*PX):int((x+q)*PX)]=1
    pairs=(np.minimum(own[:,1:],own[:,:-1])*7919+np.maximum(own[:,1:],own[:,:-1])*104729)%100; pr=np.zeros_like(own); pr[:,1:]=pairs
    pr[1:]=np.maximum(pr[1:],((np.minimum(own[1:],own[:-1])*7919+np.maximum(own[1:],own[:-1])*104729)%100)*(own[1:]!=own[:-1]))
    m.L[e&~rd&~gap&(pr>6)]=0
    # tall hedges between garden and street, open where the front path runs
    dil=np.array(Image.fromarray((road*255).astype(np.uint8)).filter(__import__('PIL.ImageFilter',fromlist=['x']).MaxFilter(13)))>127; dil2=np.array(Image.fromarray((road*255).astype(np.uint8)).filter(__import__('PIL.ImageFilter',fromlist=['x']).MaxFilter(17)))>127
    ha=np.array([(0,0,0,0)]+[(h[0],h[1],math.cos(h[2]),math.sin(h[2])) for h in H]); hh=np.array([0]+[r.random()<.68 for h in H]); yy,xx=np.nonzero(dil2&~dil); o=own[yy,xx]; q=ha[o]; u=(xx/PX-q[:,0])*q[:,2]+(yy/PX-q[:,1])*q[:,3]; z=(hh[o]>0)&(np.abs(u)>1.1)&~gap[yy,xx]; hedge=np.zeros_like(road); hedge[yy[z],xx[z]]=1; m.L[hedge]=0
    m.L[road]=m.new('road')
    # houses: real rooms inside, every one with a front and a back door
    for i,(cx,cy,a,w,d) in enumerate(H):
        h=Map(w,d,1000+i); R=[]; opened=r.random()<.4 or w>30; h.L[:]=0
        if w>30: bands(h,(0,0,w,d),dict(cor=(1.1,1.8),band=(5,9.5),chunk=(6,14),cross=(1.1,1.5),pc=.6,absorb=.6,door=.4,stub=.3),lambda q:split(q,h.r.uniform(4,6),2.2,h.r,R,pin=.3,stop=.3),'in')
        else: split((0,0,w,d),r.uniform(4.6,6),2.2,h.r,R,pin=.3,stop=.3)
        for b in R: h.room(b,'in' if opened else 'shut',1)
        h.frame(1); h.connect(lambda p,q:.4,lambda p,q:.95)
        n=0
        for side in((0,1)*(6 if w>30 else 2)) if opened else (): # doors
            for t in range(30):
                x=h.r.randint(6,h.W-8)
                Y=slice(h.H-3,h.H) if side==0 else slice(0,3); k=h.L[h.H-4,x] if side==0 else h.L[3,x]; k2=h.L[h.H-4,x+3] if side==0 else h.L[3,x+3]
                if k and k==k2: h.L[Y,x:x+4]=k; break
        base=len(m.kind); m.kind+=['in' if opened else 'shut']*len(h.kind); m.box+=[None]*len(h.kind)
        ca,sa=math.cos(a),math.sin(a); x0,x1=int((cx-w)*PX),int((cx+w)*PX); y0,y1=int((cy-w)*PX),int((cy+w)*PX); x0,y0=max(0,x0),max(0,y0); x1,y1=min(m.W,x1),min(m.H,y1)
        yy,xx=np.mgrid[y0:y1,x0:x1]; dx,dy=(xx+.5)/PX-cx,(yy+.5)/PX-cy; u=((ca*dx+sa*dy+w/2)*PX).astype(int); v=((-sa*dx+ca*dy+d/2)*PX).astype(int)
        q=(ca*dx+sa*dy>-w/2)&(ca*dx+sa*dy<w/2)&(-sa*dx+ca*dy>-d/2)&(-sa*dx+ca*dy<d/2); z=np.where(q,h.L[np.clip(v,0,h.H-1),np.clip(u,0,h.W-1)],-1); t=m.L[y0:y1,x0:x1]; t[q]=np.where(z[q]>0,z[q]+base,0)
    m.houses=H; m.frame(4); relabel(m,.3); return m
if __name__=='__main__':
    n=sys.argv[1]; m=globals()[n](); K=sorted(set(m.kind)); code=np.array([K.index(k) for k in m.kind],np.uint8); a=np.where(m.L>0,code[m.L]+1,0).astype(np.uint8)
    b=a.copy()
    if n=='suburb': b[a==K.index('shut')+1]=0
    (b>0).astype(np.uint8).tofile(n+'.bin'); np.savez_compressed(n+'.npz',a=a,K=np.array(K),L=m.L,doors=m.doors,cols=np.array(m.cols or [(0,0,0)]),lines=np.array(m.lines or [(0,)*5]),houses=np.array(getattr(m,'houses',[(0,)*5]))); c={}
    for i in np.unique(m.L):
        if i: c[m.kind[i]]=c.get(m.kind[i],0)+1
    print(n,m.W,m.H,c, len(getattr(m,'houses',[])))
