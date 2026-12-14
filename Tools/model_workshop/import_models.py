"""Turns the game's character and enemy models into Model Workshop files (<id>.cmmodel.json).

    python Tools/model_workshop/import_models.py <out dir> [only-id ...]

Where each model comes from (the same definitions the game uses, nothing is redrawn by hand):
  * Enemies built in C++ (Capling, Reedskitter, Shoalcrab, Lilytoad, Tuskboar, Slime): their real
    BuildBody() code is compiled against small stand-ins for the Unreal types (harness_mock.h)
    and run, so every voxel, pivot and part offset is exactly what the game builds.
  * The Giant Crystal Snapper: Content/Models/Snapper.cmvox, the file the game loads.
  * The hero and the villagers: the voxel shapes of Tools/gen_hero_skel.py and gen_npc_skel.py,
    each voxel going to the bone it is skinned to most, with the same soft joints.
Animations come from anims.json beside this script (approximations of the game's procedural
animation code, written as small formulas the viewer can play and Claude can change).

Model file layout (all coordinates are the game's: x forward, y right, z up):
  format "cm-model", version 1, id, name, kind (hero|npc|enemy|boss), source, voxelSize (cm)
  palette   [[r,g,b], ...]     index 0 is empty; colorNames gives each a name
  parts     [{name, parent, size [sx,sy,sz], pivot [x,y,z] (grid voxel at the part origin),
              offset [x,y,z] (part origin in the parent part, in voxels), scale, hidden, glow,
              voxels (run-length bytes "count,value" pairs, base64; x fastest, then y, then z)}]
  joints    [{a, b, at [x,y,z] cm in model space, r cm}]  soft skin blend between two parts
  animations {Name: {duration s, loop, tracks {Part|_root: {pitch|yaw|roll deg, x|y|z cm, sx|sy|sz, show}: "formula"}}}
"""
import base64
import json
import multiprocessing as mp
import os
import re
import subprocess
import sys
import tempfile

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, '..', '..'))
SRC = os.path.join(ROOT, 'Source', 'CrystalMemoria')
sys.path.insert(0, os.path.join(ROOT, 'Tools'))


# ------------------------------------------------------------------------------------------
# Palette
# ------------------------------------------------------------------------------------------
def game_palette():
    hdr = open(os.path.join(SRC, 'Voxel', 'CMVoxelTypes.h'), encoding='utf-8-sig').read()
    body = hdr[hdr.index('enum : uint8'):]
    body = body[body.index('{') + 1:body.index('};')]
    body = re.sub(r'//[^\n]*', '', body)
    names = [n.strip() for n in body.split(',') if n.strip()]
    cpp = open(os.path.join(SRC, 'Voxel', 'CMVoxelTypes.cpp'), encoding='utf-8-sig').read()
    rgb = {m[0]: (int(m[1]), int(m[2]), int(m[3])) for m in re.findall(r'S\((\w+), (\d+), (\d+), (\d+)\)', cpp)}
    names = names[:names.index('Count')]
    return names, [rgb.get(n, (255, 0, 255)) for n in names]


def rle(data):
    out = bytearray()
    i, n = 0, len(data)
    while i < n:
        v = data[i]
        j = i
        while j < n and data[j] == v and j - i < 255:
            j += 1
        out += bytes((j - i, v))
        i = j
    return base64.b64encode(bytes(out)).decode()


class Builder:
    """Collects parts with their own grids and compacts the palette to the colours used."""

    def __init__(self, mid, name, kind, source, voxel_size):
        self.m = dict(format='cm-model', version=1, id=mid, name=name, kind=kind, source=source,
                      voxelSize=voxel_size, palette=[[0, 0, 0]], colorNames=[''], parts=[], joints=[], animations={})
        self.cmap = {}

    def color(self, name, rgb):
        key = (name, tuple(rgb))
        if key not in self.cmap:
            self.cmap[key] = len(self.m['palette'])
            self.m['palette'].append([int(c) for c in rgb])
            self.m['colorNames'].append(name)
        return self.cmap[key]

    def part(self, name, parent, grid, pivot, offset, scale=(1, 1, 1), hidden=False, glow=False):
        """grid: numpy uint8 [sx, sy, sz] of local colour indices (already from color())."""
        sx, sy, sz = grid.shape
        flat = np.transpose(grid, (2, 1, 0)).reshape(-1)  # x fastest, then y, then z
        self.m['parts'].append(dict(name=name, parent=parent, size=[int(sx), int(sy), int(sz)],
                                    pivot=[round(float(v), 4) for v in pivot], offset=[round(float(v), 4) for v in offset],
                                    scale=[float(v) for v in scale], hidden=bool(hidden), glow=bool(glow),
                                    voxels=rle(flat.tolist())))


# ------------------------------------------------------------------------------------------
# C++ enemies
# ------------------------------------------------------------------------------------------
CPP_ENEMIES = [
    # id, class, file, display name, kind
    ('capling', 'ACMCapling', 'CMEnemyTypes.cpp', 'Capling', 'enemy'),
    ('reedskitter', 'ACMReedskitter', 'CMEnemyTypes.cpp', 'Reedskitter', 'enemy'),
    ('shoalcrab', 'ACMShoalcrab', 'CMEnemyTypes.cpp', 'Shoalcrab', 'enemy'),
    ('lilytoad', 'ACMLilytoad', 'CMEnemyTypes.cpp', 'Lilytoad', 'enemy'),
    ('tuskboar', 'ACMTuskboar', 'CMEnemyTypes.cpp', 'Tuskboar', 'enemy'),
    ('slime', 'ACMSlime', 'CMSlime.cpp', 'Slime', 'enemy'),
]


def extract_function(text, signature):
    i = text.index(signature)
    j = text.index('{', i)
    depth, k = 0, j
    while True:
        if text[k] == '{':
            depth += 1
        elif text[k] == '}':
            depth -= 1
            if depth == 0:
                return text[j:k + 1]
        k += 1


def run_cpp_enemies(wanted):
    names, _ = game_palette()
    enum = ', '.join(names)
    src = ['#include "harness_mock.h"', 'namespace CMPal { enum : uint8 { %s }; }' % enum, 'using namespace CMPal;']
    mains = []
    for mid, cls, fname, _, _ in CPP_ENEMIES:
        if wanted and mid not in wanted:
            continue
        text = open(os.path.join(SRC, 'Characters', fname), encoding='utf-8-sig').read()
        ctor = extract_function(text, f'{cls}::{cls}()')
        vs = re.search(r'BodyVoxelSize\s*=\s*(\d+(?:\.\d*)?)', ctor)
        body = extract_function(text, f'void {cls}::BuildBody()')
        members = set()
        for m in re.finditer(r'\b(\w+)\s*=\s*AddPart\(', body):
            members.add(f'UProceduralMeshComponent* {m.group(1)} = nullptr;')
        for m in re.finditer(r'\b(\w+)\.Add\(', body):
            members.add(f'TArray<UProceduralMeshComponent*> {m.group(1)};')
        for m in re.finditer(r'\b(\w+)\s*=\s*UMaterialInstanceDynamic::Create', body):
            members.add(f'UMaterialInstanceDynamic* {m.group(1)} = nullptr;')
        for m in re.finditer(r'\b(\w+)\s*=\s*\*It\b', body):
            members.add(f'void* {m.group(1)} = nullptr;')
        src.append(f'struct {cls} : MockEnemy {{\n' + '\n'.join(sorted(members)) +
                   f'\n{cls}() {{ BodyVoxelSize = {float(vs.group(1)) if vs else 6.0}; }}\nvoid BuildBody() {body}\n}};')
        mains.append(f'{{ {cls} E; E.BuildBody(); E.Dump("{mid}"); }}')
    if not mains:
        return {}
    src.append('int main() {\n' + '\n'.join(mains) + '\nreturn 0; }')
    with tempfile.TemporaryDirectory() as tmp:
        cpp = os.path.join(tmp, 'harness.cpp')
        exe = os.path.join(tmp, 'harness.exe' if os.name == 'nt' else 'harness')
        open(cpp, 'w').write('\n'.join(src))
        cxx = os.environ.get('CXX', 'g++')
        subprocess.run([cxx, '-std=c++17', '-O1', '-w', '-I', HERE, cpp, '-o', exe], check=True)
        out = subprocess.run([exe], check=True, capture_output=True, text=True).stdout
    return {d['class']: d for d in (json.loads(l) for l in out.splitlines() if l.strip())}


def build_cpp_enemy(entry, dump):
    mid, cls, fname, name, kind = entry
    names, rgb = game_palette()
    b = Builder(mid, name, kind, f'Source/CrystalMemoria/Characters/{fname} ({cls}::BuildBody)', dump['voxelSize'])
    for p in dump['parts']:
        sx, sy, sz = p['size']
        g = np.array(p['data'], dtype=np.int32).reshape(sz, sy, sx).transpose(2, 1, 0)
        local = np.zeros_like(g, dtype=np.uint8)
        for v in np.unique(g):
            if v:
                local[g == v] = b.color(names[v], rgb[v])
        b.part(p['name'], p['parent'], local, p['pivot'], p['offset'], p['scale'], p['hidden'])
    return b.m


# ------------------------------------------------------------------------------------------
# Snapper (.cmvox)
# ------------------------------------------------------------------------------------------
def build_cmvox(mid, name, path, voxel_size, kind='boss'):
    lines = open(path).read().splitlines()
    origin = np.array([float(v) for v in lines[1].split()[1:4]])
    nc = int(lines[2].split()[1])
    cols = [tuple(int(v) for v in lines[3 + i].split()) for i in range(nc)]
    b = Builder(mid, name, kind, os.path.relpath(path, ROOT).replace('\\', '/'), voxel_size)
    li = 3 + nc
    pivots = {}
    while li < len(lines):
        t = lines[li].split()
        li += 1
        if len(t) < 8 or t[0] != 'part':
            continue
        pname, parent = t[1], (None if t[2] == '-' else t[2])
        piv = np.array([float(v) for v in t[3:6]])
        glow, n = int(t[6]) != 0, int(t[7])
        vox = np.array([[int(v) for v in lines[li + i].split()] for i in range(n)]).reshape(-1, 4)
        li += n
        lo = vox[:, :3].min(axis=0)
        hi = vox[:, :3].max(axis=0)
        g = np.zeros(hi - lo + 1, dtype=np.uint8)
        for x, y, z, c in vox:
            g[x - lo[0], y - lo[1], z - lo[2]] = b.color(f'C{c}', cols[c])
        ppiv = pivots[parent] if parent else origin
        b.part(pname, parent, g, piv - lo, piv - ppiv, glow=glow)
        pivots[pname] = piv
    return b.m


# ------------------------------------------------------------------------------------------
# Hero and villagers (Python generators)
# ------------------------------------------------------------------------------------------
def _skinned(args):
    """Runs a generator's classify over its grid. Returns the model dict."""
    which, mid, name, look = args
    if which == 'hero':
        import gen_hero_skel as g
        # Same grid as gen_hero_skel.build(), so every voxel lands where the game's mesh has it.
        lo, hi, V, bones, joints = np.array([-48, -60, 0]), np.array([48, 60, 254]), g.V, g.BONES, g.JOINTS
        pal = g.C
        classify = lambda p: g.classify(p, look or 0)  # noqa: E731
        source = 'Tools/gen_hero_skel.py' + (' (Leather Armor)' if look == 1 else '')
        kind = 'hero'
    else:
        import gen_npc_skel as g
        lo, hi, V, bones, joints = np.array([-62, -66, 0]), np.array([62, 66, 200]), g.V, g.BONES, g.JOINTS
        pal = dict(g.PAL)
        pal['Blush'] = (236, 150, 140)
        classify = lambda p: g.classify(p, look)  # noqa: E731
        source = f'Tools/gen_npc_skel.py ({name})'
        kind = 'npc'
    n = ((hi - lo) / V).astype(int) + 1
    vox = {}
    for i in range(n[0]):
        for j in range(n[1]):
            for k in range(n[2]):
                r = classify(lo + (np.array([i, j, k]) + 0.5) * V)
                if r:
                    cname, bone = r
                    if isinstance(bone, dict):
                        bone = max(bone.items(), key=lambda kv: kv[1])[0]
                    vox[(i, j, k)] = (cname, bone)
    b = Builder(mid, 'Hero (Leather Armor)' if mid == 'hero-leather' else name.replace('SK_NPC_', '').replace('SK_', ''), kind, source, V)
    bpos = {bn: np.array(p, float) for bn, _, p in bones}
    for bn, parent, p in bones:
        mine = [(ijk, c) for ijk, (c, bb) in vox.items() if bb == bn]
        if not mine:
            g_ = np.zeros((1, 1, 1), dtype=np.uint8)
            plo = np.round((bpos[bn] - lo) / V).astype(int)
        else:
            idx = np.array([ijk for ijk, _ in mine])
            plo, phi = idx.min(axis=0), idx.max(axis=0)
            g_ = np.zeros(phi - plo + 1, dtype=np.uint8)
            for (i, j, k), c in mine:
                if c.endswith('~'):
                    rgb = tuple(int(v * 0.76) for v in pal[c[:-1]])
                    cname = c[:-1] + 'Shade'
                else:
                    rgb, cname = pal[c], c
                g_[i - plo[0], j - plo[1], k - plo[2]] = b.color(cname, rgb)
        pivot = (bpos[bn] - lo) / V - plo
        offset = (bpos[bn] - (bpos[parent] if parent else 0)) / V
        b.part(bn, parent, g_, pivot, offset)
    # A joint's blend distance is measured in 3D ('p', the default) or along z only ('z').
    b.m['joints'] = [dict(a=j[0], b=j[1], at=[round(float(v), 3) for v in j[2]], r=float(j[3]), mode=(j[4] if len(j) > 4 else 'p'))
                     for j in joints]
    return b.m


def skinned_jobs(wanted):
    jobs = []
    if not wanted or 'hero' in wanted:
        jobs.append(('hero', 'hero', 'SK_Hero', 0))
    if not wanted or 'hero-leather' in wanted:
        jobs.append(('hero', 'hero-leather', 'SK_Hero_Leather', 1))
    import gen_npc_skel as g
    for name, look in g.looks():
        mid = name.replace('SK_NPC_', 'npc-').lower()
        if not wanted or mid in wanted:
            jobs.append(('npc', mid, name, look))
    return jobs


# ------------------------------------------------------------------------------------------
def main():
    out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, 'library')
    wanted = set(sys.argv[2:])
    os.makedirs(out, exist_ok=True)
    anims = json.load(open(os.path.join(HERE, 'anims.json')))
    models = []
    dumps = run_cpp_enemies(wanted)
    for e in CPP_ENEMIES:
        if e[0] in dumps:
            models.append(build_cpp_enemy(e, dumps[e[0]]))
    if not wanted or 'snapper' in wanted:
        models.append(build_cmvox('snapper', 'Giant Crystal Snapper', os.path.join(ROOT, 'Content', 'Models', 'Snapper.cmvox'), 7.0))
    jobs = skinned_jobs(wanted)
    if jobs:
        with mp.Pool() as pool:
            models += pool.map(_skinned, jobs)
    for m in models:
        key = m['id'] if m['id'] in anims else ('npc' if m['kind'] == 'npc' else ('hero' if m['kind'] == 'hero' else None))
        m['animations'] = anims.get(key, {}) if key else {}
        path = os.path.join(out, m['id'] + '.cmmodel.json')
        with open(path, 'w') as f:
            json.dump(m, f, separators=(',', ':'))
        nv = sum(1 for _ in m['parts'])
        print(f'{m["id"]:16s} {nv:3d} parts  {os.path.getsize(path) // 1024:4d} KB  -> {path}')


if __name__ == '__main__':
    main()
