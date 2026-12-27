# Extra inputs for stills.py: board artwork for MSV1-MSV3 and the receiver, and the receiver's case and boards.
# Run prepare.py first. usage: FILM_WORK=<same folder> python prepare_stills.py     (under a minute)
import json, shutil, zipfile, numpy as np
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path
from PIL import Image, ImageChops
import prepare as P
REPO=P.HW.parents[1]; DC=REPO/'DisplayCenter/hardware/Treebeard_ESP32_DisplayCenter'
STD={(k,s):f'{k}_{s}.gbr' for k in('Copper_Signal','Legend','Soldermask') for s in('Top','Bot')}
OLD={('Copper_Signal','Top'):'.GTL',('Copper_Signal','Bot'):'.GBL',('Legend','Top'):'.GTO',('Legend','Bot'):'.GBO',('Soldermask','Top'):'.GTS',('Soldermask','Bot'):'.GBS'}
# name: zip, file prefix, layer suffixes, drill suffixes, window in mm (board outline + 1), pixels per mm
B=dict(msv1=('MSV1/hardware/MSV1_fabrication_2026-05-01.zip','Moisture Sensor PCB',OLD,['.TXT','-RectHoles.TXT'],(-1,49.26,-23.86,140.7),40),
       msv2=('MSV2/hardware/MSV2_Probe_PCB_fabrication_2026-06-19.zip','MSV2_Probe_PCB',{k:'_'+v for k,v in STD.items()},['.TXT'],(-1,35,-32,166),40),
       msv3=('MSV3/hardware/MSV3_Probe_PCB/MSV3_Probe_PCB_fabrication_2026-08-10.zip','MSV3_Probe_PCB',{k:'_'+v for k,v in STD.items()},['-RoundHoles.TXT','-SlotHoles.TXT'],(-5,23,-16.5,147),40),
       ctrl=('DisplayCenter/hardware/Treebeard_ESP32_DisplayCenter/pcb/DisplayCenter_controller_fabrication_2026-07-14.zip','MSV2_ESP32_DisplayCenter',{k:'_'+v for k,v in STD.items()},['-RoundHoles.TXT','-SlotHoles.TXT'],(-1,52,-1,71),50))
def ras(a): P.raster(a[0],Path(a[1]),a[2],a[3],a[4])
def mp(a): P.maps(a[0],a[1]+'_',a[1]+'_{}_{}',a[1]+'_drill',(.170,.192,.208))   # copper under the mask drawn a little lighter, so the comb electrodes show
if __name__=='__main__':
    jobs=[]
    for n,(z,pre,lay,dr,win,ppm) in B.items():
        d=P.GERB/n; d.mkdir(parents=True,exist_ok=True)
        with zipfile.ZipFile(REPO/z) as f:
            for i in f.namelist():
                b=i.rsplit('/',1)[-1]
                if b.startswith(pre): (d/b).write_bytes(f.read(i))
        jobs+=[(pre+v,str(d/(pre+v)),f'{n}_{k}_{s}',win,ppm) for (k,s),v in lay.items()]+[(pre+v,str(d/(pre+v)),f'{n}_drill{q}',win,ppm) for q,v in enumerate(dr)]
    with ProcessPoolExecutor(8) as ex:
        st=[ex.submit(P.step,a) for a in((DC/'V2/output/MSV3_display_enclosure_deployed.step','dccase'),(DC/'V2/MSV3_desktop_display.step','dcboards'))]
        list(ex.map(ras,jobs))
        for n,v in B.items():
            i=Image.open(P.MAPS/f'{n}_drill0.png')
            for q in range(1,len(v[3])): i=ImageChops.lighter(i,Image.open(P.MAPS/f'{n}_drill{q}.png'))
            i.save(P.MAPS/f'{n}_drill.png')
        list(ex.map(mp,[(s,n) for n in B for s in('Top','Bot')])); [s.result() for s in st]
    shutil.copy(REPO/'DisplayCenter/docs/DISPLAY_CARDS_SIX_PLANTS_2026-12-24.png',P.MAPS/'screen.png'); print('ready')
