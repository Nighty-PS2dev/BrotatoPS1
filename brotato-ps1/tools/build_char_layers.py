#!/usr/bin/env python3
"""Compone el aspecto en partida de cada personaje (cuerpo potato + capas).

Igual que el original (player.gd): el cuerpo potato y las item_appearances
del personaje (tres/cuatro capas: ojos, boca, sombrero...) se superponen en
orden de profundidad. Las capas con depth < -1 van detras del cuerpo.
Las capas de piernas (LEG_LEFT/LEG_RIGHT) se omiten: en PS1 no se animan.

Salida:
  build/char_body/pl_<key>.png   RGBA 52x52 (aspecto en partida)
  build/char_body_assets.txt     lineas "pl|pl_<key>|build/char_body/pl_<key>.png"
Uso: python3 tools/build_char_layers.py <ruta_BrotatoSC> [tam]
"""
import glob
import os
import re
import sys

from PIL import Image

PROJECT_DIR = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
POSITION_LEG_LEFT = 18
POSITION_LEG_RIGHT = 19


def parse_ext(text):
    ext = {}
    for m in re.finditer(r'\[ext_resource path="res://([^"]+)"[^\]]*id=(\d+)\]', text):
        ext[m.group(2)] = m.group(1)
    return ext


def load_layer(src, tres_rel):
    """Lee un item_appearance .tres -> (png, position, depth)."""
    text = open(os.path.join(src, tres_rel), encoding="utf-8").read()
    ext = parse_ext(text)
    sm = re.search(r"sprite = ExtResource\(\s*(\d+)\s*\)", text)
    if not sm or sm.group(1) not in ext:
        return None
    pos = re.search(r"position = (\d+)", text)
    depth = re.search(r"depth = (-?[\d.]+)", text)
    return (ext[sm.group(1)],
            int(pos.group(1)) if pos else 0,
            float(depth.group(1)) if depth else 1.0)


def character_dirs(src):
    dirs = {}
    for root in ("items/characters", "dlcs/dlc_1/characters"):
        for d in sorted(glob.glob(os.path.join(src, root, "*"))):
            if os.path.isdir(d):
                dirs[os.path.basename(d)] = os.path.relpath(d, src)
    return dirs


def main():
    if len(sys.argv) < 2:
        print(__doc__)
        return 1
    src = sys.argv[1]
    size = int(sys.argv[2]) if len(sys.argv) > 2 else 52
    out_dir = os.path.join(PROJECT_DIR, "build", "char_body")
    os.makedirs(out_dir, exist_ok=True)
    body_png = os.path.join(src, "entities/units/player/potato.png")
    body = Image.open(body_png).convert("RGBA")

    lines = []
    count = 0
    for key, rel_dir in sorted(character_dirs(src).items()):
        data = os.path.join(src, rel_dir, key + "_data.tres")
        if not os.path.isfile(data):
            continue
        text = open(data, encoding="utf-8").read()
        ext = parse_ext(text)
        m = re.search(r"item_appearances = \[(.*?)\]", text, re.S)
        ids = re.findall(r"ExtResource\(\s*(\d+)\s*\)", m.group(1)) if m else []

        layers = []
        for i in ids:
            rel = ext.get(i)
            if not rel or not rel.endswith(".tres"):
                continue
            layer = load_layer(src, rel)
            if layer is None or layer[1] in (POSITION_LEG_LEFT, POSITION_LEG_RIGHT):
                continue
            layers.append(layer)

        canvas = Image.new("RGBA", body.size, (0, 0, 0, 0))
        behind = sorted([l for l in layers if l[2] < -1], key=lambda l: l[2])
        front = sorted([l for l in layers if l[2] >= -1], key=lambda l: l[2])
        for png_rel, _pos, _depth in behind:
            canvas.alpha_composite(Image.open(os.path.join(src, png_rel)).convert("RGBA"))
        canvas.alpha_composite(body)
        for png_rel, _pos, _depth in front:
            canvas.alpha_composite(Image.open(os.path.join(src, png_rel)).convert("RGBA"))

        name = "pl_" + key
        small = canvas.resize((size, size), Image.LANCZOS)
        rel_out = os.path.join("build", "char_body", name + ".png")
        small.save(os.path.join(PROJECT_DIR, rel_out))
        lines.append("pl|%s|%s" % (name, rel_out))
        count += 1

    with open(os.path.join(PROJECT_DIR, "build", "char_body_assets.txt"), "w") as f:
        f.write("\n".join(lines) + "\n")
    print("personajes compuestos: %d" % count)
    return 0


if __name__ == "__main__":
    sys.exit(main())
