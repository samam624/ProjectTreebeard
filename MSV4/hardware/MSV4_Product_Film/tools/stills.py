# Still renders for the README, built from the film's parts (film_scene.py) plus the receiver and older boards.
# usage: stills.py OUTDIR NAMES(e.g. system,states) SCALE% SAMPLES     then stills_finish.py for background and labels
# env: FILM_WORK, prepared with prepare.py and prepare_stills.py
import sys, os, json, math, time
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
from film_scene import *
from mathutils import noise, Euler
OUT,NAMES,SCALE,SAMP=os.path.abspath(sys.argv[1]),sys.argv[2].split(','),int(sys.argv[3]),int(sys.argv[4]); os.makedirs(OUT,exist_ok=True)
RZ=lambda d: Matrix.Rotation(math.radians(d),4,'Z'); RXd=lambda d: Matrix.Rotation(math.radians(d),4,'X')
CO=[o for c in comps for o in c['obs']]; stage=[]; ANC={}
def stand(x,y,z,az,c=(0,0,0)): return T((x,y,z))@RZ(az)@RXd(90)@Matrix.Scale(S,4)@T((-c[0],-c[1],-c[2]))   # STEP mm (y up) -> world cm (z up)
def snap(m,keep=lambda o:True):
    """Freeze the probe in its current pose and stand a copy of it at m."""
    e=bpy.data.objects.new('e',None); sc.collection.objects.link(e); e.matrix_world=m; stage.append(e)
    for o in list(root.children):
        if o.hide_render or not keep(o): continue
        c=o.copy(); c.data=o.data.copy() if o.type=='CURVE' else o.data; c.parent=e; c.matrix_basis=o.matrix_basis.copy(); sc.collection.objects.link(c); stage.append(c)
    return e
def grp(m):
    e=bpy.data.objects.new('g',None); sc.collection.objects.link(e); e.matrix_world=m; stage.append(e); return e
def put(ob,e): ob.parent=e; stage.append(ob); return ob
def closed(dep): state(13.5); place(0,0,0,0,0,0,0,dep)
def camera(tg,az,el,d,lens=62,f=22):
    a,e=math.radians(az),math.radians(el); dv=Vector((math.sin(a)*math.cos(e),-math.cos(a)*math.cos(e),math.sin(e))); tg=Vector(tg)
    co.matrix_world=T(tg+dv*d)@(-dv).to_track_quat('-Z','Y').to_matrix().to_4x4(); cd.lens=lens; cd.dof.focus_distance=d; cd.dof.aperture_fstop=f
def floor(z):
    me=bpy.data.meshes.new('floor'); me.from_pydata([(-90,-60,z),(90,-60,z),(90,60,z),(-90,60,z)],[],[(0,1,2,3)]); o=bpy.data.objects.new('floor',me); sc.collection.objects.link(o); o.is_shadow_catcher=True; stage.append(o)

# ---------- bare boards from their Gerbers ----------
OUTL=dict(msv1=[(2.54,139.7),(0,137.16),(0,0),(22.86,-22.86),(25.4,-22.86),(48.26,0),(48.26,137.16),(45.72,139.7)],
 msv2=[(18.02,-31),(15.99,-31),(0,0),(0,84),(3,87),(3,98),(0,101),(0,163),(2,165),(32,165),(34,163),(34,101),(31,98),(31,87),(34,84),(34,0)],
 msv3=[(22,87),(18,83),(18,0),(10.02,-15.5),(7.98,-15.5),(0,0),(0,83),(-4,87),(-4,142),(0,146),(18,146),(22,142)],ctrl=[(0,0),(51,0),(51,70),(0,70)])
WINB=dict(msv1=(-1,49.26,-23.86,140.7),msv2=(-1,35,-32,166),msv3=(-5,23,-16.5,147),ctrl=(-1,52,-1,71))
def slab(name,e,basis=None):
    for s in('Top','Bot'):
        if name+s not in M: M[name+s]=pcbmat(s,name+'_'); M[name+s].node_tree.nodes['Principled BSDF'].inputs['Coat Weight'].default_value=.05; M[name+s].node_tree.nodes['Principled BSDF'].inputs['Specular IOR Level'].default_value=.3
    P=OUTL[name]; n=len(P); V=[(x,y,0) for x,y in P]+[(x,y,-1.6) for x,y in P]; F=[tuple(range(n))[::-1],tuple(range(n,2*n))]+[(i,(i+1)%n,n+(i+1)%n,n+i) for i in range(n)]
    me=bpy.data.meshes.new(name); me.from_pydata(V,[],F); [me.materials.append(M[k]) for k in(name+'Top',name+'Bot','edge')]
    bm=bmesh.new(); bm.from_mesh(me); bmesh.ops.recalc_face_normals(bm,faces=bm.faces); bm.to_mesh(me); bm.free(); w=WINB[name]
    for p in me.polygons: p.material_index=0 if p.normal.z>.5 else 1 if p.normal.z<-.5 else 2
    l=me.uv_layers.new(name='UVMap')
    for lp in me.loops: c=me.vertices[lp.vertex_index].co; l.data[lp.index].uv=((c.x-w[0])/(w[1]-w[0]),(c.y-w[2])/(w[3]-w[2]))
    o=bpy.data.objects.new(name,me); sc.collection.objects.link(o); o.matrix_basis=basis or Matrix(); return put(o,e)

# ---------- receiver ----------
M['case']=printed('caseblk',1,(.030,.031,.033)); M['ledblk']=mat('lcdframe',(.01,.01,.011),rough=.4); M['dpcb']=mat('dpcb',(.012,.075,.022),rough=.35,coat=.3); M['amber']=mat('amber',(.60,.30,.02),rough=.4)
scm=mat('screen',(.004,.004,.005),rough=.12,coat=.6); n_=scm.node_tree; b_=n_.nodes['Principled BSDF']; ti=n_.nodes.new('ShaderNodeTexImage'); ti.image=bpy.data.images.load(W('maps','screen.png')); ti.extension='EXTEND'
n_.links.new(ti.outputs['Color'],b_.inputs['Emission Color']); b_.inputs['Emission Strength'].default_value=1.9; M['screen']=scm
CZ,CJ=np.load(W('mesh','dccase.npz')),json.load(open(W('mesh','dccase.json'))); BZ,BJ=np.load(W('mesh','dcboards.npz')),json.load(open(W('mesh','dcboards.json')))
SHIFT=np.array((-3.4,-3.8,-.3),np.float32)      # where the controller really sits, see DisplayCenter/.../V2/README.md
def bmat(m):
    i,p=m['id'],m['pal'][0]
    if i in(1,254) or tuple(p)==(.591,.638,.855): return 'tin' if i!=254 else 'shield'
    if i==302: return 'dpcb'
    if 303<=i<=306 or 313<=i<=330: return 'gold'
    if i in(2,301): return 'ic'
    if i in(158,226,307,308,309,310,312): return 'ledblk'
    if i==161: return 'amber'
    if i==311: return 'screen'
    if i==198: return 'white'
    if i==337: return 'amber'
    if max(p)<.12: return 'ic'
    if min(p)>.95: return 'mark'
    if tuple(p)==(.913,)*3: return 'c0g'
    return 'tin'
def receiver(m,gap=0,screen=True):
    """gap 0 = assembled; otherwise the layers move apart along the viewing axis by gap (mm)."""
    e=grp(m)
    def add(V,F,mt,z,uv=None,smooth=28):
        o=obj('rx',V,F,[mt],uv=uv,smooth=smooth); o.parent=e; o.matrix_basis=T((0,0,z)); stage.append(o); return o
    off=dict(cover=1.55*gap,lcd=.62*gap,ctrl=-.35*gap,shell=-1.6*gap,kick=-2.15*gap)
    for k,nm in((0,'cover'),(1,'shell'),(2,'kick')): add(CZ[f'v{k}'],CZ[f't{k}'],'case',off[nm])
    for q in BJ:
        i=q['id']
        if i==0: continue
        ct=i<=301 or 312<=i<=330; V=BZ[f'v{i}']+(SHIFT if ct else 0); z=off['ctrl' if ct else 'lcd']
        if i==311: V=V.copy(); x0,y0=V[:,0].min(),V[:,1].min(); add(V,BZ[f't{i}'],'screen',z,uv=(x0,x0+83.52,y0,y0+55.68))
        else: add(V,BZ[f't{i}'],bmat(q),z)
    # controller board from its Gerbers: its component side faces the back of the case
    slab('ctrl',e,T((0,0,off['ctrl']))@T((-63.5-3.4,61.5-3.8,-5.3))@RXd(180)); return e,off
def lean():
    """Rotation (deg) that puts the feet and the kickstand tip on the same table plane, and the height of that plane."""
    A=np.concatenate([CZ['v0'],CZ['v1']]); K=CZ['v2']; lo,hi=0.,45.
    def f(a): r=math.radians(a); y=lambda V:(V[:,1]*math.cos(r)-V[:,2]*math.sin(r)).min(); return y(A)-y(K),min(y(A),y(K))
    for _ in range(50):
        a=(lo+hi)/2
        if f(a)[0]>0: hi=a
        else: lo=a
    return a,f(a)[1]

# ---------- soil, pot and plant (illustrative) ----------
def soilmat(cut=False):
    m=mat('soil'+str(cut),(.02,.012,.008),rough=.95); n=m.node_tree; b=n.nodes['Principled BSDF']; tc=n.nodes.new('ShaderNodeTexCoord')
    def tx(kind,scale,**k): t=n.nodes.new(kind); t.inputs['Scale'].default_value=scale; n.links.new(tc.outputs['Object'],t.inputs['Vector']); return t
    a,v=tx('ShaderNodeTexNoise',2.6),tx('ShaderNodeTexVoronoi',5.5); a.inputs['Detail'].default_value=9; r=n.nodes.new('ShaderNodeValToRGB'); r.color_ramp.elements[0].position=.34; r.color_ramp.elements[1].position=.72
    r.color_ramp.elements[0].color=(.010,.006,.004,1); r.color_ramp.elements[1].color=(.075,.043,.026,1); n.links.new(a.outputs[0],r.inputs[0]); n.links.new(r.outputs[0],b.inputs['Base Color'])
    s=n.nodes.new('ShaderNodeMath'); s.operation='ADD'; n.links.new(a.outputs[0],s.inputs[0]); n.links.new(v.outputs['Distance'],s.inputs[1]); bp=n.nodes.new('ShaderNodeBump'); bp.inputs['Strength'].default_value=1.; bp.inputs['Distance'].default_value=.10 if cut else .16
    n.links.new(s.outputs[0],bp.inputs['Height']); n.links.new(bp.outputs[0],b.inputs['Normal'])
    if cut:     # crumbs of different browns with the odd white perlite grain, like the loose soil on top
        a.inputs['Scale'].default_value=1.1; v.inputs['Scale'].default_value=4.2; sp=n.nodes.new('ShaderNodeSeparateColor'); n.links.new(v.outputs['Color'],sp.inputs[0])
        def mathn(op,x,y): q=n.nodes.new('ShaderNodeMath'); q.operation=op; n.links.new(x,q.inputs[0]); (n.links.new(y,q.inputs[1]) if hasattr(y,'links') else setattr(q.inputs[1],'default_value',y)); return q.outputs[0]
        r.color_ramp.elements[0].position=.15; r.color_ramp.elements[1].position=.95; mixv=mathn('ADD',mathn('MULTIPLY',a.outputs[0],.55),mathn('MULTIPLY',sp.outputs[0],.5)); n.links.new(mixv,r.inputs[0])
        pf=mathn('MULTIPLY',mathn('GREATER_THAN',sp.outputs[1],.987),mathn('LESS_THAN',v.outputs['Distance'],.42)); mx=n.nodes.new('ShaderNodeMix'); mx.data_type='RGBA'; n.links.new(pf,mx.inputs['Factor']); n.links.new(r.outputs[0],mx.inputs[6]); mx.inputs[7].default_value=(.55,.53,.48,1); n.links.new(mx.outputs[2],b.inputs['Base Color'])
    return m
M['soil'],M['soilcut']=soilmat(),soilmat(True); M['peb']=mat('peb',(.040,.024,.015),rough=.95); M['peb2']=mat('peb2',(.085,.050,.030),rough=.9); M['perl']=mat('perl',(.62,.60,.55),rough=.85)
M['terra']=mat('terra',(.36,.125,.060),rough=.72); M['leaf']=mat('leaf',(.020,.095,.028),rough=.34,coat=.25); M['stem']=mat('stem',(.075,.17,.05),rough=.5)
def height(x,y): return .16*noise.fractal(Vector((x*.55,y*.55,3.1)),.9,2.1,5)+.05*noise.noise(Vector((x*2.4,y*2.4,0)))
def mesh(name,V,F,m,smooth=True):
    me=bpy.data.meshes.new(name); me.from_pydata(V,[],F); me.materials.append(M[m]); o=bpy.data.objects.new(name,me); sc.collection.objects.link(o); stage.append(o)
    if smooth: me.shade_smooth()
    return o
def pebbles(n,inside,z,seed=4,y1=None):
    R=np.random.default_rng(seed); kinds=[]
    for k in range(7):
        bm=bmesh.new(); bmesh.ops.create_icosphere(bm,subdivisions=2,radius=1)
        for v in bm.verts: v.co*=1+.38*noise.noise(v.co*1.3+Vector((k*7.,0,0)))
        me=bpy.data.meshes.new('peb'); bm.to_mesh(me); bm.free(); me.materials.append(M['perl' if k==0 else 'peb2' if k<3 else 'peb']); me.shade_smooth(); kinds.append(me)
    c=0
    while c<n:
        x,y=inside(R)
        if x is None: continue
        k=0 if R.random()<.055 else int(R.integers(1,7)); r=float(R.gamma(3.,.028))+.03; r=min(r,.24)
        o=bpy.data.objects.new('p',kinds[k]); o.matrix_world=T((x,y,z+height(x,y)+r*.2))@Euler(tuple(R.uniform(0,6.3,3))).to_matrix().to_4x4()@Matrix.Diagonal((r,r*float(R.uniform(.6,1)),r*float(R.uniform(.5,.9)),1)); sc.collection.objects.link(o); stage.append(o); c+=1
def pot(cx,cy,zt,r=6.5,h=11.5):
    """Terracotta pot with its soil surface at zt."""
    prof=[(r*.70,-h),(r*1.02,1.15-2.0),(r*1.02,1.15-2.0),(r*1.13,1.15-2.0),(r*1.15,1.15-1.85),(r*1.16,1.0),(r*1.14,1.15),(r*1.03,1.15),(r*1.0,1.0),(r*.97,-1.5)]; N=128; V=[];F=[]
    for a in range(N):
        t=2*math.pi*a/N
        for q,z in prof: V.append((cx+q*math.cos(t),cy+q*math.sin(t),zt+z))
    L=len(prof)
    for a in range(N):
        for k in range(L-1): F.append((a*L+k,((a+1)%N)*L+k,((a+1)%N)*L+k+1,a*L+k+1))
    o=mesh('pot',V,F,'terra'); o.data.set_sharp_from_angle(angle=math.radians(35))
    n=90; V=[];F=[];ix={}
    for i in range(n+1):
        for j in range(n+1):
            x,y=(i/n*2-1)*r,(j/n*2-1)*r; q=math.hypot(x,y)
            if q>r*.995: x,y=x*r*.995/q,y*r*.995/q
            V.append((cx+x,cy+y,zt+height(cx+x,cy+y)))
    F=[(i*(n+1)+j,(i+1)*(n+1)+j,(i+1)*(n+1)+j+1,i*(n+1)+j+1) for i in range(n) for j in range(n)]; mesh('soil',V,F,'soil')
    def ins(R): a,q=R.uniform(0,6.283),r*.96*math.sqrt(R.random()); return cx+q*math.cos(a),cy+q*math.sin(a)
    pebbles(1500,ins,zt)
def leaf(base,az,length,rise,size,droop,seed):
    R=np.random.default_rng(seed); a=math.radians(az); d=Vector((math.cos(a),math.sin(a),0)); side=Vector((-d.y,d.x,0)); tip=base+d*length+Vector((0,0,rise))
    cu=bpy.data.curves.new('st','CURVE'); cu.dimensions='3D'; cu.bevel_depth=.085; cu.bevel_resolution=4; cu.resolution_u=20; sp=cu.splines.new('BEZIER'); sp.bezier_points.add(1); p0,p1=sp.bezier_points
    p0.co=base; p0.handle_left=base-Vector((0,0,1)); p0.handle_right=base+Vector((0,0,rise*.65))+d*length*.08; p1.co=tip; p1.handle_left=tip-d*length*.42-Vector((0,0,-rise*.10)); p1.handle_right=tip+d
    cu.materials.append(M['stem']); o=bpy.data.objects.new('st',cu); sc.collection.objects.link(o); stage.append(o)
    nu,nv=26,14; V=[];F=[]
    for i in range(nu+1):
        u=i/nu; w=size*.60*math.sin(math.pi*min(1,u**.62))**.85*(1-.18*u); along=size*1.35*(u-.12); dz=-droop*size*1.1*u*u+.12*size*u
        for j in range(nv+1):
            s=j/nv*2-1; lobe=-.24*size*(1-u)**6*abs(s)*2.2; fold=.20*w*abs(s)**1.2+.05*size*math.sin(u*15+abs(s)*2.4)*abs(s)*(1-u*.5)*.5
            V.append(tuple(tip+d*(along+lobe)+side*(w*s)+Vector((0,0,dz+fold))))
    F=[(i*(nv+1)+j,(i+1)*(nv+1)+j,(i+1)*(nv+1)+j+1,i*(nv+1)+j+1) for i in range(nu) for j in range(nv)]
    o=mesh('leaf',V,F,'leaf'); m=o.modifiers.new('s','SOLIDIFY'); m.thickness=.035; m=o.modifiers.new('ss','SUBSURF'); m.levels=m.render_levels=1

# ---------- the pictures ----------
def pic_system():
    """A probe in a pot, 7 cm deep, next to the receiver."""
    zt=9.0; cx=-7.6; pot(cx,0,zt,6.2,9.0); closed(1); snap(stand(cx+1.5,-2.0,zt-7.0,24))
    for k,(az,ln,ri,sz,dr) in enumerate(((150,4.8,8.3,4.4,.55),(95,2.8,10.6,4.6,.35),(205,5.0,5.8,4.0,.60),(48,4.4,8.9,4.3,.55),(172,2.2,11.8,4.1,.35),(12,5.4,6.4,3.8,.6),(120,5.8,5.2,3.9,.65),(245,3.4,4.4,3.1,.6))):
        leaf(Vector((cx-1.8+.25*math.cos(k*2.1),1.6+.25*math.sin(k*2.1),zt)),az,ln,ri,sz,dr,k)
    a,y0=lean(); receiver(T((9.8,-2.0,-y0*S))@RZ(-17)@RXd(90)@Matrix.Scale(S,4)@RXd(-a)); floor(0); camera((.7,0,9.7),4,10,84)
def pic_states():
    """Bare board, assembled, going into the case, sealed."""
    xs=(-14.6,-6.6,3.0,14.2); az=30; ANC.update({f's{k}':(x,0,-1.0) for k,x in enumerate(xs)})
    state(13.5); snap(stand(xs[0],0,0,az),lambda o:o is pcb); snap(stand(xs[1],0,0,az),lambda o:o is pcb or o in CO)
    place(0,-20,13,32,41,4,2.5,0); snap(stand(xs[2],0,0,52,(0,0,8)))
    closed(1); snap(stand(xs[3],0,0,22)); camera((.4,0,7.7),0,8,71)
def pic_receiver():
    """The receiver opened up, seen from behind so the controller's parts show."""
    e,off=receiver(T((0,0,5.0))@RZ(180)@RXd(90)@Matrix.Scale(S,4)@T((9.4,-9,0)),gap=36)
    for k,p in dict(cover=(-9.4,60.9,3),lcd=(-2,48,2),ctrl=(-41.4,-12.3,-5),shell=(-9.4,60.9,-12),kick=(-9.4,-27,-49)).items(): ANC[k]=tuple(e.matrix_world@Vector((p[0],p[1],p[2]+off[k])))
    camera((-1.25,-1.1,4.75),52,16,57)
def pic_generations():
    """The four boards at the same scale, bare, from the Gerbers each was ordered from."""
    H=[]
    for n,(w,y0) in dict(msv1=(48.26,-22.86),msv2=(34,-31),msv3=(26,-15.5)).items(): H.append((n,w,y0))
    xs=dict(msv1=-14.6,msv2=-4.8,msv3=4.6,msv4=13.2); az=20
    for n,w,y0 in H: x0=min(p[0] for p in OUTL[n]); slab(n,grp(stand(xs[n],0,0,az,(x0+w/2,y0,-.8))))
    state(13.5); snap(stand(xs['msv4'],0,0,az,(0,0,-.8)),lambda o:o is pcb)
    ANC.update({k:(v,0,-1.0) for k,v in xs.items()}); camera((-.4,0,9.05),0,7,79)
def pic_depth():
    """Three probes in cut-away soil, tips at 7, 5 and 3 cm as in the depth test."""
    zt,hw,dp,bt=0.,17.5,8.,-9.2; fy=.03; n=220; m=50
    V=[];F=[]
    for i in range(n+1):
        for j in range(m+1): x,y=-hw+2*hw*i/n,fy+dp*j/m; V.append((x,y,height(x,y)))
    F=[(i*(m+1)+j,(i+1)*(m+1)+j,(i+1)*(m+1)+j+1,i*(m+1)+j+1) for i in range(n) for j in range(m)]; mesh('top',V,F,'soil')
    for nm,line in(('front',[(-hw+2*hw*i/n,fy) for i in range(n+1)]),('left',[(-hw,fy+dp*j/m) for j in range(m+1)][::-1]),('right',[(hw,fy+dp*j/m) for j in range(m+1)])):
        V=[(x,y,height(x,y)) for x,y in line]+[(x,y,bt) for x,y in line]; q=len(line); mesh(nm,V,[(i+q,i+1+q,i+1,i) for i in range(q-1)],'soilcut',False)
    def ins(R): return float(R.uniform(-hw,hw)),float(R.uniform(fy+.05,dp))
    pebbles(3800,ins,zt)
    for k,(x,d) in enumerate(((-10,7),(0,5),(10,3))):
        closed(1); snap(stand(x,0,-d,0)); ANC.update({f'a{k}':(x+1.45,-.1,0),f'b{k}':(x+1.45,-.1,-d)})
    camera((0,0,2.75),0,10,88)
ALL=dict(system=pic_system,states=pic_states,receiver=pic_receiver,generations=pic_generations,depth=pic_depth)

for o in sc.objects:      # the film's lights sit close to one probe: move them out so a whole row is lit evenly
    if o.type=='LIGHT': k=2.2; o.matrix_world=T(o.matrix_world.translation*(k-1))@o.matrix_world; o.data.energy*=k*k; o.data.size*=k; o.data.size_y*=k
r.resolution_x,r.resolution_y=1660,830; r.resolution_percentage=SCALE; cy.samples=SAMP; card.energy=2000
dull=lambda k: M[k].node_tree.nodes['Principled BSDF'].inputs
for k in('top','bot'): dull(k)['Coat Weight'].default_value=.05; dull(k)['Specular IOR Level'].default_value=.22      # no glare on the blades
dull('panel')['Coat Weight'].default_value=.12; dull('panel')['Coat Roughness'].default_value=.3; dull('panel')['Specular IOR Level'].default_value=.25
for nm in NAMES:
    for o in root.children: o.hide_render=False
    ANC.clear(); sc.view_settings.exposure=.62 if nm in('states','generations') else .34; t0=time.time(); ALL[nm]()
    for o in root.children: o.hide_render=True
    for o in stage: o.hide_render=False
    bpy.context.view_layer.update(); json.dump({k:[round(c,5) for c in w2c(sc,co,Vector(p))] for k,p in ANC.items()},open(os.path.join(OUT,nm+'.json'),'w'))
    r.filepath=os.path.join(OUT,nm+'.png'); bpy.ops.render.render(write_still=True); print(f'{nm} {time.time()-t0:.1f}s',flush=True)
    for o in stage: bpy.data.objects.remove(o,do_unlink=True)
    stage.clear()
