# Background + encode for the seamless loop. usage: loop_encode.py FRAMEDIR OUT.webp|OUT.mp4|OUTDIR [FPS] [FIRST] [QUALITY]
# FRAMEDIR holds the transparent frames from film_scene.py with LOOP set. FIRST = frame shown first
# (the loop has no real start, so it opens on the exploded view for viewers that do not animate).
import sys, os, glob, subprocess, numpy as np
from concurrent.futures import ProcessPoolExecutor
from PIL import Image, ImageDraw
def background(W,H):
    y,x=np.mgrid[0:H,0:W].astype(np.float32); r=np.sqrt(((x-W*.52)/(W*.62))**2+((y-H*.45)/(H*.85))**2); k=np.clip(1-r,0,1)**1.4
    c0,c1=np.array([15,20,21],np.float32),np.array([88,103,103],np.float32)
    return c0+(c1-c0)*k[...,None]+np.random.default_rng(1).uniform(-.5,.5,(H,W,1)).astype(np.float32)   # fixed noise: hides banding, never moves
BG=None
def one(a):
    global BG
    src,dst,rounded=a; i=Image.open(src).convert('RGBA'); W,H=i.size
    if BG is None: BG=background(W,H)
    x=np.asarray(i).astype(np.float32); al=x[...,3:]/255
    o=Image.fromarray(np.clip(x[...,:3]*al+BG*(1-al)+.5,0,255).astype(np.uint8))
    if rounded: m=Image.new('L',(W*4,H*4),0); ImageDraw.Draw(m).rounded_rectangle((0,0,W*4-1,H*4-1),22*4,fill=255); o.putalpha(m.resize((W,H),Image.LANCZOS))
    o.save(dst,compress_level=1)
if __name__=='__main__':
    D,out=sys.argv[1],sys.argv[2]; fps=float(sys.argv[3]) if len(sys.argv)>3 else 30; first=int(sys.argv[4]) if len(sys.argv)>4 else 150; q=int(sys.argv[5]) if len(sys.argv)>5 else 82
    fs=sorted(glob.glob(os.path.join(D,'[0-9]*.png'))); fs=fs[first:]+fs[:first]; webp=out.endswith('.webp')
    C=os.path.join(D,'webp' if webp else 'flat'); os.makedirs(C,exist_ok=True); jobs=[(f,os.path.join(C,f'{k:04d}.png'),webp) for k,f in enumerate(fs)]
    with ProcessPoolExecutor(8) as ex: list(ex.map(one,jobs,chunksize=8))
    if webp:
        im=[Image.open(j[1]) for j in jobs]; im[0].save(out,save_all=True,append_images=im[1:],duration=round(1000/fps),loop=0,quality=q,alpha_quality=100,method=4,kmin=0,kmax=1)   # kmax=1: every frame whole, otherwise errors build up and clear in a visible jump
    else: subprocess.run(['ffmpeg','-v','error','-y','-framerate',str(fps),'-i',os.path.join(C,'%04d.png'),'-c:v','libx264','-crf','17','-preset','slow','-pix_fmt','yuv420p','-movflags','+faststart',out],check=True)
    print(len(fs),'frames',os.path.getsize(out),'bytes')
