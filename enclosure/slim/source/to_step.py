"""Turn the assembly meshes into real solids (coplanar triangles merged into planar faces) and write one STEP assembly."""
import pickle, numpy as np, trimesh, time
from OCP.gp import gp_Pnt
from OCP.BRepBuilderAPI import BRepBuilderAPI_MakePolygon, BRepBuilderAPI_MakeFace, BRepBuilderAPI_Sewing, BRepBuilderAPI_MakeSolid
from OCP.ShapeUpgrade import ShapeUpgrade_UnifySameDomain
from OCP.ShapeFix import ShapeFix_Solid
from OCP.TopoDS import TopoDS
from OCP.TopAbs import TopAbs_SHELL
from OCP.TopExp import TopExp_Explorer
from OCP.GProp import GProp_GProps
from OCP.BRepGProp import BRepGProp
from OCP.STEPCAFControl import STEPCAFControl_Writer
from OCP.TDocStd import TDocStd_Document
from OCP.TCollection import TCollection_ExtendedString
from OCP.XCAFDoc import XCAFDoc_DocumentTool
from OCP.TDataStd import TDataStd_Name
from OCP.STEPControl import STEPControl_AsIs
from OCP.Interface import Interface_Static
def solid(m):
    m = m.copy(); m.merge_vertices(); sew = BRepBuilderAPI_Sewing(1e-4)
    V = [gp_Pnt(*map(float, v)) for v in m.vertices]
    for a, b, c in m.faces:
        w = BRepBuilderAPI_MakePolygon(V[a], V[b], V[c], True).Wire(); f = BRepBuilderAPI_MakeFace(w, True)
        if f.IsDone(): sew.Add(f.Face())
    sew.Perform(); sh = sew.SewedShape()
    ex = TopExp_Explorer(sh, TopAbs_SHELL); shells = []
    while ex.More(): shells.append(TopoDS.Shell(ex.Current())); ex.Next()
    mk = BRepBuilderAPI_MakeSolid()
    for s in shells: mk.Add(s)
    so = mk.Solid(); fx = ShapeFix_Solid(so); fx.Perform(); so = fx.Solid()
    u = ShapeUpgrade_UnifySameDomain(so, True, True, False); u.SetLinearTolerance(1e-4); u.SetAngularTolerance(1e-4); u.Build()
    return u.Shape()
def vol(s):
    g = GProp_GProps(); BRepGProp.VolumeProperties_s(s, g); return g.Mass()
D = pickle.load(open('/home/claude/od/three.pkl', 'rb'))
br = D['brackets'].split(only_watertight=False)
mags = trimesh.util.concatenate([trimesh.creation.cylinder(radius=3.0, height=3.0, sections=32, transform=trimesh.transformations.translation_matrix(((b.bounds[0][0]+b.bounds[1][0])/2, (b.bounds[0][1]+b.bounds[1][1])/2, b.bounds[1][2] + 1.5))) for b in br])
parts = [('1_Front_frame', D['p1']), ('2_Back_ring', D['p2']), ('3_Board_cover', D['p3'])]
mod = [('Glass', D['glass']), ('LCD_metal_plate', D['lcd']), ('PCB', D['pcb']), ('Brackets', D['brackets']), ('Connectors', D['conn']), ('Flex', D['fpc']), ('USB_SD_shields', D['metal']), ('USB_plugs', D['plugs']), ('Magnets_6x3', mags)]
doc = TDocStd_Document(TCollection_ExtendedString('XmlOcaf')); st = XCAFDoc_DocumentTool.ShapeTool_s(doc.Main())
for nm, m in parts + mod:
    pieces = m.split(only_watertight=False) if nm not in ('1_Front_frame', '2_Back_ring', '3_Board_cover') else [m]
    for i, pc in enumerate(pieces):
        t = time.time(); s = solid(pc); n = nm if len(pieces) == 1 else f'{nm}_{i+1}'
        print(f'{n}: mesh vol {pc.volume:.1f}  solid vol {vol(s):.1f}  ({time.time()-t:.1f}s)', flush=True)
        lab = st.AddShape(s, False); TDataStd_Name.Set_s(lab, TCollection_ExtendedString(n))
Interface_Static.SetCVal_s('write.step.schema', 'AP214')
w = STEPCAFControl_Writer(); w.Transfer(doc, STEPControl_AsIs); print('write', w.Write('/home/claude/od/OpenDeck_assembly.step'))
