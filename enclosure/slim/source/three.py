"""3-part slim case (SC coords: x right, y up as seen from the BACK, z = depth from rim front, +z toward the back).
Part 1 shell (glass drops in), Part 2 back ring (screws into shell, presses the LCD metal plate),
Part 3 board cover (sits on part 2, held by 4 magnets on the steel bracket sockets).
Also a dummy of the module from Waveshare's drawing, for the preview. Writes parts into parts.json (world coords)."""
import sys, json, base64, numpy as np, trimesh
from shapely.geometry import Polygon, box as sbox, Point
from shapely import affinity as aff
sys.path.insert(0, '/home/claude/od/scripts')
from load import meshes

def rrect(w, h, r, cx=0, cy=0):
    p = sbox(-w/2, -h/2, w/2, h/2).buffer(-r, join_style=1).buffer(r, join_style=1) if r > 0 else sbox(-w/2, -h/2, w/2, h/2)
    return aff.translate(p, cx, cy)
def prism(poly, z0, z1):
    m = trimesh.creation.extrude_polygon(poly, z1 - z0); m.apply_translation((0, 0, z0)); return m
def taper(poly_a, za, poly_b, zb):
    pa = np.array(poly_a.exterior.coords)[:-1]; pb = np.array(poly_b.exterior.coords)[:-1]
    pts = np.vstack([np.c_[pa, np.full(len(pa), za)], np.c_[pb, np.full(len(pb), zb)]])
    return trimesh.convex.convex_hull(pts)
def boxm(x0, x1, y0, y1, z0, z1):
    b = trimesh.creation.box((x1 - x0, y1 - y0, z1 - z0)); b.apply_translation(((x0+x1)/2, (y0+y1)/2, (z0+z1)/2)); return b
def cyl(x, y, z0, z1, r, n=32):
    c = trimesh.creation.cylinder(radius=r, height=z1 - z0, sections=n); c.apply_translation((x, y, (z0+z1)/2)); return c

# ---- measured / drawing numbers (SC) ----
GW, GH = 192.96, 110.76
GAP = 0.20                    # glass clearance per side (0.4 nozzle, shrink + elephant foot)
PW, PH = GW + 2*GAP, GH + 2*GAP          # glass pocket
GR = 7.5                      # glass corner radius (Waveshare drawing)
RP = GR + GAP                 # pocket corner radius
RO = RP + 1.6                 # outer corner radius (even 1.6 mm rim)
OW, OH = PW + 3.2, PH + 3.2               # outer outline (1.6 walls)
GLASS_F = 0.3                 # glass front (0.3 below the rim)
FOAM = 0.3                    # compressed foam tape between metal plate and ring (0.5 mm tape)
PLATE_B = GLASS_F + 6.7 + FOAM   # where the ring's front face sits -> 7.3
EF = 0.4                      # elephant-foot chamfer on bed-side outer edges
PCB_F, PCB_B = GLASS_F + 11 - 1.6, GLASS_F + 11   # 9.7 .. 11.3 (measured 11 to PCB top)
METAL_B = GLASS_F + 6.7       # metal plate back (measured)
TALL = 8.1
P2_T = 1.6                    # part 2 thickness
P2_B = PLATE_B + P2_T         # 8.9
FLOOR_B = PCB_B + TALL + 1.0 + 2.0   # 22.4
FLOOR_F = FLOOR_B - 2.0
SOCKET_TOP = P2_B   # measured from a side photo: bracket tops are about flush with the ring's back face  # was METAL_B + 1.5    # ASSUMED: top of the threaded inserts (clip ~1.5 mm) -> 8.5, to be measured
SOCKETS = [(63.1, 31.12), (-63.1, 31.12), (63.1, -34.53), (-63.1, -34.53)]
SHELL_SCREWS = [(90.5, 40), (-90.5, 40), (90.5, -40), (-90.5, -33)]   # one moved: ring fits only one way
DX, DY = 1.5, 0.4             # board/plate offset inside the glass (7B drawing + fit test)

# original box outline (box-local -> SC: (-x, y))
sec = meshes[7].section(plane_origin=[0, 0, -4.0], plane_normal=[0, 0, 1])
loops = sorted([Polygon(np.asarray(e)[:, :2]) for e in sec.discrete], key=lambda q: -q.area)
box_out = aff.scale(loops[0], -1, 1, origin=(0, 0)); box_in = aff.scale(loops[1], -1, 1, origin=(0, 0))

# ---- Part 1: shell (prints back face down) ----
p1 = prism(rrect(OW, OH, RO), 0, PLATE_B)   # no chamfer on the seam face: use slicer elephant-foot compensation
p1 = p1.difference(prism(rrect(PW, PH, RP), -1, 1.4))                       # glass pocket
WIN = (PW - 5, PH - 5)
p1 = p1.difference(prism(rrect(*WIN, RP - 2.5), -1, PLATE_B + 1))                 # window (2.5 mm ledge)
LEDGE_B = 3.0
cav = taper(rrect(*WIN, RP - 2.5), LEDGE_B, rrect(PW, PH, RP), LEDGE_B + 2.5).union(prism(rrect(PW, PH, RP), LEDGE_B + 2.5 - 0.01, PLATE_B + 1))
p1 = p1.difference(cav)                                                     # cavity with 45 deg slope under the ledge
for sx, sy in SHELL_SCREWS:
    xa, xb = (86.5, OW/2 - 1.6 + 0.2) if sx > 0 else (-(OW/2 - 1.6 + 0.2), -86.5)
    p1 = p1.union(boxm(xa, xb, sy - 3.5, sy + 3.5, LEDGE_B, PLATE_B)).difference(cyl(sx, sy, PLATE_B - 6, PLATE_B + 1, 1.1))

# ---- Part 2: back ring (prints front face down; presses the metal plate through foam) ----
P2_F = PLATE_B
p2out = prism(rrect(OW, OH, RO), P2_F, P2_B)
cut = box_in.union(sbox(-17, 34, 19, 52.5))                                  # board + touch-panel flex
for sx, sy in SOCKETS:
    cut = cut.union(sbox(sx - 9, sy - 5, sx + 9, sy + 5))                   # bracket clips (+1 mm margin)
cut = aff.translate(cut, DX, DY)
p2 = p2out.difference(prism(cut, P2_F - 1, P2_B + 1))
for sx, sy in SHELL_SCREWS:                                                  # plain holes for pan-head M2.5
    p2 = p2.difference(cyl(sx, sy, P2_F - 1, P2_B + 1, 1.4))

# ---- Part 3: board cover, held by 4 magnets (6x3) on the steel bracket sockets ----
MAG_D, MAG_H = 6.15, 3.0   # 6.15 picked on the printed test strip (holds the magnet by itself)                      # pocket for 6x3 neodymium discs (+0.3 for a 0.4 nozzle)
POST_F = P2_B + 0.5                          # post underside, 0.2 above the cover rim
POCKET = 3.2                         # deep pocket: magnet is glued where it lands on the bracket
POST_R = MAG_D/2 + 1.6
WINS = [sbox(sx - 9, sy - 5, sx + 9, sy + 5) for sx, sy in SOCKETS]   # ring windows over the brackets
FPC = sbox(-17, 34, 19, 52.5)                                          # ring window over the touch flex
EARS = [w.buffer(1.6, join_style=1) for w in WINS]
outline = box_out.union(FPC.buffer(1.6, join_style=1))
for e in EARS: outline = outline.union(e)
outline = outline.buffer(1.0, join_style=1).buffer(-1.0, join_style=1)  # smooth inner corners where ears meet the box
cavity = box_in.union(FPC)
walls = prism(outline, P2_B, FLOOR_B).difference(prism(cavity, P2_B - 1, FLOOR_F))
p3 = walls
p3 = p3.union(boxm(-46.6, -28.2, 25.55, 26.0, P2_B, FLOOR_F + 0.1))        # microSD notch wall 1.0 -> 1.2 mm
for sx, sy in SOCKETS:                                                 # magnet posts, tied to the walls with ribs
    gx, gy = np.sign(sx), np.sign(sy)
    p3 = p3.union(cyl(sx, sy, POST_F, FLOOR_F + 0.2, POST_R, 48))
    p3 = p3.union(boxm(*sorted((sx, sx + gx*14)), sy - POST_R, sy + POST_R, POST_F, FLOOR_F + 0.1))   # post grows into
    p3 = p3.union(boxm(*sorted((sx - gx*POST_R, sx + gx*(POST_R + 3))), *sorted((sy, sy + gy*14)), POST_F, FLOOR_F + 0.1))   # the outer walls
    p3 = p3.union(boxm(*sorted((sx, sx + gx*14)), sy - 0.8, sy + 0.8, POST_F, FLOOR_F + 0.1))
    p3 = p3.union(boxm(sx - 0.8, sx + 0.8, *sorted((sy, sy + gy*14)), POST_F, FLOOR_F + 0.1))
p3 = p3.intersection(prism(outline, P2_B - 1, FLOOR_B + 1))
for w in WINS:                                                         # relief over the brackets (ears never touch them)
    p3 = p3.difference(prism(w, P2_B - 1, POST_F + 0.6))
for sx, sy in SOCKETS:                                                 # ...but the post keeps its full length around the magnet
    p3 = p3.union(cyl(sx, sy, POST_F, POST_F + 1.0, POST_R, 48))
    p3 = p3.difference(cyl(sx, sy, POST_F - 1, POST_F + POCKET, MAG_D/2, 48))
p3 = p3.difference(boxm(-60.5, -56.0, -18.5, 11.4, P2_B - 1, PCB_B + 6.75))  # one wide USB-C slot (no fragile divider)
p3 = p3.difference(boxm(-43, -29, 23.5, 28, P2_B - 1, PCB_B + 4.8))     # microSD slot, open toward part 2
VENT_Y0, VENT_Y1 = -47.35, -32.85   # was -40.8 .. -16.3 (24.5 long): shorter (14.5) and moved to the top edge, clear of the DECK lettering
for i in range(15):                                                    # vents
    sl = Point(39 - 6*i, VENT_Y0 + 1.5).buffer(1.5).union(Point(39 - 6*i, VENT_Y1 - 1.5).buffer(1.5)).convex_hull
    p3 = p3.difference(prism(sl, FLOOR_F - 1, FLOOR_B + 1))

p3.apply_translation((DX, DY, 0))                                          # board-referenced

# ---- module dummy (Waveshare drawing) ----
glass = prism(rrect(GW, GH, GR), GLASS_F, GLASS_F + 1.1)
foam = [boxm(70.5, 82.5, -40, 45, METAL_B, PLATE_B), boxm(-82.5, -70.5, -40, 45, METAL_B, PLATE_B)]
lcd = boxm(-82.86, 82.86, -48.17, 49.43, 1.4, METAL_B)
pcb = boxm(-56.2, 49.7, -47.8, 24.8, PCB_F, PCB_B)
white = [boxm(sx - 7.3, sx + 7.3, sy - 3.8, sy + 3.8, METAL_B, SOCKET_TOP) for sx, sy in SOCKETS]
white += [boxm(44.6, 49.7, y0, y1, PCB_B, PCB_B + TALL) for y0, y1 in [(10, 16.4), (2.4, 8.4), (-7.5, -1.5), (-13.9, -9)]]
white += [boxm(-57, -51.1, 9.7, 20, PCB_B, PCB_B + 6), boxm(39.5, 48, -25, -16.5, PCB_B, PCB_B + 6)]
gold = [cyl(sx, sy, SOCKET_TOP - 0.3, SOCKET_TOP + 0.05, 2.2) for sx, sy in SOCKETS]
orange = [boxm(-14.6, 16.1, 24.5, 51.0, METAL_B, METAL_B + 0.3), boxm(-6, 6, 36, 46, METAL_B + 0.3, METAL_B + 1.8),
          boxm(-12, 14, -10, 18, PCB_B, PCB_B + 0.4)]
metal = [boxm(-56.7, -49.4, yc - 4.45, yc + 4.45, PCB_B, PCB_B + 3.2) for yc in (1.9, -12.4)]
metal += [boxm(-45.3, -29.2, 10.5, 24.5, PCB_B, PCB_B + 1.8), boxm(-54.3, -34.3, -47.8, -21.7, PCB_B, PCB_B + 3.2)]
plugs = []
for yc in (1.9, -12.4):
    plugs.append(boxm(-60.5 - 20, -60.5, yc - 6, yc + 6, PCB_B + 1.6 - 3.1, PCB_B + 1.6 + 3.1))
    c = trimesh.creation.cylinder(radius=2.0, height=34, sections=20)
    c.apply_transform(trimesh.transformations.rotation_matrix(np.pi/2, (0, 1, 0))); c.apply_translation((-80.5 - 17, yc, PCB_B + 1.6))
    plugs.append(c)
cat = trimesh.util.concatenate
for _m in [lcd, pcb] + white + gold + orange + metal + plugs + foam: _m.apply_translation((DX, DY, 0))

# ---- checks ----
for nm, a in (('p1', p1), ('p2', p2), ('p3', p3)):
    print(nm, 'watertight', a.is_watertight, 'vol', round(a.volume), 'bbox', np.round(a.bounds, 1).tolist())
for an, a in (('p1', p1), ('p2', p2), ('p3', p3)):
    for bn, b in (('glass', glass), ('foam', cat(foam)), ('lcd', lcd), ('pcb', pcb), ('white', cat(white)), ('orange', cat(orange)), ('metal', cat(metal)), ('gold', cat(gold)), ('plugs', cat(plugs))):
        i = a.intersection(b); v = 0 if i.is_empty else i.volume
        if v > 0.5: print('  CLASH', an, bn, round(v, 1))
for a, b in (('p1', 'p2'), ('p2', 'p3'), ('p1', 'p3')):
    i = locals()[a].intersection(locals()[b]); print('overlap', a, b, 0 if i.is_empty else round(i.volume, 1))

# ---- to world (slim local = (x, -y, 0.3 - z)), leaning 15 deg on a slot base ----
F = np.eye(4); F[:3, :3] = np.diag([1, -1, -1.0]); F[:3, 3] = (0, 0, 0.3)
LEAN = np.radians(15.0); c_, s_ = np.cos(LEAN), np.sin(LEAN)
R = np.array([[1, 0, 0], [0, c_, s_], [0, -s_, c_]])
nb = R @ np.array([0, 0, -1.0]); up = R @ np.array([0, 1.0, 0]); nb2, up2 = np.array([nb[2], nb[1]]), np.array([up[2], up[1]])
wp = lambda p: (lambda q: np.array([q[2], q[1]]))(R @ np.array(p))
fb = wp((0, -OH/2, 0.3)); bb = wp((0, -OH/2, 0.3 - P2_B))
y0 = min(fb[1], bb[1]) - 4.0
al = lambda p, d: p + up2 * d
rear = bb[0] - 80
fb2, bb2 = fb - nb2 * 0.2, bb + nb2 * 0.2
prof = [(fb[0] + 10, y0), (rear, y0), (rear, y0 + 5), (rear + 8, y0 + 8), tuple(al(bb, 6) + nb2 * 7 + np.array([0, -1.5])),
        tuple(al(bb2, 6)), tuple(bb2), tuple(fb2), tuple(al(fb2, 5)), tuple(al(fb, 5) - nb2 * 4), (fb[0] + 10, y0 + 3)]
poly = Polygon([(-z, y) for z, y in prof]).buffer(-1.0, join_style=1).buffer(1.0, join_style=1)
base = trimesh.creation.extrude_polygon(poly, 192.0)
Mb = np.eye(4); Mb[:3, :3] = [[0, 0, 1], [0, 1, 0], [-1, 0, 0]]; Mb[:3, 3] = (-96, 0, 0)
base.apply_transform(Mb); base.apply_translation((0, -y0, 0))
W = np.eye(4); W[:3, :3] = R; W[:3, 3] = (0, -y0, 0)
def world(m):
    g = m.copy(); g.apply_transform(W @ F); return g
hood_cut = prism(aff.translate(FPC.buffer(2.6, join_style=1), DX, DY), P2_B - 0.5, FLOOR_B + 30)   # notch in the base's rear wall for the flex hood
base = base.difference(world(hood_cut))
out = {'t_p1': world(p1), 't_p2': world(p2), 't_p3': world(p3), 't_base': base,
       't_lcd': world(lcd), 't_pcb': world(pcb), 't_white': world(cat(white)), 't_gold': world(cat(gold)),
       't_orange': world(cat(orange)), 't_metal': world(cat(metal)), 't_plugs': world(cat(plugs))}
for k in ('t_p2', 't_p3', 't_base'):
    i = out[k].intersection(out['t_base']) if k != 't_base' else None
    if i is not None: print('base overlap', k, 0 if i.is_empty else round(i.volume, 1))
gl = [((W @ F) @ np.r_[p, 1])[:3].tolist() for p in ((-GW/2, -GH/2, GLASS_F - 0.02), (GW/2, -GH/2, GLASS_F - 0.02), (-GW/2, GH/2, GLASS_F - 0.02), (GW/2, GH/2, GLASS_F - 0.02))]
d = json.load(open('/home/claude/od/parts.json'))
for k, g in out.items():
    d['parts'][k] = {'v': base64.b64encode(g.vertices.astype(np.float32).tobytes()).decode(),
                     'f': base64.b64encode(g.faces.astype(np.uint32).tobytes()).decode()}
d['meta']['three'] = {'glass': gl, 'fwd': (R @ np.array([0, 0, 1.0])).tolist(), 'depth': FLOOR_B, 'edge': P2_B}
json.dump(d, open('/home/claude/od/parts.json', 'w'))
import pickle; pickle.dump({'p1': p1, 'p2': p2, 'p3': p3, 'glass': glass, 'lcd': lcd, 'pcb': pcb, 'brackets': cat(white[:4]), 'conn': cat(white[4:]), 'fpc': cat(orange), 'metal': cat(metal), 'plugs': cat(plugs), 'foam': cat(foam), 'base_w': base, 'W': W @ F}, open('/home/claude/od/three.pkl', 'wb'))
print('glass corners', np.round(gl, 1).tolist())

# ---- print files (print orientation, origin-centred, Z up) ----
import os
os.makedirs('/home/claude/od/print', exist_ok=True)
def orient(m, flip, z0):
    g = m.copy()
    if flip:   # surface at SC z = z0 goes on the bed, part grows toward smaller SC z
        g.apply_transform(np.diag([1, -1, -1, 1.0])); g.apply_translation((0, 0, z0))
    else:
        g.apply_translation((0, 0, -z0))
    b = g.bounds; g.apply_translation((-(b[0][0]+b[1][0])/2, -(b[0][1]+b[1][1])/2, -b[0][2])); return g
p3slice = p3.intersection(boxm(-200, 200, -200, 200, P2_B - 0.1, P2_B + 8.0))
base_local = base.copy(); _T = np.eye(4); _T[:3, 3] = (0, -y0, 0)
base_local.apply_transform(np.linalg.inv(_T @ Mb))               # back to profile frame (x=-z_world, y, z along width)
bslice = base_local.intersection(boxm(-500, 500, -500, 500, 140, 160))   # away from the hood notch
files = {
  'T1_front_frame.stl': orient(p1, True, PLATE_B),
  'T2_back_ring.stl': orient(p2, False, P2_F),
  'T3_cover_rim_slice_8mm.stl': orient(p3slice, True, P2_B + 8.0),   # cut face on the bed, rim up (like the real cover)
  'T4_base_slice_20mm.stl': bslice,
  'F3_board_cover.stl': orient(p3, True, FLOOR_B),
  'F4_slot_base.stl': base_local,
}
for k, g in files.items():
    if k.startswith('T4') or k.startswith('F4'):   # stand the base profile up: profile plane -> XZ, length along Y
        g = g.copy(); b = g.bounds
        g.apply_translation(-(b[0] + b[1]) / 2)
        g.apply_transform(trimesh.transformations.rotation_matrix(np.pi/2, (1, 0, 0)))
        g.apply_translation((0, 0, -g.bounds[0][2]))
    g.export('/home/claude/od/print/' + k)
    print(k, 'watertight', g.is_watertight, 'size', np.round(g.extents, 1).tolist(), 'vol cm3', round(g.volume/1000, 1))

# ---- transforms SC/world -> print coords (for the colour artwork) ----
def orient_matrix(m, flip, z0):
    A = np.eye(4)
    if flip: A[:3, :3] = np.diag([1, -1, -1.0]); A[2, 3] = z0
    else: A[2, 3] = -z0
    g = m.copy(); g.apply_transform(A); b = g.bounds
    B = np.eye(4); B[:3, 3] = (-(b[0][0]+b[1][0])/2, -(b[0][1]+b[1][1])/2, -b[0][2]); return B @ A
_b = base_local.bounds; _C1 = np.eye(4); _C1[:3, 3] = -(_b[0] + _b[1]) / 2
_R = trimesh.transformations.rotation_matrix(np.pi/2, (1, 0, 0))
_g = base_local.copy(); _g.apply_transform(_R @ _C1); _C2 = np.eye(4); _C2[2, 3] = -_g.bounds[0][2]
XF = {'p1': orient_matrix(p1, True, PLATE_B), 'p2': orient_matrix(p2, False, P2_F), 'p3': orient_matrix(p3, True, FLOOR_B),
      'base_from_world': _C2 @ _R @ _C1 @ np.linalg.inv(_T @ Mb), 'world_from_sc': W @ F}
pickle.dump(XF, open('/home/claude/od/xf.pkl', 'wb'))
for k, f in (('p2', 'T2_back_ring.stl'), ('p3', 'F3_board_cover.stl')):
    g = {'p2': p2, 'p3': p3}[k].copy(); g.apply_transform(XF[k]); r = trimesh.load('/home/claude/od/print/' + f)
    print('xf check', k, np.abs(g.bounds - r.bounds).max().round(6))
g = base.copy(); g.apply_transform(XF['base_from_world']); print('xf check base', np.abs(g.bounds - trimesh.load('/home/claude/od/print/F4_slot_base.stl').bounds).max().round(6))
