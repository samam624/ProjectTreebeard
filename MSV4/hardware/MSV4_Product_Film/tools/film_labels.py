# 2D pass: background, tracked callouts, titles. usage: film_labels.py FRAMEDIR OUTDIR FPS [frames,comma] [--clean]
# --clean leaves out the text and the film grain (grain makes GIFs much larger)
import sys, os, json, glob, numpy as np
from concurrent.futures import ProcessPoolExecutor
from PIL import Image, ImageDraw, ImageFont
W,H=1080,1350; SS=2
f=lambda n,s: ImageFont.truetype(f'C:/Windows/Fonts/{n}.ttf',int(s*SS))
def ss(t,a,b):
    x=min(1,max(0,(t-a)/(b-a))); return x*x*x*(x*(6*x-15)+10)
def background():
    y,x=np.mgrid[0:H,0:W].astype(np.float32); r=np.sqrt(((x-W*.52)/(W*.78))**2+((y-H*.42)/(H*.66))**2); k=np.clip(1-r,0,1)**1.5
    c0,c1=np.array([15,20,21],np.float32),np.array([88,103,103],np.float32); return c0+(c1-c0)*k[...,None]
# key: (anchor, text x, text y of the heading, heading, sub, side of text the leader meets, in, out)
L=[('base',56,150,'Printed PETG case','sealed with epoxy','b',5.55,8.95),('module',392,72,'nRF52840','Bluetooth LE radio','b',5.70,8.90),
   ('panelb',800,566,'2 V solar panel','on a tilting arm','t',5.85,9.25),('cellsb',566,690,'Two 60 mAh cells','LiPo, in parallel','t',6.00,8.85),
   ('lockin',56,690,'Lock-in front end','eight frequencies,\n250 kHz to 2.67 MHz','r',6.15,8.75),('elec',566,872,'Sensing electrodes','measure soil impedance','l',6.30,9.0),
   ('ntc',566,1040,'Temperature sensor','at the tip, in the soil','l',6.45,9.0)]
def draw(im,t,A):
    ov=Image.new('RGBA',(W*SS,H*SS),(0,0,0,0)); d=ImageDraw.Draw(ov); hf,sf=f('seguisb',29),f('segoeui',23)
    A=dict(A);
    for key,x,y,hd,sb,side,t0,t1 in L:
        a=ss(t,t0,t0+.55)*(1-ss(t,t1-.4,t1));
        if a<=0: continue
        p=A[key]; px,py=p[0]*W,(1-p[1])*H; w=d.textlength(hd,font=hf)/SS; n=sb.count('\n')+1; hh=38+29*n
        e={'b':(x+min(w,60)/2 if key!='module' else min(max(px,x+8),x+w),y+hh+12),'t':(min(max(px,x+8),x+w),y-10),'l':(x-14,y+20),'r':(x+w+14,y+20)}[side]
        q=ss(t,t0,t0+.45); ex,ey=px+(e[0]-px)*q,py+(e[1]-py)*q; al=int(255*a)
        d.line([px*SS,py*SS,ex*SS,ey*SS],fill=(235,240,238,int(al*.75)),width=3)
        for r,c in((7,(235,240,238,int(al*.35))),(3.6,(255,255,255,al))): d.ellipse([(px-r)*SS,(py-r)*SS,(px+r)*SS,(py+r)*SS],fill=c)
        b=int(255*ss(t,t0+.2,t0+.6)*(1-ss(t,t1-.4,t1)))
        d.text((x*SS,y*SS),hd,font=hf,fill=(250,252,251,b)); d.multiline_text((x*SS,(y+38)*SS),sb,font=sf,fill=(182,196,194,b),spacing=5*SS)
    b=int(255*ss(t,.7,1.3)*(1-ss(t,2.9,3.4)))
    if b: d.multiline_text((744*SS,1140*SS),'Designed in Altium.\nAssembled by hand.',font=f('seguisb',32),fill=(250,252,251,b),spacing=8*SS)
    b,k=ss(t,11.35,12.0),ss(t,11.6,12.25); dy=(1-b)*14
    if b>0:
        d.text((56*SS,(812+dy)*SS),'MSV4',font=f('seguisb',116),fill=(250,252,251,int(255*b)))
        d.multiline_text((62*SS,(962+dy)*SS),'A solar-powered\nsoil-moisture probe',font=f('segoeui',42),fill=(214,224,222,int(255*k)),spacing=8*SS)
        d.text((62*SS,(1094+dy)*SS),'Project Treebeard',font=f('segoeui',27),fill=(160,176,173,int(255*k)))
    im.alpha_composite(ov.resize((W,H),Image.LANCZOS)); return im
BG=None
def one(a):
    global BG
    src,dst,fr,fps,A,clean=a
    if BG is None: BG=background()
    i=Image.open(src).convert('RGBA');
    if i.size!=(W,H): i=i.resize((W,H),Image.LANCZOS)
    x=np.asarray(i).astype(np.float32); al=x[...,3:]/255; g=np.random.default_rng(fr).uniform(-.5,.5,(H,W,1)).astype(np.float32)*(not clean)
    o=Image.fromarray(np.clip(x[...,:3]*al+BG*(1-al)+g+.5,0,255).astype(np.uint8)).convert('RGBA')
    if not clean: o=draw(o,fr/fps,A)
    o.convert('RGB').save(dst,compress_level=1); return fr
if __name__=='__main__':
    D,O,fps=sys.argv[1],sys.argv[2],float(sys.argv[3]); os.makedirs(O,exist_ok=True); A={}
    for p in glob.glob(D+'/anch_*.json'): A.update(json.load(open(p)))
    sel=[int(v) for v in sys.argv[4].split(',')] if len(sys.argv)>4 and sys.argv[4][0]!='-' else sorted(int(k) for k in A)
    with ProcessPoolExecutor(8) as ex: n=len(list(ex.map(one,[(f'{D}/{k:04d}.png',f'{O}/{k:04d}.png',k,fps,A[str(k)],'--clean' in sys.argv) for k in sel],chunksize=4)))
    print('composited',n)
