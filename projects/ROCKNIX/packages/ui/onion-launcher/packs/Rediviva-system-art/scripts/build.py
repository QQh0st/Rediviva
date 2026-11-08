"""Rediviva artwork build: green-key extraction, palette snap, downsample.
Sheets in sheets/, outputs in out/. Deterministic; rerun to regenerate."""
import numpy as np, os, json
from PIL import Image, ImageDraw
C=np.array([43,42,40.]);O=np.array([232,160,204.]);K=np.array([216,188,126.]);I=np.array([244,235,221.])
PAL=np.array([C,O,K,I])
# sheet, layout ('q'=2x2 quadrants, 'r'=row), names in reading order (None = skip)
MAP=[('s01','q',['gba','gbc','gg','lynx']),('s02','q',['nds','ngp',None,None]),('s03','q',[None,None,'vb',None]),
('s04','q',['fc','fds','sfc','satella']),('s05a','r',['md','32X']),('s06','r',['segacd','ms']),('s07','r',['ws','megaduck']),
('s08','r',['supervision','poke']),('s09','r',['gw','segasgone']),('s10','r',['vdp',None]),('s11','r',['neogeo','neocd']),
('s12','r',['pce','sgfx']),('s13','r',[None,'ps']),('s14','r',['atari','5200']),('s15','r',['7800','col']),('s16','r',['itv','ody']),
('s17','r',['fairchild','vectrex']),('s18','r',['amiga','atarist']),('s19','r',['c64',None]),('s20','r',['cpc','msx']),
('s21','r',['zxs','dos']),('s22','r',['scummvm','arcade']),('s23','r',[None,'cps2','cps3']),('s24','r',['cps1','sgb']),
('s25','r',['sufami','pcecd']),('s26','r',['pico','tic','ports'])]
HOME=('s27','r',['recent','favorite','setting'])
def key(path):
    s=np.asarray(Image.open(path).convert('RGB')).astype(float)
    G=np.median(np.concatenate([s[:8].reshape(-1,3),s[-8:].reshape(-1,3)]),0)
    gn=s[...,1]-np.maximum(s[...,0],s[...,2]); gref=G[1]-max(G[0],G[2])
    a=np.clip(1-(gn-12)/(gref*0.7-12),0,1)
    F=np.clip((s-(1-a[...,None])*G)/np.maximum(a,1e-3)[...,None],0,255)
    return F,a
def snap(F):
    d=((F[...,None,:]-PAL)**2).sum(-1);ix=d.argmin(-1)
    pink=(F[...,2]>F[...,1]+10)&(F[...,0]>F[...,1]+30);ix=np.where(pink,1,ix)  # saturated pinks -> orchid, never champagne
    return PAL[ix],ix
def runs(mask1d,gap=25):
    idx=np.where(mask1d)[0];
    if len(idx)==0:return []
    out=[[idx[0],idx[0]]]
    for i in idx[1:]:
        if i-out[-1][1]>gap: out.append([i,i])
        else: out[-1][1]=i
    return [r for r in out if r[1]-r[0]>40]
def objects(F,a,layout,n):
    H,W=a.shape;m=a>0.5;res=[]
    regs=[(0,H//2,0,W//2),(0,H//2,W//2,W),(H//2,H,0,W//2),(H//2,H,W//2,W)] if layout=='q' else [(0,H,0,W)]
    for y0,y1,x0,x1 in regs:
        sub=m[y0:y1,x0:x1];cr=runs(sub.any(0))
        if layout=='r' and len(cr)<n:
            col=sub.sum(0);w=sub.shape[1];c=int(w*0.3)+int(np.argmin(col[int(w*0.3):int(w*0.7)]))
            cr=[[cr[0][0],c-1],[c+1,cr[-1][1]]]
        if layout=='q':cr=[[min(r[0] for r in cr),max(r[1] for r in cr)]]
        for c0,c1 in cr:
            rr=runs(sub[:,c0:c1+1].any(1),gap=60);r0,r1=rr[0][0],rr[-1][1]
            cc=np.where(sub[r0:r1+1,c0:c1+1].any(0))[0];c0,c1=c0+cc[0],c0+cc[-1]
            res.append((y0+r0,y0+r1+1,x0+c0,x0+c1+1))
    assert len(res)==n,(len(res),n)
    return res
def rgba(F,a):return np.dstack([F,a*255]).clip(0,255).astype(np.uint8)
def fit(img,w,h,pad):
    arr=np.asarray(img).astype(float);arr[...,:3]*=arr[...,3:]/255
    s=min((w-2*pad)/img.width,(h-2*pad)/img.height)
    r=np.asarray(Image.fromarray(arr.astype(np.uint8),'RGBA').resize((max(1,round(img.width*s)),max(1,round(img.height*s))),Image.LANCZOS)).astype(float)
    A=r[...,3:];r[...,:3]=np.where(A>0,r[...,:3]*255/np.maximum(A,1),0)
    g=(r[...,1]>r[...,0]+20)&(r[...,1]>r[...,2]+20)&(r[...,3]>0)  # resample fringe: snap to palette
    if g.any(): r[...,:3][g]=snap(r[...,:3][g])[0]
    r=Image.fromarray(np.clip(r,0,255).astype(np.uint8),'RGBA')
    c=Image.new('RGBA',(w,h),(0,0,0,0));c.paste(r,((w-r.width)//2,(h-r.height)//2));return c
# manual logo/text cleanups (fractions of object bbox): name -> list of (x0,y0,x1,y1,color)
CLEAN={'atari':[(0.62,0.80,0.80,0.95,K)],'ody':[(0.10,0.02,0.35,0.16,I),(0.62,0.20,0.85,0.32,C)]}
os.makedirs('out/large',exist_ok=True);os.makedirs('out/systems',exist_ok=True);os.makedirs('out/home',exist_ok=True)
log={}
for sh,lay,names in MAP:
    F,a=key(f'sheets/{sh}.jpg');boxes=objects(F,a,lay,len(names))
    for nm,(y0,y1,x0,x1) in zip(names,boxes):
        if nm is None:continue
        f,al=F[y0:y1,x0:x1].copy(),a[y0:y1,x0:x1].copy()
        rr=runs((al>0.5).any(0),gap=8)
        if len(rr)>1:  # drop stray slivers of a neighbouring object
            big=max(rr,key=lambda r:r[1]-r[0]);keep=np.zeros(al.shape[1],bool);keep[big[0]:big[1]+1]=True;al=al*keep[None]
        f,_=snap(f)
        if nm=='vectrex':
            ys,xs=np.where(al>0.5);lx=np.percentile(xs,2);al[:, :int(lx)]=0  # stray fragment of neighbouring cable
        for fx0,fy0,fx1,fy1,col in CLEAN.get(nm,[]):
            h,w=al.shape;f[int(fy0*h):int(fy1*h),int(fx0*w):int(fx1*w)]=col
        big=Image.fromarray(rgba(f,al),'RGBA');big.save(f'out/large/{nm}.png')
        fit(big,120,130,4).save(f'out/systems/{nm}.png');log[nm]={'sheet':sh,'bbox':[int(x0),int(y0),int(x1),int(y1)]}
# ---- home icons
TW,TH,TILE=156,278,164
def tile():
    c=Image.new('RGBA',(TW,TH),(0,0,0,0));d=ImageDraw.Draw(c);k=14
    d.polygon([(k,0),(TW-1,0),(TW-1,TILE-1-k),(TW-1-k,TILE-1),(0,TILE-1),(0,k)],fill=tuple(O.astype(int))+(255,));return c
def states(F,al,force_dark=None,force_light=None):
    lum=F.mean(-1);t=np.clip((lum-C.mean())/(K.mean()-C.mean()),0,1)
    tn=t.copy();ts=t.copy()
    if force_light is not None: tn=np.where(force_light,1.0,tn)
    if force_dark is not None: ts=np.where(force_dark,0.0,ts)
    def mk(tt,dark,light,ad,alt):
        A1=al*(1-tt)*ad;A2=al*tt*alt;A=A1+A2
        col=(A1[...,None]*dark+A2[...,None]*light)/np.maximum(A,1e-3)[...,None]
        return Image.fromarray(np.dstack([col,A*255]).clip(0,255).astype(np.uint8),'RGBA')
    return mk(tn,C,K,0,1),mk(ts,C,O,1,0)
def save_home(nm,n,s):
    cn=Image.new('RGBA',(TW,TH),(0,0,0,0));cn.alpha_composite(fit(n,TW,TILE,26));cn.save(f'out/home/ic-{nm}-n.png')
    cs=tile();cs.alpha_composite(fit(s,TW,TILE,26));cs.save(f'out/home/ic-{nm}-f.png')
# games from approved prototype sheet (right half), knob forced solid in selected
F,a=key('sheets/s00_proto_games.jpg');H,W=a.shape;F,a=F[:,W//2+20:],a[:,W//2+20:]
m=a>0.5;ys=np.where(m.any(1))[0];xs=np.where(m.any(0))[0];F,a=F[ys[0]:ys[-1]+1,xs[0]:xs[-1]+1],a[ys[0]:ys[-1]+1,xs[0]:xs[-1]+1]
# ball = top rows until the silhouette narrows to the stick
wid=(a>0.5).sum(1);top=np.argmax(wid>0);bb=top+np.argmax(wid[top:]>0)
peak=top+np.argmax(wid[top:top+len(wid)//3]);neck=peak+np.argmin(wid[peak:peak+len(wid)//4])
fd=np.zeros_like(a,bool);fd[:neck]=True
n,s=states(F,a,force_dark=fd);save_home('game',n,s);n.save('out/large/home-game-n.png');s.save('out/large/home-game-f.png')
F,a=key(f'sheets/{HOME[0]}.jpg');boxes=objects(F,a,'r',3)
for nm,(y0,y1,x0,x1) in zip(HOME[2],boxes):
    f,al=F[y0:y1,x0:x1],a[y0:y1,x0:x1];fl=None
    if nm=='recent':  # clock hands are charcoal on empty face: make them champagne in normal state
        h,w=al.shape;yy,xx=np.mgrid[:h,:w];r=np.hypot(yy-h/2,xx-w/2);fl=r<0.30*min(h,w)
    n,s=states(f,al,force_light=fl);save_home(nm.replace('favorite','favorite').replace('setting','setting'),n,s)
    n.save(f'out/large/home-{nm}-n.png');s.save(f'out/large/home-{nm}-f.png')
json.dump(log,open('out/extract_log.json','w'),indent=1)
print(len(os.listdir('out/systems')),'systems',sorted(os.listdir('out/home')))
