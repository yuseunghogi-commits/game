import sys,numpy as np; from PIL import Image
W=(22,22,25)
C={'pipes':{'fold':'e0508a','tunnel':'9a8f7d','boiler':'c0713a','tank':'5f8a94','elec':'c9b04a','store':'8d7a55','brick':'9b5442'},
'hotel':{'fold':'7a5cff','hall':'a3322b','room':'c9b08a','bath':'8fb3ad','odd':'e0b84c','niche':'b39a78','ball':'b8863a','ball2':'b8863a','lounge':'9c6a3a','dining':'a8763c','staff':'7b7f86'},
'school':{'fold':'3f6fd0','hall':'cf5a44','class':'dcb58c','odd':'f0cf5e','store':'8a6a58','library':'8f6a3c','yard':'6f7f4a','niche':'b98f70','hall2':'a8623f','gym':'a8623f'},
'mall':{'niche':'8f9aa0','fold':'7a5cff','way':'cfc7b2','service':'6d6f72','shop':'8fa3a0','odd':'e0b84c','food':'c98a52','market':'7f9a74','cinema':'7a4f68','court':'6f8f62'},
'pools':{'niche':'a9c9b6','fold':'d2598a','water':'3f9a78','deep':'14503c','dry':'d9d6c4','dark':'35463f','odd':'e0b84c','ring':'9fd0b6'},
'court':{'niche':'a19d92','fold':'c0503a','hall':'b9b4a6','cell':'8d8a80','odd':'e0b84c','win':'d5cfae','court':'5f7340'},
'suburb':{'fold':'d2598a','yard':'47603f','road':'3a4046','in':'d8b36a','shut':'5a5751'}}
def rgb(n):
    z=np.load(n+'.npz'); K=list(z['K']); a=z['a']; pal=np.zeros((256,3),np.uint8); pal[0]=W
    for i,k in enumerate(K):
        if k: h=C[n][k]; pal[i+1]=[int(h[j:j+2],16) for j in(0,2,4)]
    if n=='suburb': pal[0]=(205,200,186)
    return Image.fromarray(pal[a])
if __name__=='__main__':
    ns='pipes hotel school mall pools court suburb'.split(); 
    for n in ns: rgb(n).save('p_'+n+'.png')
    for k,g in enumerate((['pipes','hotel'],['school','mall'],['pools','court'],['suburb'])):
        I=[Image.open(f'p_{n}.png') for n in g]; I=[i.resize((760,round(760*i.size[1]/i.size[0])),3) for i in I]; B=Image.new('RGB',(770*len(I),max(i.size[1] for i in I)))
        for j,i in enumerate(I): B.paste(i,(770*j,0))
        B.save(f'look{k}.png')
