"""Hand-drawn 'OPEN DECK' for the base lip: letters are pen strokes drawn by coordinates, wobbled a little, then brushed."""
import math, random
from shapely.geometry import LineString, Polygon, MultiPoint
from shapely.ops import unary_union
from shapely import affinity as aff

# strokes in a unit box (x right, y up); True = smooth curve through the points, False = straight pen moves
G = {
 'O': (0.84, [([(0.56, 1.0), (0.2, 0.86), (0.05, 0.46), (0.22, 0.08), (0.56, 0.0), (0.86, 0.2), (0.96, 0.6), (0.76, 0.95), (0.44, 1.03)], True)]),
 'P': (0.72, [([(0.13, 1.0), (0.1, 0.5), (0.13, -0.03)], False), ([(0.02, 0.93), (0.45, 1.0), (0.92, 0.82), (0.82, 0.52), (0.42, 0.42), (0.1, 0.46)], True)]),
 'E': (0.68, [([(0.15, 1.0), (0.1, 0.0)], False), ([(0.06, 0.97), (0.92, 1.0)], False), ([(0.12, 0.52), (0.74, 0.56)], False), ([(0.06, 0.03), (0.97, 0.0)], False)]),
 'N': (0.82, [([(0.1, 0.0), (0.14, 1.0), (0.82, 0.03), (0.88, 1.02)], False)]),
 'D': (0.82, [([(0.15, 1.0), (0.1, 0.0)], False), ([(0.0, 0.97), (0.5, 0.98), (0.93, 0.62), (0.88, 0.3), (0.5, 0.03), (0.0, 0.02)], True)]),
 'C': (0.78, [([(0.92, 0.78), (0.62, 1.0), (0.25, 0.88), (0.06, 0.5), (0.25, 0.1), (0.62, 0.0), (0.95, 0.2)], True)]),
 'K': (0.78, [([(0.15, 1.02), (0.1, 0.0)], False), ([(0.93, 1.0), (0.17, 0.45)], False), ([(0.38, 0.6), (0.97, 0.0)], False)]),
}

def spline(pts, n=10):
    """Catmull-Rom through the points."""
    P = [pts[0]] + list(pts) + [pts[-1]]; out = []
    for i in range(1, len(P) - 2):
        p0, p1, p2, p3 = P[i - 1], P[i], P[i + 1], P[i + 2]
        for k in range(n):
            t = k / n; t2, t3 = t * t, t * t * t
            out.append(tuple(0.5 * ((2 * p1[j]) + (-p0[j] + p2[j]) * t + (2 * p0[j] - 5 * p1[j] + 4 * p2[j] - p3[j]) * t2 + (-p0[j] + 3 * p1[j] - 3 * p2[j] + p3[j]) * t3) for j in (0, 1)))
    out.append(tuple(pts[-1])); return out

def bowed(pts, rnd, amt):
    """Straight pen moves get a slight bow, as a hand does."""
    out = [pts[0]]
    for a, b in zip(pts, pts[1:]):
        L = math.dist(a, b); nx, ny = -(b[1] - a[1]) / L, (b[0] - a[0]) / L; k = rnd.uniform(-amt, amt)
        out += [((a[0] * (1 - t) + b[0] * t) + nx * k * math.sin(math.pi * t), (a[1] * (1 - t) + b[1] * t) + ny * k * math.sin(math.pi * t)) for t in (0.25, 0.5, 0.75)] + [b]
    return out

def strokes(text, height, seed, wobble=1.0, track=0.16, space=0.5, slant=0.0):
    """-> list of polylines (mm), baseline y=0, starting at x=0."""
    rnd = random.Random(seed); x = 0.0; out = []
    for ch in text:
        if ch == ' ': x += space * height; continue
        w, ss = G[ch]; rot = rnd.uniform(-5, 5) * wobble; dy = rnd.uniform(-0.05, 0.05) * wobble; sc = 1 + rnd.uniform(-0.06, 0.06) * wobble
        for pts, curve in ss:
            pts = [(px + rnd.uniform(-0.025, 0.025) * wobble, py + rnd.uniform(-0.025, 0.025) * wobble) for px, py in pts]
            pts = spline(pts) if curve else bowed(pts, rnd, 0.02 * wobble)
            ln = LineString([(px * w * height, py * height) for px, py in pts])
            ln = aff.rotate(aff.scale(ln, sc, sc, origin=(w * height / 2, height / 2)), rot, origin=(w * height / 2, height / 2))
            ln = aff.translate(aff.skew(ln, xs=slant, origin=(0, 0)), x, dy * height); out.append(ln)
        x += (w + track) * height
    return out

def marker(lines, width):                     # round felt marker
    return unary_union([l.buffer(width / 2, cap_style=1, join_style=1, resolution=10) for l in lines])

def nib(lines, nib_w, angle, base):           # broad flat brush held at an angle: thick and thin strokes
    nx, ny = math.cos(math.radians(angle)) * nib_w / 2, math.sin(math.radians(angle)) * nib_w / 2; parts = []
    for l in lines:
        c = list(l.coords)
        for a, b in zip(c, c[1:]):
            parts.append(MultiPoint([(a[0] - nx, a[1] - ny), (a[0] + nx, a[1] + ny), (b[0] - nx, b[1] - ny), (b[0] + nx, b[1] + ny)]).convex_hull)
    return unary_union(parts).buffer(base / 2, join_style=1, resolution=10)

def chunky(lines, width):                     # fat paint stick: blunt ends, a bit squared
    return unary_union([l.buffer(width / 2, cap_style=3, join_style=1, resolution=6) for l in lines]).buffer(0.25, join_style=1).buffer(-0.25, join_style=1)

def drips(shape, xs, lengths, width, rnd=None):
    """Paint runs hanging from the bottom of the letters at the given x positions."""
    from shapely.geometry import box
    out = [shape]
    for x, L in zip(xs, lengths):
        col = shape.intersection(box(x - width / 2, -50, x + width / 2, 50))
        if col.is_empty: continue
        y0 = col.bounds[1]; out.append(LineString([(x, y0 + width), (x, y0 - L)]).buffer(width / 2, cap_style=1, resolution=10))
    return unary_union(out)

def fit(shape, x0, x1, y0, y1):
    """Scale uniformly and centre into the box (never beyond its height)."""
    b = shape.bounds; s = min((x1 - x0) / (b[2] - b[0]), (y1 - y0) / (b[3] - b[1]))
    shape = aff.scale(shape, s, s, origin=(b[0], b[1])); b = shape.bounds
    return aff.translate(shape, (x0 + x1) / 2 - (b[0] + b[2]) / 2, (y0 + y1) / 2 - (b[1] + b[3]) / 2), s

def two_words(make, gap_x, gap, x_half, z0, z1, band=None, clear=0.6):
    """Lay OPEN and DECK on either side of gap_x (where the pink run comes down), scaled to fit the lip, clear of the pink band."""
    a, b = make('OPEN'), make('DECK')
    s = min((z1 - z0) / max(a.bounds[3] - a.bounds[1], b.bounds[3] - b.bounds[1]), (x_half - gap / 2) / max(a.bounds[2] - a.bounds[0], b.bounds[2] - b.bounds[0]))
    for _ in range(12):
        A = aff.scale(a, s, s, origin=(0, 0)); B = aff.scale(b, s, s, origin=(0, 0))
        A = aff.translate(A, gap_x - gap / 2 - A.bounds[2], z0 - min(A.bounds[1], B.bounds[1]))
        B = aff.translate(B, gap_x + gap / 2 - B.bounds[0], z0 - min(aff.scale(a, s, s, origin=(0, 0)).bounds[1], B.bounds[1]))
        g = unary_union([A, B])
        if band is None or g.distance(band) >= clear: break
        s *= 0.97
    return g, s

def variants(seed=7, gap_x=0.0, band=None):
    out = {}
    mk = lambda f: (lambda word: f(word))
    out['A marker'] = two_words(lambda w: marker(strokes(w, 6.3, seed + len(w) * 0 + (0 if w == 'OPEN' else 5), wobble=1.0, track=0.2, slant=8), 1.35), gap_x, 3.4, 25.5, 1.6, 8.3, band)
    out['B brush'] = two_words(lambda w: nib(strokes(w, 6.4, seed + 1 + (0 if w == 'OPEN' else 5), wobble=1.1, track=0.24, slant=12), 1.25, 35, 1.05), gap_x, 3.6, 26.5, 1.6, 8.3, band)
    def ch(w):
        c = chunky(strokes(w, 6.2, seed + 2 + (0 if w == 'OPEN' else 5), wobble=1.3, track=0.34), 1.9); b = c.bounds; W = b[2] - b[0]
        return drips(c, [b[0] + W * f for f in ((0.34, 0.97) if w == 'OPEN' else (0.06, 0.8))], ((1.4, 0.9) if w == 'OPEN' else (1.0, 1.5)), 1.15)
    out['C chunky + runs'] = two_words(ch, gap_x, 3.2, 24.5, 1.3, 8.3, band)
    return out


# ---------------------------------------------------------------- throw-up letters, in the manner of the cover's DECK
# fat round strokes, letters leaning and bumping into each other with a dark line between, a drop shadow behind.
# stroke: (points, curve?, width at start, width at end); units of the skeleton height (y 0..1), x from the spine; the paint adds half a width all round
B = {
 'O': [([(0.30, 1.0), (0.06, 0.82), (0.0, 0.5), (0.08, 0.16), (0.30, 0.0), (0.52, 0.16), (0.60, 0.5), (0.54, 0.82), (0.30, 1.0)], True, 0.36, 0.36)],
 'P': [([(0.02, 1.0), (0.0, 0.5), (0.02, 0.0)], False, 0.34, 0.37),
       ([(0.02, 1.0), (0.44, 0.98), (0.66, 0.76), (0.50, 0.50), (0.06, 0.44)], True, 0.31, 0.29)],
 'E': [([(0.03, 1.0), (0.0, 0.0)], False, 0.34, 0.34),
       ([(0.03, 1.0), (0.56, 1.02)], False, 0.33, 0.33), ([(0.02, 0.5), (0.44, 0.51)], False, 0.31, 0.31), ([(0.0, 0.0), (0.60, -0.02)], False, 0.33, 0.33)],
 'N': [([(0.0, 0.0), (0.03, 1.0)], False, 0.36, 0.33), ([(0.03, 1.0), (0.66, 0.0)], False, 0.31, 0.31), ([(0.66, 0.0), (0.70, 1.0)], False, 0.33, 0.37)],
 'D': [([(0.03, 1.0), (0.0, 0.0)], False, 0.34, 0.34),
       ([(0.03, 1.0), (0.42, 0.94), (0.70, 0.54), (0.48, 0.10), (0.0, 0.0)], True, 0.32, 0.33)],
 'C': [([(0.60, 0.80), (0.34, 1.0), (0.08, 0.82), (0.0, 0.5), (0.09, 0.18), (0.34, 0.0), (0.62, 0.17)], True, 0.36, 0.34)],
 'K': [([(0.03, 1.0), (0.0, 0.0)], False, 0.34, 0.36),
       ([(0.14, 0.48), (0.66, 1.0)], False, 0.29, 0.35), ([(0.26, 0.58), (0.70, 0.0)], False, 0.29, 0.36)],
}

def fat(pts, w0, w1, n=6):
    """A stroke whose width runs from w0 to w1 along the path, round at both ends."""
    from shapely.geometry import Point
    P = [pts[0]]
    for a, b in zip(pts, pts[1:]): P += [(a[0] + (b[0] - a[0]) * k / n, a[1] + (b[1] - a[1]) * k / n) for k in range(1, n + 1)]
    L = [0.0]
    for a, b in zip(P, P[1:]): L.append(L[-1] + math.dist(a, b))
    cs = [Point(p).buffer((w0 + (w1 - w0) * (l / L[-1])) / 2, resolution=12) for p, l in zip(P, L)]
    return unary_union([unary_union([a, b]).convex_hull for a, b in zip(cs, cs[1:])])

def bubble_letter(ch, h, rnd, wobble=1.0, widen=1.15, fillet=0.25):
    parts = []
    for pts, curve, w0, w1 in B[ch]:
        pts = [(px * widen + rnd.uniform(-0.02, 0.02) * wobble, py + rnd.uniform(-0.015, 0.015) * wobble) for px, py in pts]
        if curve and pts[0] != pts[-1] and math.dist(pts[0], pts[-1]) < 0.1: pts[-1] = pts[0]
        pts = spline(pts, 8) if curve else bowed(pts, rnd, 0.02 * wobble)
        parts.append(fat([(px * h, py * h) for px, py in pts], w0 * h, w1 * h))
    return unary_union(parts).buffer(fillet, join_style=1, resolution=10).buffer(-fillet, join_style=1, resolution=10)     # soft inside corners, as a fat cap leaves them

def bubble_word(word, h, seed, wobble=1.0, line=0.6, overlap=0.3, lean=0.0, tilts=None):
    """-> list of letter shapes (mm), drawn left to right; each one pushed against the one before until they overlap by `overlap`."""
    rnd = random.Random(seed); out = []
    for k, ch in enumerate(word):
        g = bubble_letter(ch, h, rnd, wobble)
        rot = (tilts[k] if tilts else lean + rnd.uniform(-6, 6) * wobble) + rnd.uniform(-1.5, 1.5); dy = rnd.uniform(-0.05, 0.05) * wobble * h; sc = 1 + rnd.uniform(-0.06, 0.06) * wobble
        c = g.centroid; g = aff.translate(aff.rotate(aff.scale(g, sc, sc, origin=c), rot, origin=c), 0, dy - g.bounds[1] * 0)
        if out:
            prev = out[-1]; g = aff.translate(g, prev.bounds[2] + 2 - g.bounds[0], 0); lo, hi = 0.0, 2.0 + (prev.bounds[2] - prev.bounds[0])
            pb = prev.buffer(-overlap / 2, join_style=1, resolution=8)
            for _ in range(30):                       # slide left until the two overlap by `overlap` at the deepest point (negative: stop that far apart)
                mid = (lo + hi) / 2
                if aff.translate(g, -mid, 0).buffer(-overlap / 2, join_style=1, resolution=8).intersects(pb): hi = mid
                else: lo = mid
            g = aff.translate(g, -lo, 0)
        else: g = aff.translate(g, -g.bounds[0], 0)
        out.append(g)
    return out

def throwup(letters, line=0.6, thin=1.0):
    """The letter drawn later sits behind its neighbour, with a dark line of `line` mm between. -> (fill, silhouette)"""
    done = []; fill = []
    for g0 in letters:
        g = g0
        if done:
            g = g.difference(unary_union(done).buffer(line, join_style=1, resolution=10))
            g = g.buffer(-thin / 2, join_style=1).buffer(thin / 2, join_style=1, resolution=10)      # what the cut leaves thinner than `thin` goes: no slivers
        fill.append(g); done.append(g0)
    sil = unary_union(letters)
    cav = unary_union([solid(g, 0.9).difference(g) for g in letters])          # each letter's own counters, notches and mouth
    return unary_union(fill), unary_union([sil, cav])

def solid(sil, r=0.5):
    """The word as one lump: counters, notches and mouths narrower than 2r closed, so the shadow only runs round the outside."""
    g = sil.buffer(r, join_style=1, resolution=10).buffer(-r, join_style=1, resolution=10)
    return unary_union([Polygon(q.exterior) for q in (g.geoms if hasattr(g, 'geoms') else [g])])

def cover_style(seed=3, gap_x=0.0, band=None, h=4.9, shadow=(1.0, -1.1), x_half=25.5, z0=0.8, gap=2.6, clear=0.6, overlap=0.0, tilts=None):
    """OPEN DECK as two throw-up words either side of the pink run. -> (fill, shadow, scale)"""
    sx, sy = shadow; s = 1.0
    tilts = tilts or {}
    for _ in range(14):
        ws = []
        for wd, sd in (('OPEN', seed), ('DECK', seed + 11)):
            f, sil = throwup(bubble_word(wd, h * s, sd, overlap=overlap, tilts=tilts.get(wd))); ws.append((f, sil))
        out = []
        for (f, sil), right in zip(ws, (False, True)):
            b = sil.bounds; dx = (gap_x + gap / 2 - b[0]) if right else (gap_x - gap / 2 - sx - b[2]); dy = z0 - sy - b[1]
            out.append((aff.translate(f, dx, dy), aff.translate(sil, dx, dy)))
        fill = unary_union([o[0] for o in out]); lump = unary_union([solid(o[1]) for o in out])      # the word as one lump: letters, the dark lines between them, their notches and counters
        sh = aff.translate(lump, sx, sy).difference(lump.buffer(0.01))                               # its drop shadow: one band along the bottom and the right
        sh = sh.buffer(-0.38, join_style=1).buffer(0.38, join_style=1, resolution=10)                # where it runs thinner than 0.75 mm it stops
        sh = unary_union([q for q in (sh.geoms if hasattr(sh, 'geoms') else [sh]) if q.area >= 3.0])  # no crumbs
        allg = unary_union([fill, sh]); b = allg.bounds
        if b[0] >= -x_half and b[2] <= x_half and (band is None or allg.distance(band) >= clear): break
        s *= 0.97
    return fill, sh, s


TILTS = {'OPEN': (-9, 5, -6, 8), 'DECK': (-7, 6, -5, 9)}

def base_lip(band, seed=5):
    """The base's OPEN DECK. `band` = the pink drip band in front-view coords (x right, z up). -> (letters, shadow, scale)"""
    from shapely.geometry import box
    xs = [x / 10 for x in range(-70, 70)]
    gx = min(xs, key=lambda x: band.intersection(box(x - 0.1, 0, x + 0.1, 12)).bounds[1])           # where the pink run comes down: the words part round it
    return cover_style(seed, gap_x=gx, band=band, overlap=-0.2, tilts=TILTS)
