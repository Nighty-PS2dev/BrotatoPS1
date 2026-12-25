#!/usr/bin/env python3
# Empaqueta los 3 VAG de musica en build/music_pack.bin (crudo, sin LZP:
# el ADPCM ya esta comprimido y el LZP no ahorra nada, solo ocupaba mas).
# Formato: 4 offsets u32 LE (inicio de cada pista + fin) + VAGs pegados.
# Si faltan los VAG, se regeneran con make_audio.py.
import os
import struct
import subprocess
import sys

BASE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
RAW = os.path.join(BASE, "build", "audio_raw")
NAMES = ("mu_menu", "mu_shop", "mu_battle")

if not all(os.path.exists(os.path.join(RAW, n + ".vag")) for n in NAMES):
    subprocess.check_call([sys.executable, os.path.join(BASE, "tools", "make_audio.py")])

raws = []
for n in NAMES:
    with open(os.path.join(RAW, n + ".vag"), "rb") as f:
        raws.append(f.read())

offs = []
pos = 16
offs.append(pos)
for r in raws:
    pos += len(r)
    offs.append(pos)

out_path = os.path.join(BASE, "build", "music_pack.bin")
with open(out_path, "wb") as f:
    f.write(struct.pack("<4I", *offs))
    for r in raws:
        f.write(r)
print("music_pack.bin", os.path.getsize(out_path), "B offsets", offs)
