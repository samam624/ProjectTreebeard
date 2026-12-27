# Prepare everything the film needs from the repo's own design files:
#   MSV4.step and the enclosure STEP -> coloured meshes; the ordered Gerbers -> board material maps.
# usage: FILM_WORK=<folder outside Git> python prepare.py     (about a minute)
import os, sys, io, re, zipfile, subprocess, numpy as np
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont, ImageFilter
Image.MAX_IMAGE_PIXELS=None
HERE=Path(__file__).resolve().parent; HW=HERE.parents[1]; WORK=Path(os.environ['FILM_WORK']).resolve(); MAPS=WORK/'maps'; GERB=WORK/'gerber'
X0,X1,Y0,Y1=-14.0,14.0,-1.0,146.0; PPM=80      # mm window shared by every layer, pixels per mm
LAYERS=[f'MSV4_{k}_{s}.gbr' for k in('Copper_Signal','Legend','Soldermask') for s in('Top','Bot')]+['MSV4.TXT']

def raster(name,src=None,out=None,win=(X0,X1,Y0,Y1),ppm=PPM):
    """One Gerber or drill layer -> white-on-black PNG."""
    X0,X1,Y0,Y1=win; PPM=ppm; src=src or GERB/name; out=out or name.rsplit('.',1)[0]
    from gerbonara import GerberFile, ExcellonFile
    from gerbonara.utils import MM
    import resvg_py
    g=(ExcellonFile if name.endswith('.TXT') else GerberFile).open(str(src)); w,h=round((X1-X0)*PPM),round((Y1-Y0)*PPM)
    svg=str(g.to_svg(force_bounds=((X0,Y0),(X1,Y1)),arg_unit=MM,svg_unit=MM,fg='white',bg='black'))
    svg=re.sub(r'(<svg[^>]*?) width="[^"]*" height="[^"]*"',lambda m:m.group(1)+f' width="{w}" height="{h}"',svg,count=1)
    Image.open(io.BytesIO(bytes(resvg_py.svg_to_bytes(svg_string=svg,width=w,height=h)))).convert('L').save(MAPS/(out+'.png'))

def maps(side,pre='',layer='MSV4_{}_{}',drill='MSV4',trace=(.105,.122,.135)):
    """Copper + mask + legend + drill -> colour, metal, roughness and height for one face."""
    N=lambda k:layer.format(k,side)
    L=lambda n,b=0:(np.asarray((lambda i:i.filter(ImageFilter.GaussianBlur(b)) if b else i)(Image.open(f'{MAPS}/{n}.png'))).astype(np.float32)/255)
    cu=L(N('Copper_Signal'),.6); op=L(N('Soldermask'),.6); lg=L(N('Legend'),.6); dr=L(drill,.6)
    rng=np.random.default_rng(1)
    def mix(a,b,m): return a*(1-m[...,None])+np.array(b,np.float32)*m[...,None]
    srgb=np.zeros(cu.shape+(3,),np.float32)+np.array([.070,.082,.090],np.float32)      # black mask over FR4
    srgb=mix(srgb,trace,cu)                                                   # slightly lighter over copper
    srgb=mix(srgb,[.36,.33,.22],op*(1-cu)); metal=op*cu
    srgb=mix(srgb,[.86,.85,.82],metal)
    lgm=lg*(1-op); srgb=mix(srgb,[.93,.93,.91],lgm); srgb=mix(srgb,[.02,.02,.02],dr); metal=metal*(1-dr)
    rough=.36*np.ones_like(cu); rough=rough*(1-lgm)+.62*lgm; rough=rough*(1-op*cu)+.27*op*cu; rough=rough*(1-dr)+.9*dr
    h=L(N('Copper_Signal'),2.2)*.62*(1-op)+op*cu*.45+lgm*.25; h=h*(1-dr)
    S=lambda a,n:Image.fromarray((np.clip(a,0,1)*255).astype(np.uint8)).save(f'{MAPS}/{pre}{side}_{n}.png')
    S(srgb,'col');S(metal,'metal');S(rough,'rough');S(h,'height')

def artwork():
    """Module shield, inductor and solar panel faces. The panel's cell pattern is illustrative."""
    F=lambda n,s:ImageFont.truetype('C:/Windows/Fonts/'+n,s)
    # E73 shield lid 11.3 x 13.4 mm at 90 px/mm; text runs along the long side as on the real part
    w,h=1017,1206; i=Image.new('RGB',(h,w),(150,146,138)); d=ImageDraw.Draw(i); c=(236,234,226)
    d.text((110,120),'E73-2G4M08S1C',font=F('segoeuib.ttf',92),fill=c); d.text((110,330),'EBYTE',font=F('segoeuib.ttf',130),fill=c)
    d.text((110,700),'Manufacturer: EBYTE',font=F('segoeui.ttf',74),fill=c)
    i.rotate(90,expand=True).save(MAPS/'shield.png')
    i=Image.new('RGB',(740,740),(226,226,222)); d=ImageDraw.Draw(i); d.text((370,250),'C',font=F('segoeui.ttf',250),fill=(35,35,38),anchor='mm'); d.text((370,500),'223V',font=F('segoeui.ttf',190),fill=(35,35,38),anchor='mm')
    i.rotate(180).save(MAPS/'ind.png')
    # 30 x 36 mm panel: 4 series cells with fine silver fingers (cell count and pattern are illustrative)
    P=60; W,H=30*P,36*P; col=Image.new('RGB',(W,H),(16,19,26)); m=Image.new('L',(W,H),0); d=ImageDraw.Draw(col); e=ImageDraw.Draw(m)
    mg=1.3*P; n=4; cw=(W-2*mg-(n-1)*.35*P)/n
    for k in range(n):
        x0=mg+k*(cw+.35*P); d.rectangle([x0,mg,x0+cw,H-mg],fill=(17,27,62)); y=mg+.6*P
        while y<H-mg-.3*P: d.rectangle([x0,y,x0+cw,y+3],fill=(92,104,140)); y+=1.25*P
        bx=x0+cw/2; d.rectangle([bx-.28*P,mg-.3*P,bx+.28*P,H-mg+.3*P],fill=(196,198,202)); e.rectangle([bx-.28*P,mg-.3*P,bx+.28*P,H-mg+.3*P],fill=230)
    col.save(MAPS/'panel_col.png'); m.save(MAPS/'panel_metal.png')

def step(a): subprocess.run([sys.executable,str(HERE/'step_to_mesh.py'),str(a[0]),str(WORK/'mesh'/a[1]),'0.01'],check=True,stdout=subprocess.DEVNULL)
if __name__=='__main__':
    for d in(MAPS,GERB,WORK/'mesh'): d.mkdir(parents=True,exist_ok=True)
    with zipfile.ZipFile(HW/'MSV4_Probe_PCB'/'MSV4_Probe_PCB_fabrication_2026-09-18.zip') as z:
        for n in LAYERS: (GERB/n).write_bytes(z.read('MSV4_Probe_PCB_fabrication/'+n))
    with ProcessPoolExecutor(8) as ex:
        j=[ex.submit(step,a) for a in((HW/'MSV4.step','pcb'),(HW/'MSV4_Probe_Enclosures/output/reference/MSV4_minimum_profile_arm_solar_enclosure_assembly.step','enc'))]
        list(ex.map(raster,LAYERS)); list(ex.map(maps,('Top','Bot'))); [k.result() for k in j]
    artwork(); print('ready:',WORK)
