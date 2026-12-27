"""Write the print package: per-part 3MF + STEP (print orientation), assembly STEP, test pieces."""
import sys, os, pickle, numpy as np, trimesh
sys.path.insert(0, '/home/claude/od/scripts')
import importlib.util
src = open('/home/claude/od/scripts/to_step.py').read().split("D = pickle.load")[0]
exec(src)                                    # solid(), vol() and the OCP imports
OUT = '/mnt/user-data/outputs/opendeck'; os.makedirs(OUT + '/tests', exist_ok=True)
def write_step(shapes, path):
    doc = TDocStd_Document(TCollection_ExtendedString('XmlOcaf')); st = XCAFDoc_DocumentTool.ShapeTool_s(doc.Main())
    for n, s in shapes:
        lab = st.AddShape(s, False); TDataStd_Name.Set_s(lab, TCollection_ExtendedString(n))
    Interface_Static.SetCVal_s('write.step.schema', 'AP214')
    w = STEPCAFControl_Writer(); w.Transfer(doc, STEPControl_AsIs); w.Write(path)
P = '/home/claude/od/print/'
items = [('opendeck-slim-1-front-frame', P + 'T1_front_frame.stl', ''), ('opendeck-slim-2-back-ring', P + 'T2_back_ring.stl', ''),
         ('opendeck-slim-3-board-cover-magnets', P + 'F3_board_cover.stl', ''), ('opendeck-slim-4-slot-base', P + 'F4_slot_base.stl', ''),
         ('magnet-6mm-fit-test-6.00-to-6.25', '/home/claude/od/final/Test_magnet_holes_6.00-6.25.stl', 'tests/'),
         ('cover-rim-slice-8mm', P + 'T3_cover_rim_slice_8mm.stl', 'tests/'), ('base-slice-20mm', P + 'T4_base_slice_20mm.stl', 'tests/')]
for name, f, sub in items:
    m = trimesh.load(f); m.merge_vertices()
    m.export(f'{OUT}/{sub}{name}.3mf')
    r = trimesh.load(f'{OUT}/{sub}{name}.3mf', force='mesh')
    line = f'{name}: 3mf ok={r.is_watertight and abs(r.volume - m.volume) < 0.01} size {np.round(m.extents, 2).tolist()}'
    if not sub:
        s = solid(m); write_step([(name, s)], f'{OUT}/{name}.step'); line += f'  step vol {vol(s):.1f} vs mesh {m.volume:.1f}'
    print(line, flush=True)
D = pickle.load(open('/home/claude/od/three.pkl', 'rb'))
br = D['brackets'].split(only_watertight=False)
mags = [trimesh.creation.cylinder(radius=3.0, height=2.95, sections=32, transform=trimesh.transformations.translation_matrix(((b.bounds[0][0]+b.bounds[1][0])/2, (b.bounds[0][1]+b.bounds[1][1])/2, b.bounds[1][2] + 1.475))) for b in br]
base = D['base_w'].copy(); base.apply_transform(np.linalg.inv(D['W']))
shapes = []
for nm, m in [('1_Front_frame', D['p1']), ('2_Back_ring', D['p2']), ('3_Board_cover_magnets', D['p3']), ('4_Slot_base', base)]:
    shapes.append((nm, solid(m)))
for nm, m in [('Glass', D['glass']), ('LCD_metal_plate', D['lcd']), ('PCB', D['pcb']), ('Brackets', D['brackets']), ('Connectors', D['conn']), ('Flex', D['fpc']), ('USB_SD_shields', D['metal']), ('USB_plugs', D['plugs'])]:
    for i, pc in enumerate(m.split(only_watertight=False)): shapes.append((f'{nm}_{i+1}', solid(pc)))
for i, m in enumerate(mags): shapes.append((f'Magnet_6x3_{i+1}', solid(m)))
write_step(shapes, f'{OUT}/opendeck-slim-assembly.step'); print('assembly bodies', len(shapes))
# sanity: magnets vs cover, base vs parts
for i, m in enumerate(mags):
    v = m.intersection(D['p3']).volume; assert v < 1e-6, v
for k in ('p1', 'p2', 'p3'):
    iv = base.intersection(D[k]); print('base vs', k, 'overlap', 0 if iv.is_empty else round(iv.volume, 3))
