# Background, rounded corners and labels for the stills. usage: stills_finish.py RAWDIR OUTDIR NAMES [QUALITY]
import sys, os, json, numpy as np
from PIL import Image, ImageDraw, ImageFont
from loop_encode import background
SS=2; F=lambda n,s: ImageFont.truetype(f'C:/Windows/Fonts/{n}.ttf',int(s*SS))
UNDER=dict(states=['s0:Bare board','s1:Assembled','s2:Into its case','s3:Sealed, panel out'],generations=['msv1:MSV1','msv2:MSV2','msv3:MSV3','msv4:MSV4'])
LAYERS=[('kick','Kickstand',1),('shell','Rear shell',-1),('ctrl','ESP32-S3 controller',1),('lcd','Touch display',-1),('cover','Front cover',-1)]
def finish(raw,out,nm,q):
    i=Image.open(f'{raw}/{nm}.png').convert('RGBA'); W,H=i.size; k=W/1660; x=np.asarray(i).astype(np.float32); al=x[...,3:]/255
    o=Image.fromarray(np.clip(x[...,:3]*al+background(W,H)*(1-al)+.5,0,255).astype(np.uint8)).convert('RGBA')
    A=json.load(open(f'{raw}/{nm}.json')); P={a:(p[0]*W,(1-p[1])*H) for a,p in A.items()}; ov=Image.new('RGBA',(W*SS,H*SS)); d=ImageDraw.Draw(ov); f=F('seguisb',30*k); ink=(240,245,243,255); dim=(190,204,201,230)
    for s in UNDER.get(nm,[]):
        a,tx=s.split(':'); d.text((P[a][0]*SS,P[a][1]*SS),tx,font=f,fill=ink,anchor='mm')
    if nm=='depth':
        for n,cm in enumerate((7,5,3)):
            (x0,y0),(x1,y1)=P[f'a{n}'],P[f'b{n}']; d.line([x0*SS,y0*SS,x0*SS,y1*SS],fill=ink,width=int(3*SS*k))
            for y in(y0,y1): d.line([(x0-11*k)*SS,y*SS,(x0+11*k)*SS,y*SS],fill=ink,width=int(3*SS*k))
            d.text(((x0+24*k)*SS,(y0+y1)/2*SS),f'{cm} cm',font=F('seguisb',34*k),fill=ink,anchor='lm',stroke_width=int(3*SS*k),stroke_fill=(20,14,10,190))
    if nm=='receiver':
        for a,tx,s in LAYERS:
            px,py=P[a]; y=py+s*46*k; d.line([px*SS,(py+s*10*k)*SS,px*SS,(y-s*4*k)*SS],fill=dim,width=int(2*SS*k)); d.text((px*SS,(y+s*18*k)*SS),tx,font=F('seguisb',26*k),fill=ink,anchor='mm')
    o.alpha_composite(ov.resize((W,H),Image.LANCZOS)); m=Image.new('L',(W*4,H*4),0); ImageDraw.Draw(m).rounded_rectangle((0,0,W*4-1,H*4-1),int(29*k)*4,fill=255); o.putalpha(m.resize((W,H),Image.LANCZOS))
    fp=f'{out}/{nm}.webp'; o.save(fp,quality=q,method=6,alpha_quality=100); print(fp,os.path.getsize(fp)//1024,'KB')
if __name__=='__main__':
    os.makedirs(sys.argv[2],exist_ok=True)
    for n in sys.argv[3].split(','): finish(sys.argv[1],sys.argv[2],n,int(sys.argv[4]) if len(sys.argv)>4 else 95)
