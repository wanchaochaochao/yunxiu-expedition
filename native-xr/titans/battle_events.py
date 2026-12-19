"""Bake only the authored release cues, from the packaged Jinque GLB."""
import json
import math
from pathlib import Path
import struct
import sys


def read(path):
    with open(path, 'rb') as glb:
        glb.seek(12)
        size, kind = struct.unpack('<I4s', glb.read(8))
        if kind != b'JSON':
            raise ValueError('Missing GLB JSON chunk')
        return json.loads(glb.read(size))


def bake(path):
    data = read(path)
    barrage = data['extras']['barrage']
    joints = [data['nodes'][i]['name'] for i in data['skins'][0]['joints']]
    palms = [f'Palm_{side}{i}' for side in 'RL' for i in range(3)]
    # battle.hpp uses contiguous elbow/finger/claw subtrees on this rig.
    if len(joints) != 127 or joints[2:4] != ['Heart', 'Head'] or joints[76:79] != ['Wheel', 'Halo', 'Sun']:
        raise ValueError('Unexpected Jinque skeleton')
    for i, name in enumerate(palms):
        if joints[4 + 8*i] != name.replace('Palm', 'Shoulder') or joints[6 + 8*i] != name:
            raise ValueError('Unexpected Jinque arm hierarchy')
    if len(barrage['shots']) != 90 or barrage['fps'] <= 0:
        raise ValueError('Unexpected Jinque salvo layout')
    for shot in barrage['shots']:
        fields = [shot['frame']/barrage['fps'], shot['arc'], shot['radius']]
        if not all(map(math.isfinite, fields)) or fields[-1] <= 0:
            raise ValueError('Invalid Jinque release')
        yield '{' + str(palms.index(shot['palm'])) + ', ' + ','.join(f'{f:.10f}f' for f in fields) + '},'


if __name__ == '__main__':
    Path(sys.argv[2]).write_text('\n'.join(bake(sys.argv[1])) + '\n')
