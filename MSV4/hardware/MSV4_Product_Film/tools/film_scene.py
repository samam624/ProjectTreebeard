# MSV4 product film: builds the scene from STEP meshes + Gerber maps and renders frames with Cycles.
# usage: film_scene.py OUTDIR FRAMES(e.g. 0-60 or 5,90,200) SCALE% SAMPLES [--force] [--save]
# env: FILM_WORK = folder holding mesh/ and maps/ (see prepare.py); FPS = 30 or 60
#      LOOP = number of frames: renders the seamless README loop (see "loop" below) instead of the film
import bpy, bmesh, sys, os, json, math, time, numpy as np
from mathutils import Matrix, Vector
HERE=os.path.abspath(os.environ['FILM_WORK']); W=lambda *p: os.path.join(HERE,*p)
MAIN=__name__=='__main__'      # stills.py imports this file for its parts, materials and lights
out,frames,scale,samples=(os.path.abspath(sys.argv[1]),sys.argv[2],int(sys.argv[3]),int(sys.argv[4])) if MAIN else (HERE,'',100,128)
FPS=int(os.environ.get('FPS',30)); LOOP=int(os.environ.get('LOOP',0)); os.makedirs(out,exist_ok=True)
bpy.ops.wm.read_factory_settings(use_empty=True); sc=bpy.context.scene

# ---------- materials ----------
def mat(name,col,metal=0.,rough=.5,coat=0.,**kw):
    m=bpy.data.materials.new(name); m.use_nodes=True; b=m.node_tree.nodes['Principled BSDF']
    b.inputs['Base Color'].default_value=(*col,1); b.inputs['Metallic'].default_value=metal; b.inputs['Roughness'].default_value=rough
    b.inputs['Coat Weight'].default_value=coat
    for k,v in kw.items(): b.inputs[k.replace('_',' ')].default_value=v
    return m
def tex(m,path,sock,noncolor=True,uv='UVMap',bump=None):
    n=m.node_tree; b=n.nodes['Principled BSDF']; t=n.nodes.new('ShaderNodeTexImage'); t.image=bpy.data.images.load(path); t.extension='EXTEND'
    if noncolor: t.image.colorspace_settings.name='Non-Color'
    if bump:
        bn=n.nodes.new('ShaderNodeBump'); bn.inputs['Strength'].default_value=bump[0]; bn.inputs['Distance'].default_value=bump[1]
        n.links.new(t.outputs['Color'],bn.inputs['Height']); n.links.new(bn.outputs['Normal'],b.inputs['Normal'])
    else: n.links.new(t.outputs['Color'],b.inputs[sock])
def pcbmat(side,pre=''):
    side=pre+side; m=mat('pcb'+side,(0,0,0),coat=.25); m.node_tree.nodes['Principled BSDF'].inputs['Coat Roughness'].default_value=.22
    tex(m,W('maps',side+'_col.png'),'Base Color',False); tex(m,W('maps',side+'_metal.png'),'Metallic'); tex(m,W('maps',side+'_rough.png'),'Roughness'); tex(m,W('maps',side+'_height.png'),None,bump=(.8,.009)); return m
def printed(name,axis,col=(.092,.094,.097)):
    # 0.2 mm layer lines along the print direction plus fine speckle
    m=mat(name,col,rough=.52); n=m.node_tree; b=n.nodes['Principled BSDF']; tc=n.nodes.new('ShaderNodeTexCoord'); sx=n.nodes.new('ShaderNodeSeparateXYZ'); n.links.new(tc.outputs['Object'],sx.inputs[0])
    mu=n.nodes.new('ShaderNodeMath'); mu.operation='MULTIPLY'; mu.inputs[1].default_value=2*math.pi/.2; n.links.new(sx.outputs[axis],mu.inputs[0])
    si=n.nodes.new('ShaderNodeMath'); si.operation='SINE'; n.links.new(mu.outputs[0],si.inputs[0])
    nz=n.nodes.new('ShaderNodeTexNoise'); nz.inputs['Scale'].default_value=5.5; nz.inputs['Detail'].default_value=3; n.links.new(tc.outputs['Object'],nz.inputs['Vector'])
    ma=n.nodes.new('ShaderNodeMath'); ma.operation='MULTIPLY_ADD'; ma.inputs[1].default_value=.32; n.links.new(si.outputs[0],ma.inputs[0]); n.links.new(nz.outputs[0],ma.inputs[2])
    bn=n.nodes.new('ShaderNodeBump'); bn.inputs['Strength'].default_value=.32; bn.inputs['Distance'].default_value=.006; n.links.new(ma.outputs[0],bn.inputs['Height']); n.links.new(bn.outputs[0],b.inputs['Normal'])
    return m
M=dict(top=pcbmat('Top'),bot=pcbmat('Bot'),edge=mat('fr4',(.42,.37,.24),rough=.6),
 gold=mat('gold',(.83,.60,.30),1,.3),tin=mat('tin',(.80,.80,.79),1,.28),shield=mat('shield',(.66,.65,.63),1,.33),
 green=mat('green',(.012,.13,.045),rough=.35,coat=.3),ic=mat('ic',(.016,.016,.018),rough=.5),mark=mat('mark',(.42,.42,.42),rough=.7),
 cap=mat('cap',(.44,.32,.21),rough=.42,coat=.2),c0g=mat('c0g',(.70,.68,.62),rough=.42,coat=.2),res=mat('res',(.014,.014,.017),rough=.3,coat=.4),alu=mat('alumina',(.78,.77,.74),rough=.5),
 white=mat('white',(.80,.80,.78),rough=.45),ferrite=mat('ferrite',(.03,.03,.032),rough=.6),
 pla=printed('petgZ',2),plax=printed('petgX',0),
 pouch=mat('pouch',(.30,.31,.33),.85,.42),kapton=mat('kapton',(.62,.30,.04),rough=.25,coat=.6),
 red=mat('red',(.60,.012,.012),rough=.35),black=mat('blk',(.012,.012,.013),rough=.38),steel=mat('steel',(.62,.62,.63),1,.22),
 led=mat('led',(.75,.85,.95),rough=.15,coat=.5),ledon=mat('ledon',(.1,.4,1),rough=.3))
M['ledon'].node_tree.nodes['Principled BSDF'].inputs['Emission Color'].default_value=(.05,.32,1,1)
sh=mat('shieldtop',(.66,.65,.63),1,.33); tex(sh,W('maps','shield.png'),'Base Color',False); M['shieldtop']=sh
it=mat('indtop',(.8,.8,.78),rough=.45); tex(it,W('maps','ind.png'),'Base Color',False); M['indtop']=it
pn=mat('panel',(.01,.015,.04),rough=.3,coat=1.); pn.node_tree.nodes['Principled BSDF'].inputs['Coat Roughness'].default_value=.05
tex(pn,W('maps','panel_col.png'),'Base Color',False); tex(pn,W('maps','panel_metal.png'),'Metallic'); M['panel']=pn

# ---------- helpers ----------
root=bpy.data.objects.new('root',None); sc.collection.objects.link(root)
S=.1; BASE=Matrix.Rotation(math.radians(90),4,'X')@Matrix.Scale(S,4)@Matrix.Translation((0,-75,0))
def link(ob): sc.collection.objects.link(ob); ob.parent=root; return ob
def obj(name,V,T,mats,idx=None,uv=None,smooth=30,bevel=0):
    me=bpy.data.meshes.new(name); me.from_pydata([tuple(map(float,v)) for v in V],[],[tuple(map(int,t)) for t in T])
    for m in mats: me.materials.append(M[m])
    if idx is not None: me.polygons.foreach_set('material_index',np.asarray(idx,np.int32))
    bm=bmesh.new(); bm.from_mesh(me); bmesh.ops.remove_doubles(bm,verts=bm.verts,dist=1e-4); bmesh.ops.dissolve_degenerate(bm,edges=bm.edges,dist=1e-5); bm.to_mesh(me); bm.free()
    if uv:
        l=me.uv_layers.new(name='UVMap'); co=np.zeros(len(me.vertices)*3,np.float32); me.vertices.foreach_get('co',co); co=co.reshape(-1,3); vi=np.zeros(len(me.loops),np.int32); me.loops.foreach_get('vertex_index',vi)
        x0,x1,y0,y1=uv; u=np.stack([(co[vi,0]-x0)/(x1-x0),(co[vi,1]-y0)/(y1-y0)],1).astype(np.float32); l.data.foreach_set('uv',u.ravel())
    me.shade_smooth(); me.set_sharp_from_angle(angle=math.radians(smooth)); ob=link(bpy.data.objects.new(name,me))
    if bevel: b=ob.modifiers.new('b','BEVEL'); b.width=bevel; b.segments=2; b.limit_method='ANGLE'; b.angle_limit=math.radians(40)
    return ob
def boxv(x0,y0,z0,x1,y1,z1):
    V=[(x,y,z) for z in (z0,z1) for y in (y0,y1) for x in (x0,x1)]
    F=[(0,2,3,1),(4,5,7,6),(0,1,5,4),(2,6,7,3),(0,4,6,2),(1,3,7,5)]; return V,F
def cyl(name,p,axis,r,h,m,n=40,bevel=0):
    V=[];F=[]
    for k in range(2):
        for i in range(n):
            a=2*math.pi*i/n; c,s_=r*math.cos(a),r*math.sin(a); V.append((p[0]+k*h,p[1]+c,p[2]+s_) if axis=='x' else (p[0]+c,p[1]+s_,p[2]+k*h))
    F=[tuple(range(n))[::-1],tuple(range(n,2*n))]+[(i,(i+1)%n,n+(i+1)%n,n+i) for i in range(n)]
    return obj(name,V,F,[m],bevel=bevel)
Z=np.load(W('mesh','pcb.npz')); J=json.load(open(W('mesh','pcb.json'))); E_=np.load(W('mesh','enc.npz'))

# ---------- board: 1.6 mm substrate rebuilt from the Gerber profile ----------
PR=[(9,98),(13,102),(13,103),(13,141),(9,145),(-9,145),(-13,141),(-13,102),(-9,98),(-9,15.4821),(-1.0185,0),(1.0207,0),(9,15.4799)]
n=len(PR); V=[(x,y,0) for x,y in PR]+[(x,y,-1.6) for x,y in PR]
F=[tuple(range(n))[::-1],tuple(range(n,2*n))]+[(i,(i+1)%n,n+(i+1)%n,n+i) for i in range(n)]
me=bpy.data.meshes.new('pcb'); me.from_pydata(V,[],F); [me.materials.append(M[k]) for k in('top','bot','edge')]
bm=bmesh.new(); bm.from_mesh(me); bmesh.ops.recalc_face_normals(bm,faces=bm.faces); bm.to_mesh(me); bm.free()
for p in me.polygons: p.material_index=0 if p.normal.z>.5 else 1 if p.normal.z<-.5 else 2
l=me.uv_layers.new(name='UVMap')
for lp in me.loops: c=me.vertices[lp.vertex_index].co; l.data[lp.index].uv=((c.x+14)/28,(c.y+1)/147)
pcb=link(bpy.data.objects.new('pcb',me))

# ---------- components from MSV4.step ----------
def comp_of(s):
    for lo,hi,k in((8,10,8),(11,42,11),(43,74,43),(75,82,75),(89,91,89),(109,112,109)):
        if lo<=s<=hi: return k
    return s
CAPC=(0.144,0.397,0.578); RESC=(0.03,0.03,0.03); parts={}; fil=set()
def add(comp,ob): parts.setdefault(comp,[]).append(ob)
def passive(m,k,dz):
    x0,y0,_=m['min']; dx,dy,h=m['dim']; z0=dz; long_y=dy>dx; cap=k in('cap','c0g'); t=.42; g=.03; g2=.045
    L=dy if long_y else dx; Wd=dx if long_y else dy; cx,cy=x0+dx/2,y0+dy/2; sg=1 if dz>-0.5 else -1; zt=lambda z: z0+z
    def put(bx,mm,b): # bx in (long,width,z)
        a0,w0,q0,a1,w1,q1=bx
        lo=(cx+w0,cy+a0) if long_y else (cx+a0,cy+w0); hi=(cx+w1,cy+a1) if long_y else (cx+a1,cy+w1)
        v,f=boxv(lo[0],lo[1],zt(q0),hi[0],hi[1],zt(q1)); return obj('p',v,f,[mm],bevel=b)
    if cap: add(m['shape'],put((-L/2+g2,-Wd/2+g,g,L/2-g2,Wd/2-g,h-g),k,.05))
    else:
        add(m['shape'],put((-L/2+g2,-Wd/2+g,g,L/2-g2,Wd/2-g,h-.09),'alu',.02)); add(m['shape'],put((-L/2+t-.03,-Wd/2+g+.02,h-.1,L/2-t+.03,Wd/2-g-.02,h-.02),'res',.02))
    for q in(-1,1):
        a=sorted((q*L/2,q*(L/2-t))); add(m['shape'],put((a[0],-Wd/2,0,a[1],Wd/2,h),'tin',.06))
        # solder fillet
        e=.34; hh=h*.55; nn=6; P=[(0,0)]+[(e*(1-math.sin(i*math.pi/2/nn)),hh*(1-math.cos(i*math.pi/2/nn))) for i in range(nn+1)]
        Vv=[];Ff=[]
        for w in(-Wd/2+.03,Wd/2-.03):
            for (u,zv) in P:
                A=q*(L/2-.01+u); Vv.append((cx+w,cy+A,zt(zv)) if long_y else (cx+A,cy+w,zt(zv)))
        N=len(P); Ff=[tuple(range(N)),tuple(range(N,2*N))[::-1]]+[(i,(i+1)%N,N+(i+1)%N,N+i) for i in range(N)]
        add(m['shape'],obj('fil',Vv,Ff,['tin'],smooth=50)); fil.add(parts[m['shape']][-1].name)
for m in J[1:]:
    i=m['id']; pal=m['pal'][0]; z0=m['min'][2]; dz=-1.18852 if z0<-.3 else 0; s=comp_of(m['shape'])
    if i==225: continue            # DNP pad: empty on the built boards
    if tuple(pal)==CAPC: passive(m,'c0g' if i in(54,53,218,224,230,231) else 'cap',0); continue
    if tuple(pal)==RESC:
        if dz==0: passive(m,'res',0); continue
        k='ic'
    elif i==37: k='shield'
    elif i==43: k='white'
    elif i in(206,): k='ic'
    elif i in(56,): k='shield'
    elif i==215: k='led'
    elif i in(212,213): k='gold'
    elif i in(214,): k='white'
    elif i==207: k='indtop'
    elif i in(210,): k='ferrite'
    elif i in(211,44): k='ic'
    elif tuple(pal)==(1.0,.624,.216): k='gold'
    elif tuple(pal)==(.591,.638,.855): k='tin'
    elif tuple(pal)==(0.,.216,0.): k='green'
    elif pal[0] in(.067,.107): k='ic'
    elif tuple(pal)==(.658,)*3: k='tin'
    elif tuple(pal)==(1.,1.,1.) and z0<.3: k='tin'
    else: k='mark'
    V=Z[f'v{i}'].copy(); V[:,2]+=dz
    if k=='mark' or i==211: V[:,2]+=.012
    if i==37: # shield can, with the module's own name on the lid
        o=obj('shield',V,Z[f't{i}'],['shield','shieldtop'],uv=(-5.65,5.65,127.25,140.65),smooth=35)
        for p in o.data.polygons:
            if p.normal.z>.98 and p.center.z>3.0: p.material_index=1
    elif i==207: o=obj('indtop',V,Z[f't{i}'],[k],uv=(3.15,6.85,109.15,112.85),smooth=35)
    else: o=obj(f's{i}',V,Z[f't{i}'],[k],smooth=35)
    add(s,o)
comps=[]
for s,obs in parts.items():
    bb=[o.matrix_basis@Vector(c) for o in obs for c in o.bound_box]; c=sum(bb,Vector())/len(bb); comps.append(dict(s=s,obs=obs,c=c,bot=c.z<-.5))

# ---------- enclosure, arms, panel ----------
enc=lambda i,mt,nm: obj(nm,E_[f'v{i}'],E_[f't{i}'],[mt],smooth=28)
base,lid,armL,armR,frame=enc(0,'pla','base'),enc(1,'pla','lid'),enc(2,'plax','armL'),enc(3,'plax','armR'),enc(4,'pla','frame')
v,f=boxv(-15,131.2,16.8,15,167.2,18.2); panel=obj('panel',v,f,['panel'],uv=(-15,15,131.2,167.2),bevel=.12)
scr=[]
for sx in(-1,1):
    for (py,pz) in((121.5,-2.1),(149.2,18.4)):
        x=22.0 if sx>0 else -22.0; h=cyl('scr',(x if sx>0 else x-1.25,py,pz),'x',1.85,1.25,'steel',bevel=.35)
        k=cyl('hex',(x+1.0 if sx>0 else x-1.27,py,pz),'x',.72,.27,'black',n=6); s2=cyl('sh',(x-5 if sx>0 else x,py,pz),'x',.95,5,'steel'); scr.append((sx,py>130,[h,k,s2]))
# LiPo cells (301020 class), side by side over the passives
bat=[]
for cx in(-5.4,5.4):
    v,f=boxv(cx-5,102.6,2.6,cx+5,121.0,5.6); b=obj('cell',v,f,['pouch'],bevel=.7)
    v,f=boxv(cx-4.6,120.6,3.2,cx+4.6,123.0,4.9); k=obj('kap',v,f,['kapton'],bevel=.25); ob=[b,k]
    for w,cm in((-1.1,'red'),(1.1,'black')):
        cu=bpy.data.curves.new('lead','CURVE'); cu.dimensions='3D'; cu.bevel_depth=.42; cu.bevel_resolution=4; sp=cu.splines.new('BEZIER'); pts=[(cx+w,122.6,4.1),(cx+w*1.6,125.0,4.6),(cx*.45+w,124.2,3.0)]
        sp.bezier_points.add(2)
        for bp,p in zip(sp.bezier_points,pts): bp.co=p; bp.handle_left_type=bp.handle_right_type='AUTO'
        cu.materials.append(M[cm]); ob.append(link(bpy.data.objects.new('lead',cu)))
    bat.append(ob)
# panel wires: rear terminals -> arm channel -> case entry
wires=[]
for q,cm in((-1,'red'),(1,'black')):
    cu=bpy.data.curves.new('wire','CURVE'); cu.dimensions='3D'; cu.bevel_depth=.46; cu.bevel_resolution=4; cu.resolution_u=16; sp=cu.splines.new('BEZIER'); sp.bezier_points.add(6)
    for bp in sp.bezier_points: bp.handle_left_type=bp.handle_right_type='AUTO'
    cu.materials.append(M[cm]); wires.append((q,cu,link(bpy.data.objects.new('wire',cu))))

# ---------- animation state ----------
def ss(t,a,b):
    x=min(1,max(0,(t-a)/(b-a))); return x*x*x*(x*(6*x-15)+10)
def mix(a,b,x): return a+(b-a)*x
rng=np.random.default_rng(7)
order=sorted([c for c in comps if not c['bot']],key=lambda c:(0 if c['s']==2 else 1 if c['s'] in(8,108,75,11,43,107,7) else 2, -c['c'].y+rng.uniform(-6,6)))
for k,c in enumerate(order): c['t0']=.25+(0 if k==0 else .35+1.75*(k/len(order))**.9); c['rot']=rng.uniform(-.7,.7,3)*(0.35 if c['s']==2 else 1)
for c in comps:
    if c['bot']: c['t0']=-9; c['rot']=np.zeros(3)
PN=Vector((0,121.5,-2.1)); PF=Vector((0,149.2,18.4)); A0=math.atan2(20.5,27.7); LA=math.hypot(20.5,27.7)
T=Matrix.Translation; RX=lambda a: Matrix.Rotation(a,4,'X')
def about(p,R): return T(p)@R@T(-p)
def setm(obs,mm):
    for o in obs: o.matrix_basis=mm
def state(t):
    """Positions of every part at time t (s); returns root transform and camera."""
    for c in comps:
        u=(t-c['t0'])/.62
        if u>=1: setm(c['obs'],Matrix()); vis=True
        else:
            vis=u>0; e=1-(1-max(0,u))**3.2; h=(1-e)*(30 if c['s']!=2 else 38); s=min(1,max(.001,u*4))
            setm(c['obs'],about(c['c'],T((0,0,h))@Matrix.Rotation((1-e)*c['rot'][2]*2,4,'Z')@Matrix.Rotation((1-e)*c['rot'][0],4,'X')@Matrix.Rotation((1-e)*c['rot'][1],4,'Y')@Matrix.Scale(s,4)))
        for o in c['obs']: o.hide_render=not vis or (u<1 and o.name in fil)
    # arrive: fly in from further out; e_*: exploded(1) -> closed(0)
    arr=lambda a:1-ss(t,a,a+1.35)
    eb,eB,el,ea=1-ss(t,8.9,10.2),1-ss(t,8.75,9.9),1-ss(t,9.15,10.45),1-ss(t,9.4,10.8)
    far=70
    zb=-36*eb-190*arr(3.55); zB=15*eB+far*arr(3.65); zl=43*el+far*arr(3.8); za=58*ea+far*arr(3.95); sx_=9*ea; sc_=4.5*ea+10*(1-ss(t,4.4,5.6))
    place(-70*arr(3.55),zb,zB,zl,za,sx_,sc_,ss(t,10.45,11.75),t>3.55)
    return dict(eb=eb,ea=ea)
def place(xb,zb,zB,zl,za,sx_,sc_,dep,show=True):
    """Case back, cells, lid and panel arm at the given offsets (mm); dep = 0 panel folded, 1 tilted out."""
    setm([base],T((xb,0,zb))); [setm(b,T((0,0,zB))) for b in bat]; setm([lid],T((0,0,zl)))
    a=mix(A0,math.radians(17),dep); tilt=mix(0,math.radians(50),dep)
    G=T((0,0,za)); Ra=about(PN,RX(a-A0)); pf=PN+Vector((0,LA*math.cos(a),LA*math.sin(a))); Fm=T(pf)@RX(-tilt)@T(-PF)
    setm([armL],T((-sx_,0,0))@G@Ra); setm([armR],T((sx_,0,0))@G@Ra); setm([frame,panel],G@Fm)
    for sx,fr,obs in scr: setm(obs,T((sx*(sx_+sc_),0,0))@G@(Fm if fr else Ra))
    for o in[base,lid,armL,armR,frame,panel]+[o for b in bat for o in b]+[o for s in scr for o in s[2]]+[w[2] for w in wires]: o.hide_render=not show
    for q,cu,_ in wires:
        W3=lambda y,z,x: G@(T((-sx_,0,0))@Ra@Vector((x,y,z)))
        d=Vector((0,math.cos(A0),math.sin(A0))); nrm=Vector((0,-math.sin(A0),math.cos(A0)))
        arm=lambda f: G@T((-sx_,0,0))@Ra@(PN+d*(LA*f)+nrm*(q*.55)+Vector((-19.75,0,0)))
        pts=[G@Fm@Vector((q*2.0,149.2,15.6)),G@Fm@Vector((-7+q*.5,147.5+q*.6,13.2)),G@Fm@Vector((-15.5,146.5+q*.7,14.2)),arm(.80),arm(.45),arm(.14),T((0,0,zl))@Vector((-16.0,121.5+q*.55,4.3))]
        for bp,p in zip(cu.splines[0].bezier_points,pts): bp.co=p
# ---------- loop: u runs 0..1 and every value at 1 equals the value at 0; the turn never stops ----------
def win(u,a,b,c,d): return ss(u,a,b)*(1-ss(u,c,d))
LR=np.random.default_rng(3)
for c in comps: c['lift']=11 if c['s']==2 else 7.5 if c['s'] in(8,108,75,11,43,107,7) else LR.uniform(2.5,6.5); c['ph']=LR.uniform(-.02,.02)
def loop_state(u):
    for c in comps:
        e=0 if c['bot'] else win(u,.25+c['ph'],.42+c['ph'],.56+c['ph'],.71+c['ph'])
        setm(c['obs'],T((0,0,c['lift']*e)))
        for o in c['obs']: o.hide_render=e>0 and o.name in fil
    eb,eB,el,ea=win(u,.17,.40,.62,.85),win(u,.19,.41,.60,.82),win(u,.16,.39,.63,.86),win(u,.13,.37,.65,.89)
    place(0,-30*eb,21*eB,44*el,58*ea,8*ea,5*ea,1-win(u,.06,.24,.80,.98))
    # one full turn per loop: slow while open, quicker past the closed back, never stopped
    th=360*(u-.5)+C['ease']*57.3*math.sin(2*math.pi*u)+C['face']; o=win(u,.08,.44,.56,.92)
    lean=Matrix.Rotation(math.radians(mix(C['lean0'],C['lean1'],o)),4,'Y'); c=Vector((0,mix(C['y0'],C['y1'],win(u,0,.27,.68,1)),mix(5,C['z1'],o)))
    root.matrix_world=lean@Matrix.Rotation(math.radians(th),4,'Z')@Matrix.Rotation(math.radians(90),4,'X')@Matrix.Scale(S,4)@T(-c)
    e=math.radians(C['elev']); d=mix(C['d0'],C['d1'],o); dv=Vector((0,-math.cos(e),math.sin(e)))
    co.matrix_world=T(dv*d)@(-dv).to_track_quat('-Z','Y').to_matrix().to_4x4(); cd.lens=62; cd.dof.focus_distance=d; cd.dof.aperture_fstop=16
# lean and distance closed(0)/open(1), point kept in frame, camera elevation, turn easing, angle when fully open
C=dict(lean0=62,lean1=12,d0=39,d1=31.5,y0=90,y1=125,z1=15,elev=12,ease=.7,face=50); C.update(json.loads(os.environ.get('LOOPCAM','{}')))
# camera keys: t, target(world, x y z), azimuth, elevation, distance, focal, fstop
K=[(0.0,(-.15,-.1,4.65),-36,34,5.4,62,.8),(1.7,(.05,-.1,4.40),-24,38,6.2,62,.85),(3.1,(.1,-.1,4.0),-20,36,8.2,62,1.2),(5.4,(.30,-2.05,.15),-50,13,31,62,20),
   (8.8,(.30,-2.05,.15),-58,11,30.4,62,20),(10.8,(-1.2,-.1,.3),-42,9,29.5,62,20),(12.2,(-2.25,.85,.35),-28,7,28.7,62,20),(14.5,(-2.25,.85,.35),-22,7,28.2,62,20)]
KA=np.array([[k[0],*k[1],*k[2:]] for k in K])
def cam(t):
    # monotone cubic (PCHIP) through the keys
    x=KA[:,0]; r=[]
    for j in range(1,KA.shape[1]):
        y=np.log(KA[:,j]) if j in(6,8) else KA[:,j]; h=np.diff(x); d=np.diff(y)/h; m=np.zeros_like(y)
        for i in range(1,len(y)-1):
            if d[i-1]*d[i]>0: w1,w2=2*h[i]+h[i-1],h[i]+2*h[i-1]; m[i]=(w1+w2)/(w1/d[i-1]+w2/d[i])
        i=min(len(h)-1,max(0,int(np.searchsorted(x,t,side='right')-1))); u=min(1,max(0,(t-x[i])/h[i]))
        v=(2*u**3-3*u*u+1)*y[i]+(u**3-2*u*u+u)*h[i]*m[i]+(-2*u**3+3*u*u)*y[i+1]+(u**3-u*u)*h[i]*m[i+1]; r.append(math.exp(v) if j in(6,8) else v)
    return r
cd=bpy.data.cameras.new('c'); co=bpy.data.objects.new('c',cd); sc.collection.objects.link(co); sc.camera=co; cd.sensor_width=36; cd.sensor_fit='HORIZONTAL'; cd.clip_start=.05; cd.dof.use_dof=True
def setcam(t):
    x,y,z,az,el,d,fl,fs=cam(t); a,e=math.radians(az),math.radians(el); tg=Vector((x,y,z)); dv=Vector((math.sin(a)*math.cos(e),-math.cos(a)*math.cos(e),math.sin(e)))
    p=tg+dv*d; co.matrix_world=T(p)@(-dv).to_track_quat('-Z','Y').to_matrix().to_4x4(); cd.lens=fl; cd.dof.focus_distance=d; cd.dof.aperture_fstop=fs

# ---------- lights ----------
def area(loc,to,size,power,col=(1,1,1),sy=None):
    L=bpy.data.lights.new('a','AREA'); L.energy=power; L.color=col; L.size=size
    if sy: L.shape='RECTANGLE'; L.size_y=sy
    o=bpy.data.objects.new('a',L); sc.collection.objects.link(o); d=Vector(to)-Vector(loc); o.matrix_world=T(Vector(loc))@d.to_track_quat('-Z','Y').to_matrix().to_4x4(); o.visible_camera=False; return L
area((-15,-20,24),(0,0,2),10,7000,(1,.96,.91))            # key
area((27,-1,4),(0,0,0),6,5200,(.86,.93,1),30)            # right strip
card=area((12,-20,-17),(0,0,3),9,1500,(1,.98,.95))             # CARD: glints in the solder during the close-up
area((-22,9,2),(0,0,0),6,7600,(.80,.92,1),32)             # left rim
area((17,15,6),(0,0,0),6,7600,(1,.95,.88),32)             # right rim
area((-6,-30,-12),(0,0,-3),20,1900,(.9,.96,1))            # low fill: lifts the blade
wd=bpy.data.worlds.new('w'); sc.world=wd; wd.use_nodes=True; wd.node_tree.nodes['Background'].inputs[0].default_value=(.55,.62,.70,1); wd.node_tree.nodes['Background'].inputs[1].default_value=.28

# ---------- render ----------
if LOOP:    # the panel turns through every light's reflection: a duller face keeps it from flashing white
    b=M['panel'].node_tree.nodes['Principled BSDF']; b.inputs['Coat Weight'].default_value=.12; b.inputs['Coat Roughness'].default_value=.3
    for l in list(b.inputs['Metallic'].links): M['panel'].node_tree.links.remove(l)
    b.inputs['Metallic'].default_value=0; b.inputs['Roughness'].default_value=.62; b.inputs['Specular IOR Level'].default_value=.2
root.matrix_world=BASE
r=sc.render; r.engine='CYCLES'; r.resolution_x,r.resolution_y=(1280,640) if LOOP else (1080,1350); r.resolution_percentage=scale; r.film_transparent=True; r.use_persistent_data=True
r.image_settings.file_format='PNG'; r.image_settings.color_mode='RGBA'; r.image_settings.compression=30
cp=bpy.context.preferences.addons['cycles'].preferences; cp.compute_device_type='OPTIX'; cp.get_devices()
for d in cp.devices: d.use=d.type=='OPTIX'
cy=sc.cycles; cy.device='GPU'; cy.samples=samples; cy.use_adaptive_sampling=True; cy.adaptive_threshold=.02; cy.use_denoising=True; cy.denoiser='OPTIX'; cy.max_bounces=6; cy.glossy_bounces=4; cy.diffuse_bounces=3; cy.sample_clamp_indirect=4; cy.blur_glossy=.6
sc.view_settings.view_transform='AgX'; sc.view_settings.look='AgX - Medium High Contrast'; sc.view_settings.exposure=.28
# label anchors, projected per frame for the 2D label pass
from bpy_extras.object_utils import world_to_camera_view as w2c
ANCH=dict(panelb=(frame,(8,129.9,17.2)),cellsb=(bat[1][0],(5.4,102.7,5)),panel=(panel,(0,167.0,18.2)),arm=(armR,(21.2,137,9)),lid=(lid,(0,146,6)),cells=(bat[1][0],(5.4,103,4)),module=(parts[2][0],(5.6,143.5,1.0)),
 bq=(parts[8][0],(5.5,116.5,1)),lockin=(parts[11][0],(0,109.2,.55)),elec=(pcb,(4.75,60,0)),elec2=(pcb,(-4.75,60,0)),ntc=(parts[89][0],(0,16.8,.55)),base=(base,(-16.0,140,.7)),led=(pcb,(-10,138,-1.6)))
if MAIN:
    fl=[int(x) for x in frames.split(',')] if '-' not in frames else list(range(int(frames.split('-')[0]),int(frames.split('-')[1])+1))
    A={}
    for f_ in fl:
        if LOOP: loop_state(f_/LOOP%1); card.energy=700
        else: t=f_/FPS; state(t); setcam(t); card.energy=250+1250*(1-ss(t,2.8,4.8))
        bpy.context.view_layer.update()
        A[f_]={k:[round(c,5) for c in w2c(sc,co,(root.matrix_world@o.matrix_basis)@Vector(p))] for k,(o,p) in ANCH.items()}
        fp=os.path.join(out,f'{f_:04d}.png')
        if not(os.path.exists(fp) and '--force' not in sys.argv):
            t0=time.time(); r.filepath=fp; bpy.ops.render.render(write_still=True); print(f'F{f_} {time.time()-t0:.2f}s',flush=True)
    json.dump(A,open(os.path.join(out,f'anch_{fl[0]:04d}.json'),'w'))
    if '--save' in sys.argv: bpy.ops.wm.save_as_mainfile(filepath=os.path.join(out,'msv4.blend'))
