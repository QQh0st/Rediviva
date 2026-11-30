import numpy as np,os,json
from PIL import Image
rep={}
for d,sz in [('out/systems',(120,130)),('out/home',(156,278))]:
    for n in sorted(os.listdir(d)):
        im=Image.open(f'{d}/{n}');A=np.asarray(im.convert('RGBA')).astype(int)
        a=A[...,3];vis=a>0
        green=((A[...,1]>A[...,0]+20)&(A[...,1]>A[...,2]+20)&vis).sum()
        bb=Image.fromarray(a.astype(np.uint8)).getbbox()
        rep[n]=dict(size=im.size,mode=im.mode,ok_size=im.size==sz,transparent_px=int((a==0).sum()),partial_px=int(((a>0)&(a<255)).sum()),
          greenish_px=int(green),bbox=bb,touches_edge=bool(bb and (bb[0]==0 or bb[1]==0 or bb[2]==im.size[0] or bb[3]==im.size[1])))
bad={k:v for k,v in rep.items() if not v['ok_size'] or v['greenish_px']>0 or v['mode']!='RGBA' or (v['touches_edge'] and not k.endswith('-f.png'))}
json.dump(rep,open('out/validation.json','w'),indent=1);print(len(rep),'files; flagged:',bad)
