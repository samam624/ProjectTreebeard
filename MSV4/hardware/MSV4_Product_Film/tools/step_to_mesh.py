# STEP -> npz: one entry per solid, triangles with a per-triangle colour index.
import sys, json, numpy as np
from OCP.STEPCAFControl import STEPCAFControl_Reader
from OCP.TDocStd import TDocStd_Document
from OCP.TCollection import TCollection_ExtendedString
from OCP.XCAFDoc import XCAFDoc_DocumentTool, XCAFDoc_ColorType as CT, XCAFDoc_ShapeTool
from OCP.collections import Sequence_TDF_Label
from OCP.Quantity import Quantity_Color
from OCP.TopExp import TopExp_Explorer
from OCP.TopAbs import TopAbs_SOLID, TopAbs_FACE, TopAbs_REVERSED
from OCP.TopoDS import TopoDS
from OCP.TopLoc import TopLoc_Location
from OCP.BRep import BRep_Tool
from OCP.BRepMesh import BRepMesh_IncrementalMesh
from OCP.TDataStd import TDataStd_Name
src,dst,defl=sys.argv[1],sys.argv[2],float(sys.argv[3])
doc=TDocStd_Document(TCollection_ExtendedString("x"))
r=STEPCAFControl_Reader(); r.SetColorMode(True); r.SetNameMode(True); r.ReadFile(src); r.Transfer(doc)
st=XCAFDoc_DocumentTool.ShapeTool_s(doc.Main()); ct=XCAFDoc_DocumentTool.ColorTool_s(doc.Main())
seq=Sequence_TDF_Label(); st.GetFreeShapes(seq)
def col(s):
    c=Quantity_Color()
    for t in (CT.XCAFDoc_ColorSurf,CT.XCAFDoc_ColorGen):
        if ct.GetColor(s,t,c): return (round(c.Red(),3),round(c.Green(),3),round(c.Blue(),3))
def name(l):
    n=TDataStd_Name()
    try:
        return n.Get().ToExtString() if l.FindAttribute(TDataStd_Name.GetID_s(),n) else ''
    except Exception as e: return ''
out={}; meta=[]; k=0
for i in range(1,seq.Length()+1):
    L=seq.Value(i); s=st.GetShape_s(L); nm=name(L); fc=col(s)
    BRepMesh_IncrementalMesh(s,defl,False,0.25,True)
    e=TopExp_Explorer(s,TopAbs_SOLID)
    while e.More():
        sol=e.Current(); sc=col(sol) or fc; V=[];T=[];C=[];pal=[];nv=0
        f=TopExp_Explorer(sol,TopAbs_FACE)
        while f.More():
            F=TopoDS.Face_s(f.Current()) if hasattr(TopoDS,'Face_s') else TopoDS.Face(f.Current())
            c=col(F) or sc or (.5,.5,.5)
            if c not in pal: pal.append(c)
            loc=TopLoc_Location(); tri=BRep_Tool.Triangulation_s(F,loc)
            if tri is not None:
                tr=loc.Transformation()
                for a in range(1,tri.NbNodes()+1):
                    p=tri.Node(a).Transformed(tr); V.append((p.X(),p.Y(),p.Z()))
                rev=F.Orientation()==TopAbs_REVERSED
                for a in range(1,tri.NbTriangles()+1):
                    x=tri.Triangle(a); q=[x.Value(1),x.Value(2),x.Value(3)]
                    if rev: q=[q[0],q[2],q[1]]
                    T.append([nv+z-1 for z in q]); C.append(pal.index(c))
                nv=len(V)
            f.Next()
        V=np.array(V,np.float32); out[f'v{k}']=V; out[f't{k}']=np.array(T,np.int32); out[f'c{k}']=np.array(C,np.int32)
        mn,mx=V.min(0),V.max(0)
        meta.append(dict(id=k,shape=i,name=nm,pal=pal,min=[round(float(x),2) for x in mn],dim=[round(float(x),2) for x in mx-mn],tris=len(T)))
        k+=1; e.Next()
np.savez(dst+'.npz',**out); json.dump(meta,open(dst+'.json','w'))
for m in meta: print(m['id'],m['shape'],m['name'][:34],'min',m['min'],'dim',m['dim'],'t',m['tris'],m['pal'][:4])
