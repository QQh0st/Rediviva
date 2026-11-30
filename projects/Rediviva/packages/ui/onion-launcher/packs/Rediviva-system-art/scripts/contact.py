from PIL import Image,ImageDraw,ImageFont;import os
fp='/usr/share/fonts/truetype/sand-box/google/Roboto/Roboto-VariableFont_wdth,wght.ttf';f=ImageFont.truetype(fp,13);fb=ImageFont.truetype(fp,18)
CH=(43,42,40);OR=(232,160,204);IV=(244,235,221);KG=(216,188,126)
names=sorted(os.listdir('out/systems'),key=str.lower)
os.makedirs('out/contact',exist_ok=True)
per=24;cols=6
for p in range(0,len(names),per):
    chunk=names[p:p+per];rows=(len(chunk)+cols-1)//cols
    W=cols*140+20;H=50+rows*160
    im=Image.new('RGBA',(W,H),CH+(255,));d=ImageDraw.Draw(im)
    d.text((10,12),f'PROTOTYPE contact sheet {p//per+1}: actual size 120x130 on charcoal',font=fb,fill=IV)
    for i,n in enumerate(chunk):
        x=10+(i%cols)*140;y=45+(i//cols)*160
        im.alpha_composite(Image.open('out/systems/'+n),(x+10,y))
        d.text((x+10,y+134),n,font=f,fill=KG)
    im.convert('RGB').save(f'out/contact/contact_{p//per+1}_charcoal.png')
# orchid check page all small (overview)
cols=11;rows=(len(names)+cols-1)//cols
im=Image.new('RGBA',(cols*124+8,rows*134+40),OR+(255,));d=ImageDraw.Draw(im)
d.text((8,10),'Overview on orchid (contrast check), actual size',font=fb,fill=CH)
for i,n in enumerate(names):im.alpha_composite(Image.open('out/systems/'+n),(4+(i%cols)*124,36+(i//cols)*134))
im.convert('RGB').save('out/contact/overview_orchid.png')
# home
hs=['game','recent','favorite','setting']
im=Image.new('RGBA',(4*170+20,2*290+40),CH+(255,));d=ImageDraw.Draw(im)
d.text((10,10),'Home icons PROTOTYPE, 156x278 canvases: top normal (-n), bottom selected (-f)',font=fb,fill=IV)
for i,h in enumerate(hs):
    for j,s in enumerate('nf'):
        im.alpha_composite(Image.open(f'out/home/ic-{h}-{s}.png'),(10+i*170,40+j*290))
    d.text((10+i*170,40+170),f'ic-{h}-n / -f',font=f,fill=KG)
im.convert('RGB').save('out/contact/home_icons.png')
print(len(names))
