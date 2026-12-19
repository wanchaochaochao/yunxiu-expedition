"""Separate the Taiwei fascia in the packaged YVR1 only. Source assets stay immutable."""
import mmap
import os
from pathlib import Path
import shutil
import struct
import subprocess
import sys

# Local X half-width, Z half-depth (ridge is centred on Z=-8), segments.
TIERS = ((78., 36.5, 170, 80), (73.5, 32.5, 160, 72), (68.5, 29., 150, 64))
MODEL = (1., 0., 0., -215., 0., 1., 0., 206., 0., 0., 1., -550.)
LIFT = 0.006  # m, inside the 10 mm conservative padding of the mobile cluster boxes
STRIDE = 24
PRIM = struct.Struct('<4I4f8I')


def trim_positions(data):
    magic, nv, ni, np, nt, nm = struct.unpack_from('<4s5I', data)
    indices = 24 + STRIDE * nv
    table = indices + 4 * ni
    transforms = table + PRIM.size * np
    if magic != b'YVR1' or len(data) != transforms + 48 * (nt + nm):
        raise ValueError('Unrecognized YVR1 layout')
    updates = {}
    for i in range(np):
        start, material, model, copies, _, _, _, radius, first, count, *_ = PRIM.unpack_from(data, table+i*64)
        if copies != 1 or not 85 < radius < 90 or material not in (4, 8):
            continue
        if struct.unpack_from('<12f', data, transforms+48*model) != MODEL:
            continue
        # The two ribbons are separate quads. Their outer planes coincide
        # with the lacquer board, and the double-sided normals point inward
        # on some faces. Move from the ridge out, not along vertex normals.
        height = .29 if material == 4 else .32
        hits, other = {}, set()
        counts = [[0]*4 for _ in TIERS]
        for j in range(first, first+count, 3):
            tri = struct.unpack_from('<3I', data, indices+j*4)
            v = [struct.unpack_from('<3f', data, 24+STRIDE*(start+k)) for k in tri]
            if not any(a[0] == b[0] and a[2] == b[2] and abs(abs(a[1]-b[1])-height) < 1e-4
                       for a, b in zip(v, v[1:]+v[:1])):
                other.update(tri)
                continue
            for t, (w, d, _, _) in enumerate(TIERS):
                faces = ((0, -w), (0, w), (2, -8-d), (2, -8+d))
                face = next((q for q, (axis, pos) in enumerate(faces)
                             if all(abs(pt[axis]-pos) < 1e-4 for pt in v)), None)
                if face is None:
                    continue
                counts[t][face] += 1
                for k, (x, _, z) in zip(tri, v):
                    # Offset both axes of both duplicated corner vertices.
                    if abs(abs(x)-w) < 1e-4:
                        x += LIFT if x > 0 else -LIFT
                    if abs(abs(z+8)-d) < 1e-4:
                        z += LIFT if z > -8 else -LIFT
                    hits[k] = (x, z)
                break
            else:
                other.update(tri)
        expected = [[side, side, front, front] for _, _, front, side in TIERS]
        if counts != expected or hits.keys() & other or len(hits) != 2784:
            raise ValueError(f'Unexpected Taiwei fascia topology for material {material}: {counts}')
        updates.update({start+k: p for k, p in hits.items()})
    if len(updates) != 5568:
        raise ValueError('Missing Taiwei fascia bands')
    return updates


def pack(source, target):
    # Never write through a hard link to the shared cache.
    with source.open('rb') as f, mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ) as data:
        updates = trim_positions(data)
    with target.open('xb'):
        pass
    try:
        if sys.platform == 'darwin':
            target.unlink()
            if subprocess.run(['cp', '-c', str(source), str(target)]).returncode:
                shutil.copyfile(source, target)
        else:
            shutil.copyfile(source, target)
        if os.path.samefile(source, target):
            raise ValueError('Refusing to overwrite cached map')
        with target.open('r+b') as f, mmap.mmap(f.fileno(), 0) as data:
            for index, (x, z) in updates.items():
                pos = 24 + STRIDE * index
                struct.pack_into('<f', data, pos, x)
                struct.pack_into('<f', data, pos+8, z)
        print(f'Taiwei fascia: {len(updates)} vertices separated by {LIFT*1000:g} mm')
    except BaseException:
        target.unlink(missing_ok=True)
        raise


if __name__ == '__main__':
    pack(Path(sys.argv[1]), Path(sys.argv[2]))
