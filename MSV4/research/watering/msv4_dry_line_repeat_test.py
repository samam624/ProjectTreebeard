"""Does one pot's reading mean the same weight in a later watering cycle? Offline, 2026-12-23. Alocasia and Begonia weighings.

    python MSV4/research/watering/msv4_dry_line_repeat_test.py

Part 1: weight predicted for a cycle left out of the fit. Part 2: the reading at one cycle's last weighing, and the weight at
which another cycle first reaches it (None: that cycle never got that dry, or never read it). Fits use temperature-corrected ln R."""
import sys,math; sys.path.insert(0, str(__import__('pathlib').Path(__file__).resolve().parents[1] / 'common'))
import msv4_slope_rule as n, msv4_watering_model as wm
from msv4_slow_phase_test import hour_of
from statistics import median
import numpy as np
for name,s,air,a,b in (('Alocasia',10,15.20,'2026-10-06T00:00-07:00','2026-11-20T11:00-08:00'),('Begonia',11,15.13,'2026-10-26T00:00-07:00','2026-11-20T11:00-08:00')):
    rows=[r for r in wm.cloud_hour_rows(s) if hour_of(a)<=r['hour']<hour_of(b)]
    m=wm.run(wm._hours_from_rows(rows,air)); H=m['hours']; t0=H[0]['t']
    y=n.water_left_hourly(m)['y']; W,wat=wm.pot_truth(s)
    lc=[math.log(h['cs']) if h.get('cs') and h['cs']>0 else None for h in H]; lr=[math.log(h['rsoil'])+.033*(h['tip']-20) if h.get('rsoil') and h.get('tip') is not None else None for h in H]
    P=[]
    for w in W:
        i=int((w['time']-t0).total_seconds()//3600); k=sum(w['time']>x for x in wat)
        prev=max([x for x in wat if x<=w['time']],default=None)
        if prev and (w['time']-prev).total_seconds()<12*3600: continue   # still draining
        if any(0<=(x-w['time']).total_seconds()<3600*0 for x in wat): continue
        lo,hi=max(0,i-5),min(len(H),i)      # the 6 h before the weighing, never past a watering
        g=lambda v:[v[j] for j in range(lo,hi) if v[j] is not None]
        if len(g(y))>=3 and k>0: P.append((k,w['grams'],median(g(y)),median(g(lc)),median(g(lr))))
    ks=sorted({p[0] for p in P}); G=np.array([p[1] for p in P]); K=np.array([p[0] for p in P]); span=G.max()-G.min()
    print(f'\n{name}: {len(P)} weighings, {len(ks)} cycles, weight range {span:.0f} g')
    for lab,c in (('ln R/C',2),('ln C',3),('ln R',4)):
        X=np.array([p[c] for p in P]); err=[]; out=[]
        for k in ks:
            tr=K!=k; te=~tr
            if te.sum()<2: continue
            f=np.polyfit(X[tr],G[tr],2 if tr.sum()>8 else 1); e=np.polyval(f,np.clip(X[te],X[tr].min(),X[tr].max()))-G[te]; err+=list(e); out.append((k,round(float(np.mean(e))),round(float(np.sqrt(np.mean(e**2))))))
        err=np.array(err); print(f'  {lab:7s} predict a cycle never seen: rms {np.sqrt(np.mean(err**2)):.0f} g = {100*np.sqrt(np.mean(err**2))/span:.0f} % of range; per cycle (bias, rms) {out}')
    print('  at each watering (last weighing before it):')
    for k in ks:
        q=[p for p in P if p[0]==k]; q=q[-1]; print(f'    cycle {k}: {q[1]:.0f} g  lnR/C {q[2]:.2f}  C {math.exp(q[3]):.2f} pF  R {math.exp(q[4])/1000:.1f} k')
    # stored number too, and a direct test: the reading at one cycle's last weighing, where does it fall in the others?
    st=[h.get('y') for h in H]
    def fall(v,k,level,down):   # weight (interpolated) when cycle k first reaches the level
        idx=[int((x-t0).total_seconds()//3600) for x in wat]+[len(H)]
        a0,b0=idx[k-1]+12,idx[k]
        for j in range(a0,b0):
            q=[v[z] for z in range(max(a0,j-5),j+1) if v[z] is not None]
            if len(q)>=3 and ((median(q)>=level) if down else (median(q)<=level)):
                T=H[j]['t']; w=[z for z in W if (z['time']-t0).total_seconds()/3600>a0-12 and (z['time']-t0).total_seconds()/3600<=b0+1]
                xs=[(z['time']-T).total_seconds()/3600 for z in w]; gs=[z['grams'] for z in w]
                return None if not xs or min(xs)>0 or max(xs)<0 else float(np.interp(0,xs,gs)),(j-idx[k-1])/24
        return None
    print('  dry line learned from one cycle, weight and day when another cycle reaches it:')
    for lab,v,down in (('lnR/C',y,True),('ln C',lc,False),('stored number',st,False)):
        for k in ks:
            q=[p for p in P if p[0]==k][-1]; i=int(([w for w in W if w['grams']==q[1]][-1]['time']-t0).total_seconds()//3600)
            z=[v[j] for j in range(i-5,i) if v[j] is not None]
            if len(z)<3: continue
            print(f'    {lab:13s} from cycle {k} ({q[1]:.0f} g):',{o:tuple(round(x,1) if x else None for x in r) if (r:=fall(v,o,median(z),down)) else None for o in ks if o!=k})
