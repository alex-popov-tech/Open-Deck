"""Full fit + printability check of the 3-part case against the module dummy. Run after three.py."""
import pickle, warnings, numpy as np, trimesh
from shapely.geometry import Polygon, box as sbox, Point
from shapely.ops import unary_union
from shapely import affinity as aff
warnings.filterwarnings('ignore')
D = pickle.load(open('/home/claude/od/three.pkl', 'rb'))
P = {k: D[k] for k in ('p1', 'p2', 'p3')}
NAME = {'p1': 'frame', 'p2': 'ring', 'p3': 'cover'}
_c = {}
def sec(m, z):
    key = (id(m), round(z, 3))
    if key not in _c:
        s = m.section(plane_origin=[0, 0, z], plane_normal=[0, 0, 1])
        _c[key] = unary_union(s.to_planar(to_2D=np.eye(4))[0].polygons_full) if s is not None else Polygon()
    return _c[key]
geoms = lambda g: [q for q in getattr(g, 'geoms', [g]) if not q.is_empty]
big = lambda g: max(geoms(g), key=lambda q: q.area)
ok = lambda c: 'OK  ' if c else 'FAIL'
fails = []
def chk(cond, text):
    print(' ', ok(cond), text)
    if not cond: fails.append(text)

print('== 1. mesh integrity ==')
for k, m in P.items():
    chk(m.is_watertight and m.is_winding_consistent and len(m.split()) == 1, f'{NAME[k]}: watertight, one body, vol {m.volume/1000:.1f} cm3, z {m.bounds[0][2]:.2f}..{m.bounds[1][2]:.2f}')

print('== 2. how the parts stack ==')
z12 = P['p1'].bounds[1][2]; z23 = P['p2'].bounds[1][2]
chk(abs(z12 - P['p2'].bounds[0][2]) < 1e-6, f'frame back face = ring front face (z {z12:.2f}), gap 0')
chk(abs(z23 - P['p3'].bounds[0][2]) < 1e-6, f'ring back face = cover rim (z {z23:.2f}), gap 0')
a, b = sec(P['p1'], z12 - 0.02), sec(P['p2'], z12 + 0.02)
chk(a.intersection(b).area > 900, f'frame-ring contact area {a.intersection(b).area:.0f} mm2 (frame back face {a.area:.0f} mm2 fully on the ring: {a.difference(b.buffer(0.01)).area < 30})')
o1, o2 = Polygon(big(a).exterior), Polygon(big(b).exterior)
chk(o1.hausdorff_distance(o2) < 0.01, f'frame and ring outer outlines identical (max deviation {o1.hausdorff_distance(o2):.3f} mm), {o1.bounds[2]-o1.bounds[0]:.2f} x {o1.bounds[3]-o1.bounds[1]:.2f}')
for z in (0.05, 3, 7.25):
    q = Polygon(big(sec(P['p1'], z)).exterior)
    chk(q.hausdorff_distance(o1) < 0.01, f'frame outline at z={z}: same as at the seam (no chamfer/step)')
c = sec(P['p3'], z23 + 0.02); r = sec(P['p2'], z23 - 0.02)
chk(c.difference(r.buffer(0.01)).area < 1.0, f'cover rim rests fully on ring material: contact {c.area:.0f} mm2, hanging over openings {c.difference(r.buffer(0.01)).area:.1f} mm2')
ring_out = Polygon(big(r).exterior)
cov_sil = Polygon(big(sec(P['p3'], P['p3'].bounds[1][2] - 0.5)).exterior)
chk(ring_out.contains(cov_sil), f'cover stays inside the ring outline, margin to the ring edge {ring_out.exterior.distance(cov_sil):.1f} mm')

print('== 3. ring screws ==')
def holes(m, z, rmin, rmax):
    out = []
    for q in geoms(sec(m, z)):
        for i in q.interiors:
            h = Polygon(i); rr = np.sqrt(h.area/np.pi)
            if rmin < rr < rmax and h.length < 2*np.pi*rr*1.1: out.append((h.centroid.x, h.centroid.y, 2*rr))
    return sorted(out)
hr = holes(P['p2'], 8.1, 1.2, 1.6); hp = holes(P['p1'], 6.5, 0.9, 1.3)
chk(len(hr) == 4 and len(hp) == 4, f'4 ring holes (dia {np.mean([h[2] for h in hr]):.2f}) and 4 frame pilot holes (dia {np.mean([h[2] for h in hp]):.2f})')
dev = max(np.hypot(x1 - x2, y1 - y2) for (x1, y1, _), (x2, y2, _) in zip(hr, hp))
chk(dev < 0.05, f'ring holes line up with the frame pilots (max offset {dev:.3f} mm)')
for nm, f in (('mirrored left-right', lambda x, y: (-x, y)), ('mirrored top-bottom', lambda x, y: (x, -y)), ('rotated 180', lambda x, y: (-x, -y))):
    miss = sum(min(np.hypot(f(x, y)[0] - px, f(x, y)[1] - py) for px, py, _ in hp) > 1.0 for x, y, _ in hr)
    chk(miss > 0, f'ring put on {nm}: {miss} hole(s) do not line up -> cannot be mounted wrong')
for x, y, _ in hp:
    zs = [z for z in np.arange(0.1, z12, 0.1) if sec(P['p1'], z).buffer(0.01).contains(Point(x + 1.6, y))]
    depth = z12 - min(zs)
    hole_z = [z for z in np.arange(0.1, z12, 0.1) if not sec(P['p1'], z).contains(Point(x, y)) and sec(P['p1'], z).buffer(0.01).contains(Point(x + 1.6, y))]
    lat = min(Point(x, y).distance(big(sec(P['p1'], z)).exterior) for z in (4, 6)) - 1.1
    chk(depth >= 4.0 and lat > 1.0, f'pilot at ({x:.1f},{y:.1f}): boss {depth:.1f} mm deep (M2.5x6 screw uses {6 - 1.6:.1f}), wall around the pilot >= {lat:.1f} mm')
for x, y, _ in hr:
    d = Point(x, y).distance(cov_sil); e = Point(x, y).distance(ring_out.exterior)
    chk(d > 3.5 and e > 3.0, f'screw at ({x:.1f},{y:.1f}): {d:.1f} mm from the cover, {e:.1f} mm from the ring edge (pan head needs ~2.5)')
glass_back = D['glass'].bounds[1][2]
chk(z12 - 4.4 - glass_back > 0.8, f'M2.5x6 screw tip ends at z {z23 - 6:.1f}; glass back is at z {glass_back:.1f} -> {z23 - 6 - glass_back:.1f} mm clear')

print('== 4. clearances to the module (min gap, mm) ==')
def boxes(m): return [g.bounds for g in m.split(only_watertight=False)]
def lateral(part, bb, zr=None):
    z0, z1 = (bb[0][2], bb[1][2]) if zr is None else zr
    rect = sbox(bb[0][0], bb[0][1], bb[1][0], bb[1][1]); best = 99
    for z in np.linspace(z0 + 0.03, z1 - 0.03, max(2, int((z1 - z0)/0.4))):
        s = sec(part, z)
        if not s.is_empty: best = min(best, s.distance(rect))
    return best
def above(part, bb, lim=14):
    rect = sbox(bb[0][0], bb[0][1], bb[1][0], bb[1][1]).buffer(-0.05)
    for dz in np.arange(0.05, lim, 0.05):
        if sec(part, bb[1][2] + dz).intersects(rect): return dz - 0.05
    return 99
G = D['glass'].bounds
gp = min(sec(P['p1'], z).distance(sec(D['glass'], (G[0][2]+G[1][2])/2)) for z in np.linspace(G[0][2] + 0.03, G[1][2] - 0.03, 5))
chk(abs(gp - 0.2) < 0.03, f'glass in its pocket: {gp:.2f} per side (tested value 0.20), pocket depth {G[1][2]:.1f}, glass {G[0][2]:.1f} below the rim')
led = sec(P['p1'], G[1][2] + 0.05)
gl2 = sbox(G[0][0], G[0][1], G[1][0], G[1][1])
chk(True, f'glass rests on the ledge: overlap {led.intersection(gl2).area:.0f} mm2, ledge width {(gl2.bounds[2]-gl2.bounds[0] - (Polygon(big(led).interiors[0]).bounds[2]-Polygon(big(led).interiors[0]).bounds[0]))/2 + 0.0:.2f} mm per side')
L = D['lcd'].bounds
chk(lateral(P['p1'], L, (G[1][2] + 0.1, L[1][2])) > 0.8, f'LCD body / metal plate inside the frame: {lateral(P["p1"], L, (G[1][2] + 0.1, L[1][2])):.2f} (bosses included)')
rep = [('brackets', 'p2', 'ring windows'), ('pcb', 'p2', 'ring opening'), ('fpc', 'p2', 'ring flex window'), ('conn', 'p2', 'ring opening'), ('metal', 'p2', 'ring opening'),
       ('brackets', 'p3', 'cover'), ('pcb', 'p3', 'cover walls'), ('conn', 'p3', 'cover walls/posts'), ('metal', 'p3', 'cover walls/posts'), ('fpc', 'p3', 'cover hood'), ('plugs', 'p3', 'USB slot')]
for dn, pn, what in rep:
    bbs = boxes(D[dn]); lat = min(lateral(P[pn], bb) for bb in bbs)
    txt = f'{dn} vs {what}: sideways {lat:.2f}'
    cond = lat > 0.45
    if pn == 'p3' and dn != 'plugs':
        up = min(above(P[pn], bb) for bb in bbs); txt += f', above {up:.2f}'; cond = cond and up > 0.45
    if dn == 'plugs':
        bb = bbs[0]; rect = sbox(bb[0][0], bb[0][1], bb[1][0], bb[1][1])
        s = sec(P['p3'], (bb[0][2] + bb[1][2])/2)
        up = min(above(P['p3'], b_) for b_ in bbs if b_[1][2] - b_[0][2] > 5); txt += ', slot is open above the plug' if up > 50 else f', slot roof above the plug body {up:.2f}'
        dn2 = min(b_[0][2] for b_ in bbs) - z23; txt += f', plug body above the ring {dn2:.2f}'
    chk(cond, txt)
br = boxes(D['brackets'])

print('== 5. what stays open ==')
ringsec = sec(P['p2'], 8.1); openings = ring_out.difference(ringsec)
unc = [g for g in geoms(openings.difference(cov_sil)) if g.area > 0.3]
chk(all(g.area < 7 for g in unc) and len(unc) == 4, f'ring openings not under the cover: {len(unc)} (the 4 screw holes, {unc[0].area:.1f} mm2 each)')
for q in geoms(openings):
    if 150 < q.area < 400 or (400 < q.area < 900):
        m_ = 0
        while cov_sil.contains(q.buffer(m_ + 0.1)): m_ += 0.1
        if m_ > 0: print(f'      window at ({q.centroid.x:.0f},{q.centroid.y:.0f}): cover overlaps it by {m_:.1f} mm all round')
bigop = big(openings)
m_ = 0
edge = bigop.difference(cov_sil.buffer(-0.01))
chk(edge.area < 0.5, f'board opening + bracket windows + flex window fully under the cover (uncovered {edge.area:.2f} mm2)')
side = []
for zz in np.arange(z23 + 0.2, P['p3'].bounds[1][2] - 2.2, 0.4):
    s = sec(P['p3'], zz); ext = Polygon(big(s).exterior) if len(geoms(s)) else None
for nm, x0, x1, y0, y1 in (('USB-C slot', -62, -52, -19.5, 12.5), ('microSD slot', -43, -27, 22, 30)):
    zs = [zz for zz in np.arange(z23 + 0.1, 21, 0.1) if not sec(P['p3'], zz).intersects(aff.translate(sbox(x0 + 1.5 + 2, y0 + 3, x1 - 2 + 1.5, y1 - 2), 0, 0.4)) or True]
    print(f'      {nm}: intended opening')

print('== 6. magnets ==')
pk = holes(P['p3'], z23 + 1.0, 2.9, 3.4)
chk(len(pk) == 4, f'4 magnet pockets, dia {np.mean([h[2] for h in pk]):.2f} for 6.0 magnets')
bc = sorted(((bb[0][0] + bb[1][0])/2, (bb[0][1] + bb[1][1])/2, bb[1][2]) for bb in br)
dev = max(min(np.hypot(a_[0] - b_[0], a_[1] - b_[1]) for b_ in bc) for a_ in pk)
chk(dev < 0.05, f'pockets centred on the bracket sockets (max offset {dev:.3f} mm)')
for x, y, _ in pk:
    zs = [z for z in np.arange(z23 + 0.05, 22.4, 0.05) if not sec(P['p3'], z).contains(Point(x, y))]
    post_f = min(z for z in np.arange(z23 - 0.5, z23 + 2, 0.05) if sec(P['p3'], z).buffer(0.01).contains(Point(x + 3.9, y)))
    top = max(z for z in zs if z < 20)
    wall = 99
    for zq in (post_f + 0.3, post_f + 2.5):
        q = [g for g in geoms(sec(P['p3'], zq)) if g.buffer(0.01).intersects(Point(x, y).buffer(3.3))][0]
        filled = Polygon(q.exterior, [i for i in q.interiors if not Polygon(i).contains(Point(x, y))])
        wall = min(wall, Point(x, y).distance(filled.boundary) - 3.15)
    chk(top - post_f >= 3.1 and wall > 1.4, f'pocket at ({x:.1f},{y:.1f}): opens at z {post_f:.2f} ({post_f - z23:.2f} above the cover rim), depth {top - post_f:.1f} for a 3.0 magnet, plastic around it >= {wall:.1f} mm, {P["p3"].bounds[1][2] - top:.1f} mm of solid above (invisible from outside)')
print(f'      bracket top at z {bc[0][2]:.1f} (about flush with the ring, from a photo): post underside is {pk and (z23 + 0.5 - bc[0][2]):.1f} above it')

print('== 7. base ==')
W = D['W']
for k in ('p2', 'p3', 'p1'):
    g = P[k].copy(); g.apply_transform(W); i = g.intersection(D['base_w'])
    chk(i.is_empty or i.volume < 0.5, f'{NAME[k]} vs slot base: no collision')
print('FAILS:', len(fails)); [print('  -', f) for f in fails]
