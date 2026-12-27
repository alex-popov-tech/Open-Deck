"""Split the printed parts into colour bodies by the 'A · TAG' artwork and write multi-part 3MFs + preview meshes."""
import sys, os, pickle, json, base64, zipfile, warnings
sys.path.insert(0, '/home/claude/od/scripts')
import numpy as np, trimesh, manifold3d as m3
from shapely import wkb, affinity as aff
from shapely.geometry import Polygon, box
from shapely.geometry.polygon import orient
from shapely.ops import unary_union
import artlib
warnings.filterwarnings('ignore')
ART = '/mnt/user-data/uploads/Open-Deck/enclosure/slim/design-tag/'
OD = '/home/claude/od/'
NAMES = {'#ff2e88': 'pink', '#39ff6a': 'green', '#ffffff': 'white', '#ffd21a': 'yellow', '#19c6ff': 'cyan', 'base': 'black'}
BLACK = '#101010'
TEXT_SHIFT = 5.0          # cover: DECK lettering + its drips move 5 mm toward the hood (down when the case stands)
DEPTH = 1.0               # colour depth on the cover floor and on the base, mm
MIN_W = 0.5               # colour features narrower than this are dropped (go back to black)

def man(t): return m3.Manifold(m3.Mesh(np.asarray(t.vertices, np.float32), np.asarray(t.faces, np.uint32)))
def tri(m):
    me = m.to_mesh(); t = trimesh.Trimesh(np.asarray(me.vert_properties)[:, :3], np.asarray(me.tri_verts), process=False); return t
def cross(g):
    cs = []
    for q in artlib._polys(g):
        q = orient(q, 1.0)                                   # exterior CCW, holes CW (Positive fill rule)
        cs.append(np.asarray(q.exterior.coords)[:-1])
        for i in q.interiors: cs.append(np.asarray(i.coords)[:-1])
    return m3.CrossSection(cs)
def prism(g, z0, z1): return m3.Manifold.extrude(cross(g), z1 - z0).translate((0, 0, z0))
def sec(t, z):
    s = t.section(plane_origin=[0, 0, z], plane_normal=[0, 0, 1]); return unary_union(s.to_planar(to_2D=np.eye(4))[0].polygons_full)
def bbox(lo, hi): return m3.Manifold.cube(tuple(np.subtract(hi, lo))).translate(tuple(lo))
flipy = lambda g: aff.scale(g, 1, -1, origin=(0, 0))       # SVG (x, y) -> 3MF (x, -y)

def finalize2d(reg, foot, keep=None):
    """Clip to the part, drop thin colour features, keep colours disjoint, and hand thin black slivers to the colour next to them."""
    cols = list(reg); g = {c: artlib.tidy(reg[c].intersection(foot), MIN_W) for c in cols}
    for i, c in enumerate(cols):                         # later paint wins where tidy made neighbours overlap by a hair
        for d in cols[i + 1:]: g[c] = g[c].difference(g[d])
        g[c] = artlib.clean(g[c])
    if keep is not None:                                 # splat pieces cut by the part's edges or holes: same rules again, scraps dropped
        for c in cols:
            out = []
            for q in artlib._polys(g[c]):
                if q.intersects(keep): out.append(q)
                elif q.area >= 2.0 and not artlib.opening(q, 0.4).is_empty: out.append(q)      # keep as drawn; only scraps left by the part's edges go
            g[c] = unary_union(out or [Polygon()])
    black = artlib.clean(foot.difference(unary_union(list(g.values()))))
    thin = artlib.clean(black.difference(black.buffer(-MIN_W / 2, join_style=1).buffer(MIN_W / 2 + 0.01, join_style=1)))
    moved = 0
    for q in artlib._polys(thin):
        if q.area < 1e-4: continue
        best = max(cols, key=lambda c: q.buffer(0.06).intersection(g[c]).area)
        if q.buffer(0.06).intersection(g[best]).area > 0:
            g[best] = artlib.clean(g[best].union(q.buffer(0.01)).intersection(foot)); moved += 1
    for i, c in enumerate(cols):
        for d in cols[i + 1:]: g[c] = artlib.clean(g[c].difference(g[d]))
    g = {c: unary_union([q for q in artlib._polys(v) if q.area >= 0.6] or [Polygon()]) for c, v in g.items()}   # specks under 0.6 mm2 stay black
    return {c: v for c, v in g.items() if not v.is_empty}, moved

def regions(name, shift=None):
    items, vb = artlib.parse(ART + name + '-art.svg')
    for idx, d in (shift or []): items = [(c, aff.translate(g, *d) if i in idx else g) for i, (c, g) in enumerate(items)]
    sp = artlib.splat_indices(artlib.parse.meta); orig = list(items)
    if sp:                                              # splats: no tiny drops, no sharp spikes, no thin necks
        cols = []
        for i in sorted(sp):
            if items[i][0] not in cols: cols.append(items[i][0])
        soft = [(c, artlib.soften(unary_union([items[i][1] for i in sp if items[i][0] == c]))) for c in cols]
        first = min(sp); items = [it for i, it in enumerate(items) if i < first and i not in sp] + soft + [it for i, it in enumerate(items) if i > first and i not in sp]
    regions.keep = unary_union([g for i, (c, g) in enumerate(orig) if i not in sp] or [Polygon()]).buffer(0.05)   # lettering, drips, bands
    return artlib.exclusive(items)

parts = {}      # part -> (trimesh in print coords, {colour: Manifold})
# ---------------- cover: art on the floor (bed face), DEPTH deep ----------------
cover = trimesh.load(OD + 'print/F3_board_cover.stl'); cover.merge_vertices(); cm = man(cover)
floor = sec(cover, 0.5)
TAG_SHIFT = (-4.5, -6.5)  # pink splat + green OD tag: up 6.5 mm and 4.5 mm toward the side edge, so the tag is on the floor and not in the corner cut-out
reg = regions('cover', shift=[((40, 41, 42, 43, 44, 45), (0, TEXT_SHIFT)), (tuple(range(11, 26)) + (46,), TAG_SHIFT)])
flat, moved = finalize2d({c: flipy(g) for c, g in reg.items()}, floor, flipy(regions.keep)); print('cover: thin black slivers merged into colours:', moved)
bodies = {col: prism(g, -1, DEPTH) ^ cm for col, g in flat.items()}
parts['cover'] = (cover, bodies, flat, floor)
_items, _ = artlib.parse(ART + 'cover-art.svg'); _tag = flipy(aff.translate(_items[46][1], *TAG_SHIFT))
print('OD tag: area %.1f mm2, on the floor %.1f mm2, kept as green after clean-up %.1f mm2, distance to the floor edge %.2f mm' % (_tag.area, _tag.intersection(floor).area, _tag.intersection(flat['#39ff6a']).area, _tag.distance(Polygon(max(artlib._polys(floor), key=lambda q: q.area).exterior).exterior)))
# ---------------- ring: colour through the whole 1.6 mm ----------------
ring = trimesh.load(OD + 'print/T2_back_ring.stl'); ring.merge_vertices(); rm = man(ring); rfoot = sec(ring, 0.8)
reg = regions('ring')
flat, moved = finalize2d({c: flipy(g) for c, g in reg.items()}, rfoot, flipy(regions.keep)); print('ring: thin black slivers merged into colours:', moved)
bodies = {col: prism(g, -1, 3) ^ rm for col, g in flat.items()}
parts['ring'] = (ring, bodies, flat, rfoot)
# ---------------- base: front lip (projected along +x) and up-facing tops ----------------
base = trimesh.load(OD + 'print/F4_slot_base.stl'); base.merge_vertices(); bm = man(base)
skin_front = (bm - bm.translate((1.3, 0, 0))) ^ bbox((-60, -100, -1), (-40.5, 100, 20))        # 1.3 mm along x = 1.0 mm normal to the 39 deg slope
skin_top = (bm - bm.translate((0, 0, -DEPTH))) ^ bbox((-41.5, -100, 4.3), (60, 100, 20))
import lettering
_it, _ = artlib.parse(ART + 'base-front-art.svg'); assert artlib.parse.meta[0][1] == 'drips' and artlib.parse.meta[2][1] == 'text'
regf = {_it[0][0]: _it[0][1]}                                                                   # the pink drip band as drawn; the font OPEN DECK (and its outline) is not used
_let, _sh, _sc = lettering.base_lip(aff.scale(_it[0][1], 1, -1, origin=(0, 0)))                 # hand-drawn throw-up OPEN DECK, like the cover's DECK (front view: x right, z up)
LETTER_PARTS = {'letters': aff.scale(_let, 1, -1, origin=(0, 0)), 'shadow': aff.scale(_sh, 1, -1, origin=(0, 0))}   # back to SVG coords, own parts in the file
regf.update(LETTER_PARTS)
print('base lettering: scale %.2f, letters %.1f mm2, shadow %.1f mm2, clear of the pink band by %.2f mm' % (_sc, _let.area, _sh.area, min(_let.distance(aff.scale(_it[0][1], 1, -1, origin=(0, 0))), _sh.distance(aff.scale(_it[0][1], 1, -1, origin=(0, 0))))))
ROT = np.array([[0, 0, 1, -70.0], [1, 0, 0, 0], [0, 1, 0, 0]])                                  # (u, v, w) -> (x = w - 70, y = u, z = v)
bodies = {}; flatf = {}
for col, g in regf.items():
    g = aff.scale(g, -1, -1, origin=(0, 0)); g = artlib.clean(g) if col in LETTER_PARTS else artlib.tidy(g, MIN_W); flatf[col] = g   # SVG (x, y) -> (y3mf, z3mf) = (-x, -y)
    if not g.is_empty: bodies[col] = (prism(g, 0, 40).transform(ROT) ^ skin_front)
front_all = None
for b in bodies.values(): front_all = b if front_all is None else front_all + b
regt = regions('base-top'); flatt = {}
for col, g in regt.items():
    g = artlib.tidy(flipy(g), MIN_W); flatt[col] = g
    if g.is_empty: continue
    b = (prism(g, 0, 30) ^ skin_top) - front_all
    bodies[col] = bodies[col] + b if col in bodies else b
parts['base'] = (base, bodies, (flatf, flatt), None)

# ---------------- black remainder, checks, files ----------------
def write_3mf(path, name, bodies):
    """Bambu/Orca multi-part 3MF: one object, one part per colour, each with its extruder (same layout as the MOLLE patch files)."""
    objs = []; cfg = []
    for i, (pname, ext, t) in enumerate(bodies, 1):
        v = ''.join('     <vertex x="%.6f" y="%.6f" z="%.6f"/>\n' % tuple(p) for p in t.vertices)
        f = ''.join('     <triangle v1="%d" v2="%d" v3="%d"/>\n' % tuple(q) for q in t.faces)
        objs.append('  <object id="%d" p:UUID="%08d-0000-4000-8000-%012d" type="model">\n   <mesh>\n    <vertices>\n%s    </vertices>\n    <triangles>\n%s    </triangles>\n   </mesh>\n  </object>\n' % (i, i, i, v, f))
        cfg.append('    <part id="%d" subtype="normal_part">\n      <metadata key="name" value="%s"/>\n      <metadata key="matrix" value="1 0 0 0 0 1 0 0 0 0 1 0 0 0 0 1"/>\n      <metadata key="extruder" value="%d"/>\n    </part>\n' % (i, pname, ext))
    n = len(bodies); oid = n + 1
    head = '<?xml version="1.0" encoding="UTF-8"?>\n<model unit="millimeter" xml:lang="en-US" xmlns="http://schemas.microsoft.com/3dmanufacturing/core/2015/02" xmlns:BambuStudio="http://schemas.bambulab.com/package/2021" xmlns:p="http://schemas.microsoft.com/3dmanufacturing/production/2015/06" requiredextensions="p">\n <metadata name="BambuStudio:3mfVersion">1</metadata>\n'
    comps = ''.join('    <component p:path="/3D/Objects/object_1.model" objectid="%d" p:UUID="0001%04d-0000-4000-8000-%012d" transform="1 0 0 0 1 0 0 0 1 0 0 0"/>\n' % (i, i, i) for i in range(1, n + 1))
    main = head + ' <resources>\n  <object id="%d" p:UUID="%08d-0000-4000-8000-%012d" type="model">\n   <components>\n%s   </components>\n  </object>\n </resources>\n <build p:UUID="%08d-0000-4000-8000-%012d">\n  <item objectid="%d" p:UUID="%08d-0000-4000-8000-%012d" transform="1 0 0 0 1 0 0 0 1 135 135 0" printable="1"/>\n </build>\n</model>\n' % (oid, oid, oid, comps, oid + 1, oid + 1, oid, oid + 2, oid + 2)
    sub = head + ' <resources>\n' + ''.join(objs) + ' </resources>\n <build/>\n</model>\n'
    config = '<?xml version="1.0" encoding="UTF-8"?>\n<config>\n  <object id="%d">\n    <metadata key="name" value="%s"/>\n    <metadata key="extruder" value="1"/>\n%s  </object>\n  <plate>\n    <metadata key="plater_id" value="1"/>\n    <metadata key="locked" value="false"/>\n    <model_instance>\n      <metadata key="object_id" value="%d"/>\n      <metadata key="instance_id" value="0"/>\n    </model_instance>\n  </plate>\n</config>\n' % (oid, name, ''.join(cfg), oid)
    with zipfile.ZipFile(path, 'w', zipfile.ZIP_DEFLATED) as z:
        z.writestr('[Content_Types].xml', '<?xml version="1.0" encoding="UTF-8"?>\n<Types xmlns="http://schemas.openxmlformats.org/package/2006/content-types">\n <Default Extension="rels" ContentType="application/vnd.openxmlformats-package.relationships+xml"/>\n <Default Extension="model" ContentType="application/vnd.ms-package.3dmanufacturing-3dmodel+xml"/>\n <Default Extension="config" ContentType="text/xml"/>\n</Types>\n')
        z.writestr('_rels/.rels', '<?xml version="1.0" encoding="UTF-8"?>\n<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">\n <Relationship Target="/3D/3dmodel.model" Id="rel-1" Type="http://schemas.microsoft.com/3dmanufacturing/2013/01/3dmodel"/>\n</Relationships>\n')
        z.writestr('3D/3dmodel.model', main)
        z.writestr('3D/_rels/3dmodel.model.rels', '<?xml version="1.0" encoding="UTF-8"?>\n<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">\n <Relationship Target="/3D/Objects/object_1.model" Id="rel-1" Type="http://schemas.microsoft.com/3dmanufacturing/2013/01/3dmodel"/>\n</Relationships>\n')
        z.writestr('3D/Objects/object_1.model', sub)
        z.writestr('Metadata/model_settings.config', config)

# filament slots: 1 black and 2 pink everywhere; 3 and 4 change between parts with one swap each (cover -> base -> ring)
EXTRA = {'letters': ('OPEN DECK letters', 2), 'shadow': ('OPEN DECK shadow', 3)}                # own parts, so their filaments can be swapped in the slicer; default as on the cover: pink letters, green shadow
SLOTS = {'cover': ['base', '#ff2e88', '#39ff6a', '#ffffff'], 'base': ['base', '#ff2e88', '#39ff6a', '#ffd21a'], 'ring': ['base', '#ff2e88', '#19c6ff', '#ffd21a']}
FILES = {'cover': 'opendeck-slim-3-board-cover-magnets-TAG', 'ring': 'opendeck-slim-2-back-ring-TAG', 'base': 'opendeck-slim-4-slot-base-TAG'}
os.makedirs(OD + 'painted', exist_ok=True)
out = {}
for pn, (mesh, bodies, flat, foot) in parts.items():
    pm = man(mesh); allc = None
    for b in bodies.values(): allc = b if allc is None else allc + b
    black = pm - allc
    meshes = {'base': tri(black)}
    for col, b in bodies.items(): meshes[col] = tri(b)
    tot = 0; rows = []
    order = SLOTS[pn] + [k for k in meshes if k not in SLOTS[pn]]
    name = lambda c: EXTRA[c][0] if c in EXTRA else NAMES[c]
    slot = lambda c: EXTRA[c][1] if c in EXTRA else SLOTS[pn].index(c) + 1
    for col in order:
        t = meshes[col]; comps = t.split(only_watertight=False); tot += t.volume
        small = [c.volume for c in comps if c.volume < 0.3]
        rows.append('%s(slot %d): %.1f mm3, %d pieces, watertight %s%s' % (name(col), slot(col), t.volume, len(comps), t.is_watertight, ', %d tiny <0.3 mm3' % len(small) if small else ''))
    assert set(meshes) == set(SLOTS[pn]) | (set(EXTRA) if pn == 'base' else set()), (set(meshes), SLOTS[pn])
    print(pn, '| part vol %.1f, sum of colour bodies %.1f' % (mesh.volume, tot)); [print('    ', r) for r in rows]
    write_3mf(OD + 'painted/' + FILES[pn] + '.3mf', FILES[pn], [(name(c), slot(c), meshes[c]) for c in order])
    out[pn] = meshes
pickle.dump({'meshes': out, 'flat': {k: v[2] for k, v in parts.items()}, 'foot': {k: v[3] for k, v in parts.items()}}, open(OD + 'painted.pkl', 'wb'))
