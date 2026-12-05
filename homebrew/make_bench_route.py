"""Benchmark route for the before/after comparison: four 360-degree orbits over towns (constant, full-view load) and
one fly-through over Hyrule Field (streaming). Same format as UltraCam's route for bench_run.py."""
import json, math
from pathlib import Path
FOV = math.radians(50)

def look(eye, at):
    d = [a - e for a, e in zip(at, eye)]; n = math.sqrt(sum(c * c for c in d))
    return [round(c / n, 5) for c in d]

def orbit(name, c, radius, height, start_deg=0, secs=40, keys=9):
    ks = []
    for i in range(keys):
        a = math.radians(start_deg + 360 * i / (keys - 1))
        eye = [c[0] + radius * math.cos(a), c[1] + height, c[2] + radius * math.sin(a)]
        ks.append(dict(time=secs * i / (keys - 1), pos=[round(v, 2) for v in eye], forward=look(eye, [c[0], c[1] + 10, c[2]]),
                       up=[0, 1, 0], fov=round(FOV, 5)))
    return dict(name=name, player_start=list(c), keyframes=ks)

def flythrough(name, start, a, b, height, secs=40, keys=9):
    ks = []
    for i in range(keys):
        u = i / (keys - 1)
        eye = [a[0] + (b[0] - a[0]) * u, start[1] + height, a[1] + (b[1] - a[1]) * u]
        ahead = [eye[0] + (b[0] - a[0]), start[1], eye[2] + (b[1] - a[1])]
        ks.append(dict(time=secs * u, pos=[round(v, 2) for v in eye], forward=look(eye, ahead), up=[0, 1, 0], fov=round(FOV, 5)))
    return dict(name=name, player_start=list(start), keyframes=ks)

route = [   # start heights measured (probe2.py: Link dropped and read where he landed)
    orbit('Kakariko', (1817.0, 218.4, 988.0), 150, 55),
    orbit('Korok Forest', (411.0, 249.8, -2171.0), 130, 70),
    orbit('Hateno', (3545.0, 252.9, 2090.0), 180, 60),
    orbit('Plains', (865.0, 115.5, 811.1), 140, 45),
    flythrough('Hyrule Field', (339.0, 145.8, 1095.0), (339.0, 1095.0), (60.0, 760.0), 45),
]
json.dump(route, open(Path(__file__).resolve().parent / 'bench_route.json', 'w'), indent=1)
print(sum(r['keyframes'][-2]['time'] + 1.5 * (r['keyframes'][-1]['time'] - r['keyframes'][-2]['time']) for r in route), 's of flight')
