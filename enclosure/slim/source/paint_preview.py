"""Put the colour bodies (world coords) into the preview's parts.json."""
import pickle, json, base64, numpy as np
OD = '/home/claude/od/'
P = pickle.load(open(OD + 'painted.pkl', 'rb')); XF = pickle.load(open(OD + 'xf.pkl', 'rb'))
TO_WORLD = {'cover': XF['world_from_sc'] @ np.linalg.inv(XF['p3']), 'ring': XF['world_from_sc'] @ np.linalg.inv(XF['p2']), 'base': np.linalg.inv(XF['base_from_world'])}
d = json.load(open(OD + 'parts.json'))
for k in [k for k in d['parts'] if k.startswith('c_')]: del d['parts'][k]
paint = {}
for pn, ms in P['meshes'].items():
    paint[pn] = []
    for col, t in ms.items():
        g = t.copy(); g.apply_transform(TO_WORLD[pn]); key = 'c_%s_%s' % (pn, col.strip('#'))
        d['parts'][key] = {'v': base64.b64encode(g.vertices.astype(np.float32).tobytes()).decode(), 'f': base64.b64encode(g.faces.astype(np.uint32).tobytes()).decode()}
        paint[pn].append([key, {'base': '#141414', 'letters': '#ff2e88', 'shadow': '#39ff6a'}.get(col, col)])
    print(pn, sum(len(t.faces) for t in ms.values()), 'triangles')
d['meta']['paint'] = paint
json.dump(d, open(OD + 'parts.json', 'w')); json.dump(d, open(OD + 'site/parts.json', 'w'))
import os; print('parts.json MB', round(os.path.getsize(OD + 'site/parts.json') / 1e6, 2))
