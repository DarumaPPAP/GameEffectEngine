"""配布用の作例07・08を標準ライブラリだけで生成する。出力は独立した作品フォルダ。"""
import json
from math import atan2, cos, exp, floor, hypot, pi, sin
from pathlib import Path
import random
from struct import pack
import sys
import zlib


def chunk(kind, data):
    return pack(">I", len(data)) + kind + data + pack(">I", zlib.crc32(kind + data))


def png(path, width, height, sample):
    rows = bytearray()
    for y in range(height):
        rows.append(0)
        for x in range(width):
            rows.extend(max(0, min(255, round(255 * v))) for v in sample((x + .5) / width, (y + .5) / height))
    header = pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0)
    path.write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header) +
                     chunk(b"IDAT", zlib.compress(rows)) + chunk(b"IEND", b""))


def plume(u, v):
    frame = floor(u * 4) + floor(v * 2) * 4
    x = (u * 4 % 1) * 2 - 1
    y = (v * 2 % 1) * 2 - 1
    phase = frame * pi / 4
    x += .1 * sin(phase + y * 6)
    radius = hypot(1.25 * x, y)
    swirl = sin(5 * atan2(y, x) + 7 * radius + phase) * sin(10 * y - 2 * phase)
    heat = max(0, 1 - radius * (1.14 + .24 * swirl + .12 * sin(phase)))
    return (1, .25 + .85 * heat, .03 + heat ** 2, min(1, 1.9 * heat))


def lattice(u, v):
    a = abs(sin(pi * (u * 12 + v * 6)))
    b = abs(sin(pi * (u * 12 - v * 6)))
    line = exp(-65 * min(a, b) ** 2)
    return (.1 + .7 * line, .55 + .45 * line, 1, .2 + .75 * line)


def layer(key, name, size, shape, color):
    return dict(id=key, name=name, visible=True, start=0, end=2,
                transform=dict(position=[0, 0, 0], rotation=[0, 0, 0], scale=[size] * 3),
                emit=dict(mode="single"),
                motion=dict(acceleration=[0, 0, 0], drag=0, spin=[0, 0, 0], amplitude=0, frequency=0),
                shape=shape, surface=dict(color=color, opacity=1, emission=1, blend="alpha",
                                          uvSpeed=[0, 0], uvSpin=0), tracks=[])


def burst(count, speeds):
    return dict(mode="burst", count=count, life=[1.2, 1.8], speed=speeds, region=dict(kind="point"),
                direction="radial", space="world")


def track(target, field, points):
    target["tracks"].append(dict(property=field, axis="seconds",
        keys=[dict(id=f'{target["id"]}-{i}', time=t, value=value, interpolation="linear")
              for i, (t, value) in enumerate(points)]))


def save(folder, name, layers):
    assets = [dict(id=p.stem, name=p.name, kind="mesh" if p.suffix == ".obj" else "image",
                   path="assets/" + p.name) for p in sorted((folder / "assets").iterdir())]
    doc = dict(version=1, id=folder.name.lower(), name=name, duration=2, fps=60, resolution=[1920, 1080],
               seed=42, assets=assets, layers=layers)
    (folder / (folder.name + ".gee.json")).write_text(json.dumps(doc, ensure_ascii=False, indent=2) + "\n",
                                                     encoding="utf-8")


def explosion(folder):
    assets = folder / "assets"
    assets.mkdir(parents=True)
    png(assets / "plume.png", 512, 256, plume)
    png(assets / "fade.png", 128, 128, lambda u, v: (1 - hypot(2 * u - 1, 2 * v - 1), 0, 0, 1))
    fire = layer("fire", "炎", 1.45, dict(kind="plane", facing="camera", stretch=1), [1, .83, .42])
    fire["surface"].update(image="plume", sheet=dict(columns=4, rows=2, start=0, count=8, fps=8, loop=True),
                           blend="add", emission=2.8)
    track(fire, "surface.opacity", [(0, .4), (.12, 1), (.85, .8), (1.6, 0)])
    smoke = layer("smoke", "煙", 2.25, fire["shape"], [.45, .41, .38])
    smoke["surface"].update(image="plume", mask="fade", uvSpin=25,
                            sheet=dict(columns=4, rows=2, start=2, count=6, fps=5, loop=False))
    smoke["transform"]["position"][1] = .28
    track(smoke, "transform.position.y", [(0, .12), (2, .78)])
    sparks = layer("sparks", "火花", .025, dict(kind="plane", facing="velocity", stretch=5), [1, .38, .05])
    sparks["emit"] = burst(72, [24, 124])
    sparks["motion"]["acceleration"][1] = -90
    sparks["surface"].update(blend="add", emission=2)
    save(folder, "炎・煙・爆発", [fire, sparks, smoke])


def barrier(folder):
    assets = folder / "assets"
    assets.mkdir(parents=True)
    png(assets / "lattice.png", 512, 256, lattice)
    rng = random.Random(23)
    png(assets / "noise.png", 256, 128, lambda u, v: (
        .5 + .23 * sin(4 * pi * u + 4 * v) + .2 * cos(8 * pi * (u - v)) + .1 * rng.uniform(-1, 1), 0, 0, 1))
    (assets / "shard.obj").write_text("""o shard
v -0.45 -0.3 0.25
v 0.35 -0.4 0.25
v 0.1 0.9 0
v 0 -0.3 -0.4
vt 0 0
vt 1 0
vt 0.5 1
vt 0.5 0.2
f 1/1 2/2 3/3
f 1/1 3/3 4/4
f 3/3 2/2 4/4
f 1/1 4/4 2/2
""", encoding="ascii")
    shield = layer("shield", "バリア", 1.85, dict(kind="sphere"), [1, 1, 1])
    shield["surface"].update(image="lattice", uvSpeed=[.14, .05],
                             dissolve=dict(noise="noise", threshold=.27, edge=.065, edgeColor=[.4, 1, .95]))
    track(shield, "surface.dissolve.threshold", [(.35, .08), (1.75, 1)])
    shards = layer("shards", "破片", .125, dict(kind="mesh", asset="shard"), [.15, .76, 1])
    shards["emit"] = burst(28, [10, 24])
    shards["motion"].update(acceleration=[0, -39, 0], spin=[160, 85, 280])
    save(folder, "バリア・破片", [shield, shards])


if __name__ == "__main__":
    root = Path(sys.argv[1])
    explosion(root / "Explosion")
    barrier(root / "Barrier")
