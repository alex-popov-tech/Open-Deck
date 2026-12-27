import re, sys, numpy as np, trimesh

ROOT = '/home/claude/od/x'
names = {1:'Body2(obj4)',3:'Body1(obj2)',5:'Body1(obj6)',7:'Body1(obj8)',9:'Body1(obj10)',
         11:'Foot-Left',13:'Foot-Right',15:'Front-Bezel'}
files = {1:'object_1',3:'object_2',5:'object_3',7:'object_4',9:'object_5',11:'object_6',13:'object_7',15:'object_9'}

def load(oid):
    s = open(f'{ROOT}/3D/Objects/{files[oid]}.model').read()
    v = np.array(re.findall(r'<vertex x="([^"]+)" y="([^"]+)" z="([^"]+)"', s), float)
    f = np.array(re.findall(r'<triangle v1="(\d+)" v2="(\d+)" v3="(\d+)"', s), int)
    return trimesh.Trimesh(v, f, process=True)

meshes = {oid: load(oid) for oid in files}
if __name__ == '__main__':
    for oid, m in meshes.items():
        print(f'{names[oid]:14s} ext={np.round(m.extents,2)} bmin={np.round(m.bounds[0],2)} vol={m.volume:.0f} wt={m.is_watertight} faces={len(m.faces)}')
