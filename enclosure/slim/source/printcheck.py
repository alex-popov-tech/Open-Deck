"""Printability of each STL in its print orientation (0.4 nozzle, 0.2 layers)."""
import sys, warnings, numpy as np, trimesh
from shapely.ops import unary_union
from shapely.geometry import Polygon
warnings.filterwarnings('ignore')
def sec(m, z):
    s = m.section(plane_origin=[0, 0, z], plane_normal=[0, 0, 1])
    return unary_union(s.to_planar(to_2D=np.eye(4))[0].polygons_full) if s is not None else Polygon()
geoms = lambda g: [q for q in getattr(g, 'geoms', [g]) if not q.is_empty]
for f in sys.argv[1:]:
    m = trimesh.load(f); e = m.extents; H = e[2]
    print('==', f.split('/')[-1], '%.1f x %.1f x %.1f' % tuple(e), '| fits A1 mini (180):', bool(max(e[0], e[1]) <= 180), '| fits U1 (270):', bool(max(e[0], e[1]) <= 270))
    print('   height / 0.2 layer = %.2f layers%s' % (H/0.2, '' if abs(H/0.2 - round(H/0.2)) < 0.01 else '  (not a whole number: slicer rounds by <=0.1 mm)'))
    print('   first layer area %.0f mm2' % sec(m, 0.05).area)
    zs = np.arange(0.1, H, 0.2); prev = None; isl = []; ovh = []; thin = 0
    for z in zs:
        s = sec(m, z)
        t = s.difference(s.buffer(-0.3).buffer(0.3)); thin += sum(g.area > 0.05 for g in geoms(t))
        if prev is not None:
            for g in geoms(s):
                if not g.intersects(prev): isl.append((round(z, 1), round(g.area, 1), np.round(g.bounds, 1).tolist()))
            un = s.difference(prev.buffer(0.45))            # more than one line width past the layer below (steeper than ~65 deg)
            for g in geoms(un):
                if g.area > 0.5:
                    span = 2*max(d for d in np.arange(0, 20, 0.25) if not g.buffer(-d).is_empty) if not g.buffer(-0.25).is_empty else 0.5
                    ovh.append((round(z, 1), round(g.area, 1), round(span, 1), np.round(g.bounds, 1).tolist()))
        prev = s
    print('   walls thinner than 0.6 mm:', thin)
    print('   islands starting in mid-air (need support):', len(isl), isl[:4])
    print('   unsupported areas (bridges / overhangs):', len(ovh))
    for o in ovh[:12]: print('      z %.1f  area %.1f mm2  narrowest span %.1f mm  bbox %s' % o)
