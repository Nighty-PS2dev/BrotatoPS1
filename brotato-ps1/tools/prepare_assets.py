#!/usr/bin/env python3
"""Prepara los assets base-game de Brotato (carpeta BrotatoSC del repo del port
PS3) para el port de PS1.

Genera archivos .bin crudos con esta cabecera (little endian):
    u16 w, u16 h, u16 fmt, u16 reservado
    fmt 0 = píxeles RGBA8888 (u32, valor 0xAARRGGBB, mismo layout que el port PS3)
    fmt 1 = píxeles RGB555 (u16, formato VRAM de PS1: 0bbbbbgggggrrrrr)

El fondo del título se compone a partir de las 6 capas originales del juego
(mismo orden que el prepare_assets.py del port PS3) a 320x240.
Solo se usan rutas del juego base: cualquier ruta con DLC se rechaza.
"""

import argparse
import glob
import os
import struct
import sys

from PIL import Image

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
PROJECT_DIR = os.path.dirname(SCRIPT_DIR)
DEFAULT_SRC = os.path.normpath(
    os.path.join(PROJECT_DIR, "..", "brotato-ps3", "BrotatoSC")
)

SCREEN_W, SCREEN_H = 320, 240

# (nombre_de_entrada, ruta_relativa, ancho, alto, fmt)
SPRITES = [
    ("potato",    "entities/units/player/potato.png", 52, 52, 0),
    ("legs",      "entities/units/player/legs.png", 32, 16, 0),
    ("babyalien", "entities/units/enemies/crash_zone/basic/baby_alien/baby_alien.png", 26, 26, 0),
    ("chaser",    "entities/units/enemies/crash_zone/basic/chaser/chaser.png", 26, 26, 0),
    ("bruiser",   "entities/units/enemies/crash_zone/basic/bruiser/bruiser.png", 32, 32, 0),
    ("pistol",    "weapons/ranged/pistol/pistol.png", 22, 22, 0),
    ("bullet0",   "projectiles/bullet/frame0000.png", 10, 10, 0),
    ("bullet1",   "projectiles/bullet/frame0001.png", 10, 10, 0),
    ("matui",     "items/materials/material_ui.png", 16, 16, 0),
    ("coffee",    "items/all/00_base_game/coffee/coffee_icon.png", 44, 44, 0),
    ("helmet",    "items/all/00_base_game/helmet/helmet_icon.png", 44, 44, 0),
    ("cake",      "items/all/00_base_game/cake/cake_icon.png", 44, 44, 0),
    ("keycross",  "ui/menus/global/key_ps_cross.png", 24, 24, 0),
    ("keycircle", "ui/menus/global/key_ps_circle.png", 24, 24, 0),
    ("logo",      "ui/menus/title_screen/title_screen_background/ui_logo.png", 144, 42, 0),
    # Estructuras y fruta (Fase 3b-5), assets del juego original
    ("tree_str",  "entities/units/neutral/tree.png", 32, 32, 0),
    ("turret_str", "items/all/00_base_game/turret/turret_icon.png", 32, 32, 0),
    ("bot_str",   "entities/units/pet/bot_o_mine/bot_o_mine.png", 32, 32, 0),
    ("wasp_str",  "items/all/00_base_game/clockwork_wasp/clockwork_wasp_icon.png", 32, 32, 0),
    ("mine_str",  "items/all/00_base_game/landmines/landmines_icon.png", 24, 24, 0),
    ("fruit",     "items/consumables/fruit/fruit.png", 20, 20, 0),
] + [
    ("mat%d" % i, "items/materials/material_%04d.png" % i, 14, 14, 0)
    for i in range(11)
]

TITLE_LAYERS = [
    "ui/menus/title_screen/title_screen_background/splash_art_bg.png",
    "ui/menus/title_screen/title_screen_background/splash_art_mist_back.png",
    "ui/menus/title_screen/title_screen_background/splash_art_mist_mid.png",
    "ui/menus/title_screen/title_screen_background/splash_art_brotato.png",
    "ui/menus/title_screen/title_screen_background/splash_art_mist_front.png",
    "ui/menus/title_screen/title_screen_background/splash_art_post_processing.png",
]

SHOP_BG = "ui/menus/shop/crash_zone_background.png"


def die(msg):
    print("error: " + msg, file=sys.stderr)
    sys.exit(1)


def load_rgba(src, rel):
    path = os.path.join(src, rel)
    if not os.path.isfile(path):
        die("no existe: " + path)
    lowered = rel.lower()
    if "dlc" in lowered.split("/"):
        die("asset de DLC detectado (excluido a pedido): " + rel)
    return Image.open(path).convert("RGBA")


def short_name(name):
    """Nombres LZP limitados a 15 chars: >15 => 12 + hash djb2(8) hex.
    Debe coincidir EXACTAMENTE con assetShortName() en src/assets.cpp."""
    if len(name) <= 15:
        return name
    h = 5381
    for c in name.encode("ascii"):
        h = ((h << 5) + h + c) & 0xFF
    return name[:12] + "%02x" % h


def write_bin(outdir, name, img, fmt):
    w, h = img.size
    path = os.path.join(outdir, short_name(name) + ".bin")
    with open(path, "wb") as f:
        f.write(struct.pack("<HHHH", w, h, fmt, 0))
        if fmt == 0:
            r, g, b, a = img.split()
            # u32 LE con valor 0xAARRGGBB => en memoria: bytes [B, G, R, A]
            f.write(Image.merge("RGBA", (b, g, r, a)).tobytes())
        elif fmt == 2:
            # RGB555 con clave: alpha<128 => 0 (transparente); negro => 1
            rgba = img.convert("RGBA").tobytes()
            buf = bytearray(w * h * 2)
            j = 0
            for i in range(0, w * h * 4, 4):
                if rgba[i + 3] < 128:
                    v = 0
                else:
                    v = (rgba[i] >> 3) | ((rgba[i + 1] >> 3) << 5) | ((rgba[i + 2] >> 3) << 10)
                    if v == 0:
                        v = 1
                struct.pack_into("<H", buf, j, v)
                j += 2
            f.write(buf)
        else:
            px = img.convert("RGB").tobytes()
            buf = bytearray(w * h * 2)
            j = 0
            for i in range(0, w * h * 3, 3):
                r = px[i] >> 3
                g = px[i + 1] >> 3
                b = px[i + 2] >> 3
                struct.pack_into("<H", buf, j, r | (g << 5) | (b << 10))
                j += 2
            f.write(buf)
    return path


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--src", default=DEFAULT_SRC, help="carpeta BrotatoSC")
    ap.add_argument(
        "--out",
        default=os.path.join(PROJECT_DIR, "build", "assets_raw"),
        help="salida de archivos .bin",
    )
    args = ap.parse_args()

    if not os.path.isdir(args.src):
        die("no se encontró la fuente: " + args.src)
    os.makedirs(args.out, exist_ok=True)

    count = 0
    for name, rel, w, h, fmt in SPRITES:
        img = load_rgba(args.src, rel).resize((w, h), Image.LANCZOS)
        write_bin(args.out, name, img, fmt)
        count += 1

    # Enemigos de la Crash Zone (lista que genera extract_data.py).
    enemy_list = os.path.join(PROJECT_DIR, "build", "enemy_sprites.txt")
    if os.path.isfile(enemy_list):
        with open(enemy_list) as f:
            for line in f:
                rel = line.strip()
                if not rel:
                    continue
                key = os.path.basename(os.path.dirname(rel))
                img = load_rgba(args.src, rel).resize((32, 32), Image.LANCZOS)
                write_bin(args.out, "enemy_" + key, img, 0)
                count += 1

    # Íconos de items base-game (para las tarjetas del shop).
    for d in sorted(glob.glob(os.path.join(args.src, "items/all/00_base_game/*"))):
        icon = glob.glob(os.path.join(d, "*_icon.png"))
        if not icon:
            continue
        key = os.path.basename(d)
        img = Image.open(icon[0]).convert("RGBA").resize((32, 32), Image.LANCZOS)
        write_bin(args.out, "icon_" + key, img, 0)
        count += 1

    # Fondo del título: compone las 6 capas originales a 320x240 y baja a RGB555.
    layers = [
        load_rgba(args.src, rel).resize((SCREEN_W, SCREEN_H), Image.LANCZOS)
        for rel in TITLE_LAYERS
    ]
    comp = layers[0]
    for layer in layers[1:]:
        comp = Image.alpha_composite(comp, layer)
    write_bin(args.out, "titlebg", comp, 1)
    count += 1

    shop = load_rgba(args.src, SHOP_BG).resize((SCREEN_W, SCREEN_H), Image.LANCZOS)
    write_bin(args.out, "shopbg", shop, 1)
    count += 1

    # Pantalla de arranque original del juego (boot splash de Godot):
    # Blobfish Games en el centro + logo de Godot abajo a la derecha.
    splash = load_rgba(args.src, "splash.png").resize(
        (SCREEN_W, SCREEN_H), Image.LANCZOS)
    write_bin(args.out, "splash1", splash, 1)
    count += 1

    # Segunda splash: logo de NightyCraft200 (tools/nighty_logo.png).
    nighty_path = os.path.join(PROJECT_DIR, "tools", "nighty_logo.png")
    if os.path.isfile(nighty_path):
        nighty = Image.open(nighty_path).convert("RGB").resize(
            (SCREEN_W, SCREEN_H), Image.LANCZOS)
        write_bin(args.out, "splash2", nighty, 1)
        count += 1

    # Suelo real de la Crash Zone (TileSet ground_tiles: tiles_1.png,
    # celdas autotile de 64x64; la (2,3) es el relleno puro por priority).
    arena = load_rgba(args.src, "resources/tiles/tiles_1.png")  # nativo 192x256
    write_bin(args.out, "arena", arena, 1)
    count += 1
    # Tiles de zonas DLC (suelo por zona)
    for extra_name, extra_rel in (
            ("arena2", "dlcs/dlc_1/resources/tiles/tiles_0.png"),
            ("arena3", "resources/tiles/tiles_jungle_1.png")):
        if os.path.isfile(os.path.join(args.src, extra_rel)):
            write_bin(args.out, extra_name, load_rgba(args.src, extra_rel), 1)
            count += 1

    # Armas: wp_<key> = sprite de mundo (lado max 24px, sin escalar si ya es chico),
    # wi_<key> = icono 32x32 para el HUD y las tarjetas del shop.
    wlist = os.path.join(PROJECT_DIR, "build", "weapon_assets.txt")
    if os.path.isfile(wlist):
        with open(wlist) as f:
            for line in f:
                if "|" not in line:
                    continue
                prefix, rel = line.strip().split("|", 1)
                if not rel:
                    continue
                img = load_rgba(args.src, rel)
                if prefix == "wp":
                    w0, h0 = img.size
                    if max(w0, h0) > 24:
                        sc = 24.0 / max(w0, h0)
                        img = img.resize((max(1, int(w0 * sc)), max(1, int(h0 * sc))), Image.LANCZOS)
                elif prefix == "ws":
                    img = img.resize((16, 16), Image.LANCZOS)  # selector de armas */
                else:
                    img = img.resize((32, 32), Image.LANCZOS)
                wkey = os.path.basename(os.path.dirname(rel))
                write_bin(args.out, prefix + "_" + wkey, img, 0)
                count += 1

    # Iconos de personaje (ci_<key>,32x32) para la pantalla de selección.
    clist = os.path.join(PROJECT_DIR, "build", "character_assets.txt")
    if os.path.isfile(clist):
        with open(clist) as f:
            for line in f:
                if "|" not in line:
                    continue
                prefix, rel = line.strip().split("|", 1)
                if not rel:
                    continue
                img = load_rgba(args.src, rel).resize((32, 32), Image.LANCZOS)
                ckey = os.path.basename(os.path.dirname(rel))
                write_bin(args.out, "ci_" + ckey, img, 0)
                count += 1

    # Aspecto en partida (pl_<key>, 52x52): cuerpo potato + capas del
    # personaje, generado por tools/build_char_layers.py.
    blist = os.path.join(PROJECT_DIR, "build", "char_body_assets.txt")
    if os.path.isfile(blist):
        with open(blist) as f:
            for line in f:
                if "|" not in line:
                    continue
                name, rel = line.strip().split("|")[1:3]
                img = Image.open(os.path.join(PROJECT_DIR, rel)).convert("RGBA")
                write_bin(args.out, name, img, 2)
                count += 1

    # Iconos de mascota (pt_<key>,32x32) para Beast Master.
    plist = os.path.join(PROJECT_DIR, "build", "pet_assets.txt")
    if os.path.isfile(plist):
        with open(plist) as f:
            for line in f:
                if "|" not in line:
                    continue
                prefix, rel = line.strip().split("|", 1)
                if not rel:
                    continue
                img = load_rgba(args.src, rel).resize((32, 32), Image.LANCZOS)
                pkey = os.path.basename(os.path.dirname(rel))
                write_bin(args.out, "pt_" + pkey, img, 0)
                count += 1

    total = 0
    for fn in sorted(os.listdir(args.out)):
        if fn.endswith(".bin"):
            total += os.path.getsize(os.path.join(args.out, fn))
    print("OK: %d assets en %s (%d bytes crudos)" % (count, args.out, total))


if __name__ == "__main__":
    main()
