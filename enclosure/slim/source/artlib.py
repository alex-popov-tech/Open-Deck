"""SVG artwork -> exclusive colour regions (shapely, in SVG mm coords)."""
import numpy as np, warnings
from svgelements import SVG, Path, Shape, Move, Line, Close, CubicBezier, QuadraticBezier, Arc
from shapely.geometry import Polygon, LineString, MultiPolygon, GeometryCollection
from shapely.ops import unary_union
from shapely.validation import make_valid
warnings.filterwarnings('ignore')

def _polys(g):
    if g.is_empty: return []
    if isinstance(g, Polygon): return [g]
    return [q for q in getattr(g, 'geoms', []) for q in _polys(q)]

def clean(g):
    return unary_union(_polys(make_valid(g)))

def _subpaths(p):
    out = []
    for sp in p.as_subpaths():
        sp = Path(sp); pts = []
        for seg in sp:
            if isinstance(seg, Move):
                pts.append((seg.end.x, seg.end.y))
            elif isinstance(seg, (Line, Close)):
                if seg.end is not None: pts.append((seg.end.x, seg.end.y))
            else:
                n = max(6, int(seg.length(error=1e-3) / 0.12) + 1)
                for t in np.linspace(0, 1, n + 1)[1:]:
                    q = seg.point(t); pts.append((q.x, q.y))
        closed = any(isinstance(s, Close) for s in sp)
        out.append((pts, closed))
    return out

def parse(svg_file):
    """-> list of (colour '#rrggbb', geometry) in paint order, coordinates = SVG user units after all transforms."""
    svg = SVG.parse(svg_file, reify=True, ppi=25.4)      # 1 user unit = 1 mm, no unit scaling
    vb = svg.viewbox
    items = []; meta = []
    for e in svg.elements():
        if not isinstance(e, Shape): continue
        if getattr(e, 'id', None) == 'cv' or e.values.get('tag') == 'clipPath': continue
        p = Path(e); p.reify()
        subs = _subpaths(p)
        fill = e.fill; stroke = e.stroke
        if fill is not None and fill.value is not None and fill.alpha != 0:
            pos, neg = [], []
            for pts, _ in subs:
                if len(pts) < 3: continue
                poly = Polygon(pts)
                (pos if poly.exterior.is_ccw else neg).append(clean(poly))
            P, N = unary_union(pos) if pos else Polygon(), unary_union(neg) if neg else Polygon()
            items.append((fill.hex[:7].lower(), clean(P.symmetric_difference(N))))       # nonzero fill for simple loops
            meta.append((type(e).__name__, e.id, True))
        if stroke is not None and stroke.value is not None and e.stroke_width:
            w = float(e.stroke_width)
            cap = {'round': 1, 'butt': 2, 'square': 3}.get(str(e.values.get('stroke-linecap', 'butt')), 2)
            lines = []
            for pts, closed in subs:
                if len(pts) < 2: continue
                if closed and pts[0] != pts[-1]: pts = pts + [pts[0]]
                lines.append(LineString(pts).buffer(w / 2, cap_style=cap, join_style=1, resolution=8))
            items.append((stroke.hex[:7].lower(), clean(unary_union(lines))))
            meta.append((type(e).__name__, e.id, False))
    from shapely import affinity as _aff      # svgelements maps the viewBox to a 0-based page; go back to user units
    items = [(c, _aff.translate(g, vb.x, vb.y)) for c, g in items]
    parse.meta = meta
    return items, (vb.x, vb.y, vb.width, vb.height)

def exclusive(items):
    """Painter's algorithm: later elements cover earlier ones. -> {colour: geometry}"""
    reg = {}
    for col, g in items:
        for k in reg: reg[k] = reg[k].difference(g)
        reg[col] = unary_union([reg.get(col, Polygon()), g])
    return {k: clean(v) for k, v in reg.items()}

def tidy(g, min_w=0.5, tol=0.04):
    """Drop features narrower than min_w and simplify."""
    g = clean(g.buffer(-min_w / 2, join_style=1).buffer(min_w / 2, join_style=1))
    return clean(g.simplify(tol))

def opening(g, r):
    return clean(g.buffer(-r, join_style=1).buffer(r, join_style=1))

def thread_axis(q, step=0.15):
    """Centre line of a thin, roughly straight piece: midpoints of its cross-sections along its long axis."""
    import math
    from shapely.geometry import LineString
    mrr = q.minimum_rotated_rectangle
    if mrr.geom_type != 'Polygon': return None, 0
    c = list(mrr.exterior.coords); a, b, d = c[0], c[1], c[2]
    if math.dist(a, b) < math.dist(b, d): a, b, d = c[1], c[2], c[3]          # a->b is the long side, b->d the short one
    L = math.dist(a, b); Wd = math.dist(b, d)
    if L < 1e-6: return None, 0
    ux, uy = (b[0] - a[0]) / L, (b[1] - a[1]) / L; vx, vy = (d[0] - b[0]) / (Wd or 1), (d[1] - b[1]) / (Wd or 1)
    pts = []
    for k in range(int(L / step) + 1):
        t = min(L, k * step + 1e-4); x0, y0 = a[0] + ux * t, a[1] + uy * t
        cut = q.intersection(LineString([(x0 - vx, y0 - vy), (x0 + vx * (Wd + 1), y0 + vy * (Wd + 1))]))
        segs = [g for g in getattr(cut, 'geoms', [cut]) if g.geom_type == 'LineString' and g.length > 0]
        if segs:
            m = max(segs, key=lambda g: g.length).interpolate(0.5, normalized=True); pts.append((m.x, m.y))
    return (LineString(pts) if len(pts) >= 2 else None), L

def soften(g, wmin=1.05, dmin=2.0, gap=0.6, tail=0.8):
    """Keep the splat as drawn (sharp corners stay sharp) and fix only what a 0.4 nozzle cannot print:
    - a spike end or a neck thinner than wmin is replaced by a straight rod of width wmin that ends at the drawn tip;
    - a separate drop smaller than dmin grows to dmin; if a neighbour is too close it is nudged away instead of merged."""
    import math
    from shapely.geometry import Point, LineString
    from shapely.ops import nearest_points
    r = wmin / 2
    thick = opening(g, r); core = g.buffer(-r)                         # core: where the centre of a wmin-wide brush fits
    thin = clean(g.difference(thick.buffer(0.01)))
    fat = []; removed = []
    for q in _polys(thin):
        if q.area < 0.02 or core.is_empty: continue
        touch = [t for t in _polys(q.buffer(0.06).intersection(thick)) if t.area > 1e-4]
        def core_at(t):                                                # the core of the thick part this contact belongs to (not a neighbouring drop's)
            comp = [k for k in _polys(thick) if k.intersects(t)]
            loc = core.intersection(max(comp, key=lambda k: k.intersection(t).area)) if comp else core
            return loc if not loc.is_empty else core
        if len(touch) >= 2:                                            # a neck between two thick parts
            cs = [nearest_points(t.centroid, core_at(t))[1] for t in touch]
            hub = cs[0] if len(cs) == 2 else q.centroid
            for c in (cs[1:] if len(cs) == 2 else cs): fat.append(LineString([(hub.x, hub.y), (c.x, c.y)]).buffer(r, resolution=12))
            removed.append(q); continue
        if len(touch) == 0: continue
        far = max((Point(p) for p in q.exterior.coords), key=lambda P: P.distance(thick))
        if far.distance(thick) < tail: continue                        # just the tip of a sharp corner: leave it sharp
        c = nearest_points(far, core_at(touch[0]))[1]; L = far.distance(c)
        if L <= r: continue
        end = (c.x + (far.x - c.x) * (L - r) / L, c.y + (far.y - c.y) * (L - r) / L)   # the round cap ends exactly at the drawn tip
        fat.append(LineString([(c.x, c.y), end]).buffer(r, resolution=12)); removed.append(q)
    g = clean(g.difference(unary_union(removed).buffer(0.005))) if removed else g
    body = clean(unary_union([g] + fat))
    amin = math.pi * (dmin / 2) ** 2
    big = [q for q in _polys(body) if q.area >= amin]; small = sorted([q for q in _polys(body) if q.area < amin], key=lambda q: -q.area)
    out = list(big); placed = []
    for q in small:
        others = unary_union(out + [w for w in small if w is not q and all(w is not p[0] for p in placed)])
        c = q.centroid; need = dmin / 2 + gap
        for _ in range(4):                                             # nudge away from whatever is too close (well under 1 mm in total)
            d = c.distance(others) if not others.is_empty else 99
            if d >= need: break
            from shapely.ops import nearest_points
            n = nearest_points(c, others)[1]; vx, vy = c.x - n.x, c.y - n.y; L = math.hypot(vx, vy) or 1.0
            mv = min(need - d, 0.5); c = aff_translate(c, vx / L * mv, vy / L * mv)
        d = c.distance(others) if not others.is_empty else 99
        rad = max(math.sqrt(q.area / math.pi), min(dmin / 2, d - gap))
        out.append(c.buffer(rad, resolution=16)); placed.append((q,))
    return clean(unary_union(out))

def aff_translate(pt, dx, dy):
    from shapely.geometry import Point
    return Point(pt.x + dx, pt.y + dy)

def splat_indices(meta):
    """Splat groups: an id-less filled path followed by circles, and those circles. Lettering, drips, bands and strokes are not splats."""
    idx = set()
    for i, (kind, eid, is_fill) in enumerate(meta):
        if not is_fill or eid: continue
        if kind == 'Circle': idx.add(i)
        elif i + 1 < len(meta) and meta[i + 1][0] == 'Circle' and meta[i + 1][2]: idx.add(i)
    return idx
