#!/usr/bin/env python3
"""
extract_data.py — extrae datos REALES de BrotatoSC/ (Godot) a C++.

Salidas:
  src/data_gen.h / src/data_gen.cpp
    - oleadas 1-20 de la Crash Zone (grupos, timings, unidades)
    - stats de todos los enemigos usados por esas oleadas
    - items base-game (tier, precio, efectos) — sin DLC
    - mejoras de nivel (upgrades) por tier
  build/enemy_sprites.txt — rutas de sprites de enemigos para prepare_assets.py

Uso: python3 tools/extract_data.py [ruta/BrotatoSC]
"""
import os
import re
import sys
import glob

# ----------------------------------------------------------------- utilidades

def parse_tres(path):
    """Devuelve (ext: {id: path}, props: {key: valor_cru}) de un .tres."""
    ext, props = {}, {}
    with open(path, "r", encoding="utf-8", errors="replace") as f:
        in_resource = False
        for line in f:
            line = line.rstrip("\n")
            m = re.match(r'\[ext_resource path="([^"]+)"[^]]*id=(\d+)\]', line)
            if m:
                ext[int(m.group(2))] = m.group(1)
                continue
            if line.strip().startswith("[resource"):
                in_resource = True
                continue
            if in_resource and "=" in line and not line.startswith(" "):
                k, v = line.split("=", 1)
                props[k.strip()] = v.strip()
    return ext, props


def res_path(ext, raw):
    """'ExtResource( 3 )' -> ruta res://..."""
    m = re.match(r"ExtResource\(\s*(\d+)\s*\)", raw)
    if not m:
        return None
    p = ext.get(int(m.group(1)))
    return p[6:] if p and p.startswith("res://") else p  # quitar res://


def res_list(ext, raw):
    """'[ ExtResource( 1 ), ExtResource( 2 ) ]' -> [ruta, ...]"""
    ids = re.findall(r"ExtResource\(\s*(\d+)\s*\)", raw)
    out = []
    for i in ids:
        p = ext.get(int(i))
        if p:
            out.append(p[6:] if p.startswith("res://") else p)
    return out


def prop_num(props, key, default=0.0):
    v = props.get(key)
    if v is None:
        return default
    try:
        return float(v)
    except ValueError:
        return default


def prop_str(props, key, default=""):
    v = props.get(key, default)
    if v.startswith('"') and v.endswith('"'):
        return v[1:-1]
    return v


def prop_bool(props, key, default="false"):
    return props.get(key, default).strip() == "true"


def parse_effect(ep_props):
    """(key, value, sign, custom_key, storage, value2, chance, interval,
    reset_flag) de un efecto .tres (chance/interval/reset_on_hit son de
    subclases: riposte, medikit, heal_on_dodge...)"""
    return (prop_str(ep_props, "key", ""),
            int(prop_num(ep_props, "value", 0)),
            int(prop_num(ep_props, "effect_sign", 0)),
            prop_str(ep_props, "custom_key", ""),
            int(prop_num(ep_props, "storage_method", 0)),
            int(prop_num(ep_props, "value2", 0)),
            int(prop_num(ep_props, "chance", 0)),
            int(prop_num(ep_props, "interval", 0)),
            1 if prop_bool(ep_props, "reset_on_hit", "false") else 0)


def cf(v):
    t = repr(float(v))
    if "." not in t and "e" not in t:
        t += ".0"
    return t + "f"


def cesc(s):
    return '"' + s.replace("\\", "\\\\").replace('"', '\\"') + '"'


# ------------------------------------------------------------------- enemigos

def find_stats_path(scen_path):
    """Dada la ruta de un .tscn de enemigo, devuelve (stats.tres, radius)."""
    d = os.path.dirname(scen_path)
    base = os.path.splitext(os.path.basename(scen_path))[0]
    stats = os.path.join(d, base + "_stats.tres")
    if not os.path.exists(stats):
        cands = glob.glob(os.path.join(d, "*_stats.tres"))
        stats = cands[0] if cands else None
    radius = 20.0
    with open(scen_path, "r", encoding="utf-8", errors="replace") as f:
        for line in f:
            m = re.match(r"radius = ([\d.]+)", line)
            if m:
                radius = float(m.group(1))
                break
    return stats, radius


def load_enemy(scen_res_path, root):
    """Carga stats de un enemigo. Devuelve dict o None."""
    scen = os.path.join(root, scen_res_path)
    if not os.path.exists(scen):
        return None
    stats_path, radius = find_stats_path(scen)
    if not stats_path or not os.path.exists(stats_path):
        return None
    _, p = parse_tres(stats_path)
    key = os.path.basename(os.path.dirname(scen))
    sprite = os.path.join(os.path.dirname(scen), key + ".png")
    return {
        "key": key,
        "health": int(prop_num(p, "health", 1)),
        "health_inc": prop_num(p, "health_increase_each_wave", 1.0),
        "speed": int(prop_num(p, "speed", 300)),
        "speed_rand": int(prop_num(p, "speed_randomization", 0)),
        "damage": int(prop_num(p, "damage", 1)),
        "damage_inc": prop_num(p, "damage_increase_each_wave", 1.0),
        "attack_cd": prop_num(p, "attack_cd", 30.0),
        "value": int(prop_num(p, "value", 1)),
        "armor": int(prop_num(p, "armor", 0)),
        "armor_inc": prop_num(p, "armor_increase_each_wave", 0.0),
        "radius": radius,
        "sprite": sprite if os.path.exists(sprite) else "",
        "shooting": "shooting_attack" in open(scen, encoding="utf-8", errors="replace").read(),
        "base_drop": prop_num(p, "base_drop_chance", 0.01),
        "item_drop": prop_num(p, "item_drop_chance", 0.01),
        "always_drop": 1 if prop_bool(p, "always_drop_consumables") else 0,
        "min_tier": int(prop_num(p, "min_consumable_tier", 0)),
        "max_tier": int(prop_num(p, "max_consumable_tier", 0)),
    }


# --------------------------------------------------------------------- oleadas

def parse_group(path, root):
    ext, p = parse_tres(os.path.join(root, path))
    units = []
    for up in res_list(ext, p.get("wave_units_data", "[]")):
        uext, up_props = parse_tres(os.path.join(root, up))
        scene = res_path(uext, up_props.get("unit_scene", ""))
        if not scene:
            continue
        units.append({
            "enemy": os.path.basename(os.path.dirname(scene)),  # carpeta del enemigo
            "scene": scene,
            "min": int(prop_num(up_props, "min_number", 1)),
            "max": int(prop_num(up_props, "max_number", 1)),
            "chance": prop_num(up_props, "spawn_chance", 1.0),
        })
    return {
        "spawn_chance": prop_num(p, "spawn_chance", 1.0),
        "spawn_timing": prop_num(p, "spawn_timing", 1),
        "repeating": int(prop_num(p, "repeating", 999)),
        "interval": prop_num(p, "repeating_interval", 3),
        "reduce": prop_num(p, "reduce_repeating_interval", 0),
        "min_interval": prop_num(p, "min_repeating_interval", 1),
        "min_wave": int(prop_num(p, "min_wave", 0)),
        "max_wave": int(prop_num(p, "max_wave", 9999)),
        "is_horde": prop_bool(p, "is_horde"),
        "is_loot": prop_bool(p, "is_loot"),
        "is_neutral": prop_bool(p, "is_neutral"),
        "is_boss": prop_bool(p, "is_boss"),
        "prevent_horde": prop_bool(p, "prevent_if_horde"),
        "prevent_elite": prop_bool(p, "prevent_if_elite"),
        "units": units,
    }


def main():
    root = sys.argv[1] if len(sys.argv) > 1 else "../brotato-ps3/BrotatoSC"
    root = os.path.abspath(root)
    if not os.path.isdir(root):
        print("no existe BrotatoSC en", root)
        return 1

    zone_specs = [
        ("zone_1_crash", "zones/zone_1_crash/zone_crash_data.tres"),
        ("zone_2_abyss", "zones/zone_2_abyss/zone_abyss_data.tres"),
        ("zone_3_jungle", "zones/zone_3_jungle/zone_jungle_data.tres"),
    ]

    groups = []          # pool global de grupos
    waves = []           # por oleada: duración, max_enemies, idx de grupos
    enemies = {}         # key -> stats (orden de inserción = id numérico)
    enemy_order = []
    all_idx = []         # grupos "siempre presentes" (acumulado)
    zone_wave_off = []  # offset de oleadas por zona
    zone_all_off = []   # offset de all_groups por zona
    zone_names = []
    zone_elites = []   # por zona: [enemyIdx]
    zone_bosses = []   # por zona: [enemyIdx]
    zone_hordes = []   # por zona: [groupIdx plano]

    def add_enemy(scene_res):
        key = os.path.basename(os.path.dirname(scene_res))
        if key in enemies:
            return key
        e = load_enemy(scene_res, root)
        if e is None:
            print("  !! sin stats:", scene_res)
            enemies[key] = {"key": key, "health": 3, "health_inc": 2.0, "speed": 250,
                            "speed_rand": 0, "damage": 1, "damage_inc": 0.6,
                            "attack_cd": 30.0, "value": 1, "armor": 0, "armor_inc": 0.0,
                            "radius": 22.0, "sprite": "", "shooting": False,
                            "base_drop": 0.01, "item_drop": 0.01, "always_drop": 0,
                            "min_tier": 0, "max_tier": 0}
        else:
            enemies[key] = e
        enemy_order.append(key)
        return key

    def add_group(gpath):
        g = parse_group(gpath, root)
        # resuelve ids de enemigos ya cargados / carga nuevos
        for u in g["units"]:
            add_enemy(u["scene"])
        groups.append(g)
        return len(groups) - 1

    for zone_name, zone_rel in zone_specs:
        zone_path = os.path.join(root, zone_rel)
        if not os.path.isfile(zone_path):
            print(f"  !! sin zona: {zone_rel}")
            continue
        zext, zp = parse_tres(zone_path)
        wave_paths = res_list(zext, zp.get("waves_data", "[]"))
        all_paths = res_list(zext, zp.get("groups_data_in_all_waves", "[]"))
        horde_paths = res_list(zext, zp.get("horde_groups", "[]"))
        loot_paths = res_list(zext, zp.get("loot_alien_groups", "[]"))
        print(f"{zone_name}: oleadas:{len(wave_paths)} all:{len(all_paths)} "
              f"horde:{len(horde_paths)} loot:{len(loot_paths)}")
        zone_names.append(zone_name)

        # grupos "siempre presentes" de ESTA zona
        zone_all_off.append(len(all_idx))
        for p in all_paths:
            all_idx.append(add_group(p))
        horde_idx = []
        for p in horde_paths:
            horde_idx.append(add_group(p))
        zone_hordes.append(horde_idx)

        def pool_from_datas(key):
            out = []
            for dp in res_list(zext, zp.get(key, "[]")):
                dext, dp_props = parse_tres(os.path.join(root, dp))
                sp = res_path(dext, dp_props.get("scene", ""))
                if sp:
                    kk = add_enemy(sp)
                    out.append(enemy_order.index(kk))
            return out

        zone_elites.append(pool_from_datas("elites"))
        zone_bosses.append(pool_from_datas("bosses"))
        for p in loot_paths:
            add_group(p)

        zone_wave_off.append(len(waves))
        for wpath in wave_paths:
            wext, wp = parse_tres(os.path.join(root, wpath))
            gidx = [add_group(p) for p in res_list(wext, wp.get("groups_data", "[]"))]
            waves.append({
                "duration": int(prop_num(wp, "wave_duration", 60)),
                "max_enemies": int(prop_num(wp, "max_enemies", 100)),
                "spawn_holes": 1 if prop_bool(wp, "spawn_holes") else 0,
                "groups": gidx,
            })

    # ------------------------------------------------------------ escritura C++
    out_h = []
    out_c = []
    out_h.append("// GENERADO por tools/extract_data.py — NO editar a mano.\n")
    out_h.append("#pragma once\n\n")
    out_h.append("struct EffectDef { const char *key; const char *customKey; int value; int sign; int storage; int value2; int chance; int interval; int resetFlag; };\n")
    out_h.append("struct ItemDef { const char *id; const char *name; int tier, price, maxNb, effOff, effCount; };\n")
    out_h.append("struct UpgradeDef { const char *name; int tier, effOff, effCount; };\n")
    out_h.append("struct WUnitDef { const char *enemy; int minN, maxN; float chance; };\n")
    out_h.append("struct WGroupDef { float spawnTiming, interval, reduce, minInterval;\n")
    out_h.append("\tint repeating, minWave, maxWave, flags, unitCount, unitOff; };\n")
    out_h.append("struct WaveDef { int duration, maxEnemies, groupCount, groupOff, spawnHoles; };\n")
    out_h.append("struct EnemyDef { const char *key; int health, speed, speedRand, damage, value, armor;\n")
    out_h.append("\tfloat healthInc, damageInc, armorInc, attackCd, radius; int shooting; const char *sprite;\n\tfloat baseDrop, itemDrop; int alwaysDrop, minTier, maxTier; };\n\n")
    out_h.append("extern const EffectDef kGenEffects[];\nextern const int kGenEffectCount;\n")
    out_h.append("extern const ItemDef kGenItems[];\nextern const int kGenItemCount;\n")
    out_h.append("extern const UpgradeDef kGenUpgrades[];\nextern const int kGenUpgradeCount;\n")
    out_h.append("extern const WUnitDef kGenUnits[];\nextern const int kGenUnitCount;\n")
    out_h.append("extern const WGroupDef kGenGroups[];\nextern const int kGenGroupCount;\n")
    out_h.append("extern const WaveDef kGenWaves[];\nextern const int kGenWaveCount;\n")
    out_h.append("extern const int kGenWaveGroups[];\nextern const int kGenWaveGroupCount;\nextern const int kGenAllWaveGroups[];\nextern const int kGenAllWaveGroupCount;\n")
    out_h.append("extern const EnemyDef kGenEnemies[];\nextern const int kGenEnemyCount;\n")
    out_h.append("extern const int kGenFindEnemy(const char *key);\n")
    out_h.append("struct WeaponDef { const char *key; const char *name;\n")
    out_h.append("\tint tier, type, value, cooldown, damage;\n")
    out_h.append("\tfloat accuracy, critChance, critDmg;\n")
    out_h.append("\tint minRange, maxRange, knockback, nbProj;\n")
    out_h.append("\tfloat spread; int piercing, projSpeed;\n")
    out_h.append("\tfloat scaling; int attackType; int sets; };\n\n")
    out_h.append("extern const WeaponDef kGenWeapons[];\nextern const int kGenWeaponCount;\n")
    out_h.append("extern const int kGenFindWeapon(const char *key, int tier);\n")
    out_h.append("struct CharacterDef { const char *key; const char *name; int tier;\n")
    out_h.append("\tint effOff, effCount, startWeapon, startItem; };\n\n")
    out_h.append("extern const CharacterDef kGenCharacters[];\nextern const int kGenCharacterCount;\n")
    out_h.append("struct CharGainDef { int chr; const char *stat; int pct; };\n")
    out_h.append("struct CharClassBonusDef { int chr; int setBit; const char *stat; int value; };\n")
    out_h.append("struct CharScalingDef { int chr; const char *stat; int value; int nb; const char *scaled; int permOnly; };\n")
    out_h.append("extern const CharGainDef kGenCharGains[];\nextern const int kGenCharGainCount;\n")
    out_h.append("extern const CharClassBonusDef kGenCharClassBonuses[];\nextern const int kGenCharClassBonusCount;\n")
    out_h.append("extern const CharScalingDef kGenCharScalings[];\nextern const int kGenCharScalingCount;\n")
    out_h.append("struct SetBonusDef { int setIdx; int pieces; int effOff; int effCount; };\n")
    out_h.append("extern const SetBonusDef kGenSetBonuses[];\nextern const int kGenSetBonusCount;\nextern const int kGenSetCount;\n")
    out_h.append("struct WeaponDynDef { int weapon; int kind; const char *stat; int value; };\n")
    out_h.append("extern const WeaponDynDef kGenWeaponDyn[];\nextern const int kGenWeaponDynCount;\n")
    out_h.append("struct PetDef { const char *key; const char *name; };\n\n")
    out_h.append("extern const PetDef kGenPets[];\nextern const int kGenPetCount;\n")
    out_h.append("extern const int kGenZoneWaveOff[];\nextern const int kGenZoneAllOff[];\n")
    out_h.append("extern const char *const kGenZoneNames[];\nextern const int kGenZoneCount;\n")
    out_h.append("extern const int kGenZoneElites[];\nextern const int kGenZoneEliteOff[];\n")
    out_h.append("extern const int kGenZoneBosses[];\nextern const int kGenZoneBossOff[];\n")
    out_h.append("extern const int kGenZoneHordeGroups[];\nextern const int kGenZoneHordeOff[];\n")

    # ---- items + efectos
    eff_defs = []   # (key, value, sign)
    items = []
    item_dirs = (sorted(glob.glob(os.path.join(root, "items/all/00_base_game/*"))) +
                 sorted(glob.glob(os.path.join(root, "dlcs/dlc_1/items/*"))))
    for d in item_dirs:
        data = glob.glob(os.path.join(d, "*_data.tres"))
        if not data:
            continue
        ext, p = parse_tres(data[0])
        if not prop_bool(p, "can_be_looted", "true"):
            continue
        if prop_num(p, "minimum_difficulty", 0) > 0:
            continue
        effs = []
        for ep in res_list(ext, p.get("effects", "[]")):
            eext, ep_props = parse_tres(os.path.join(root, ep))
            _t = parse_effect(ep_props)
            if not _t[0]:
                continue
            effs.append(_t)
        eff_off = sum(len(e[2]) if False else 0 for e in [])  # placeholder
        items.append({
            "id": os.path.basename(d),
            "name": os.path.basename(d).replace("_", " ").upper(),
            "tier": int(prop_num(p, "tier", 0)),
            "price": int(prop_num(p, "value", 15)),
            "max_nb": int(prop_num(p, "max_nb", -1)),
            "effs": effs,
        })
    # aplanar efectos
    flat_eff = []
    for it in items:
        it["effOff"] = len(flat_eff)
        it["effCount"] = len(it["effs"])
        flat_eff.extend(it["effs"])

    # ---- upgrades
    upgrades = []
    flat_up_eff = []
    for stat_dir in sorted(glob.glob(os.path.join(root, "items/upgrades/*"))):
        if not os.path.isdir(stat_dir):
            continue
        for tier_dir in sorted(glob.glob(os.path.join(stat_dir, "*"))):
            if not os.path.isdir(tier_dir):
                continue
            for data in sorted(glob.glob(os.path.join(tier_dir, "*_data.tres"))):
                ext, p = parse_tres(data)
                effs = []
                for ep in res_list(ext, p.get("effects", "[]")):
                    eext, ep_props = parse_tres(os.path.join(root, ep))
                    _t = parse_effect(ep_props)
                    if _t[0]:
                        effs.append(_t)
                u_off = len(flat_up_eff)
                flat_up_eff.extend(effs)
                upgrades.append({
                    "name": os.path.basename(stat_dir).replace("_", " ").upper(),
                    "tier": int(prop_num(p, "tier", 0)),
                    "effOff": u_off, "effCount": len(effs),
                })

    # fusionar efectos de mejoras en el pool unico kGenEffects (sus effOff
    # apuntaban a flat_up_eff, que nunca se volcaba: las mejoras de nivel
    # leian efectos de los primeros items)
    _up_base = len(flat_eff)
    for _u in upgrades:
        _u["effOff"] += _up_base
    flat_eff.extend(flat_up_eff)

    # ---- sets de armas: bits por set (17 sets). Los 7 originales conservan
    # su bit (naval=64 se usa hardcodeado en game.cpp); el resto sigue.
    SET_ORDER = ["set_unarmed", "set_ethereal", "set_medical", "set_tool",
                 "set_precise", "set_primitive", "set_naval"]
    SET_BITS = {_sid: (1 << _i) for _i, _sid in enumerate(SET_ORDER)}
    _set_files = {}
    for _sf in sorted(glob.glob(os.path.join(root, "items/sets/*/*_set_data.tres"))):
        _se2, _sp2 = parse_tres(_sf)
        _mid = prop_str(_sp2, "my_id", "")
        if _mid:
            _set_files[_mid] = _sf
            if _mid not in SET_BITS:
                SET_BITS[_mid] = 1 << len(SET_ORDER)
                SET_ORDER.append(_mid)
    if len(SET_ORDER) != 17:
        print(f"WARN sets: {len(SET_ORDER)} sets (esperados 17): {SET_ORDER}")
    SET_BITS["weapon_class_naval"] = SET_BITS.get("set_naval", 0)
    SET_COUNT = len(SET_ORDER)
    DYN_KINDS = ("unique_weapon_effects", "additional_weapon_effects",
                 "tier_iv_weapon_effects", "tier_i_weapon_effects")
    # ---- armas (weapons/melee + weapons/ranged, base game, tiers 1-4) ----
    weapons = []
    for kind in ("melee", "ranged"):
        wdirs = (sorted(glob.glob(os.path.join(root, "weapons", kind, "*"))) +
                 sorted(glob.glob(os.path.join(root, "dlcs/dlc_1/weapons", kind, "*"))))
        for d in wdirs:
            if not os.path.isdir(d):
                continue
            key = os.path.basename(d)
            spr = os.path.join(d, key + ".png")
            icon = os.path.join(d, key + "_icon.png")
            for data_path in sorted(glob.glob(os.path.join(d, "*", "*_data.tres"))):
                dext, dp = parse_tres(data_path)
                stats_rel = None
                for rp in dext.values():
                    if rp and rp.endswith("_stats.tres"):
                        stats_rel = rp[6:] if rp.startswith("res://") else rp
                        break
                if not stats_rel:
                    continue
                spath = os.path.join(root, stats_rel)
                if not os.path.isfile(spath):
                    continue
                sext, sp = parse_tres(spath)
                scaling = 1.0
                m = re.search(r'"stat_[a-z_]+",\s*([0-9.]+)', sp.get("scaling_stats", ""))
                if m:
                    scaling = float(m.group(1))
                set_mask = 0
                for set_path in res_list(dext, dp.get("sets", "[]")):
                    try:
                        _sx, sp2 = parse_tres(os.path.join(root, set_path))
                    except Exception:
                        continue
                    set_mask |= SET_BITS.get(prop_str(sp2, "my_id", ""), 0)
                dyn_pairs = []
                for _wep in res_list(dext, dp.get("effects", "[]")):
                    try:
                        _wext, _wprops = parse_tres(os.path.join(root, _wep))
                    except Exception:
                        continue
                    _ck = prop_str(_wprops, "custom_key", "")
                    if _ck in DYN_KINDS:
                        dyn_pairs.append((DYN_KINDS.index(_ck),
                                          prop_str(_wprops, "key", ""),
                                          int(prop_num(_wprops, "value", 0))))
                weapons.append({
                    "dyn": dyn_pairs,
                    "key": key,
                    "name": key.replace("_", " ").upper(),
                    "tier": int(prop_num(dp, "tier", 0)) + 1,
                    "type": int(prop_num(dp, "type", 0)),
                    "value": int(prop_num(dp, "value", 10)),
                    "cooldown": int(prop_num(sp, "cooldown", 60)),
                    "damage": int(prop_num(sp, "damage", 5)),
                    "accuracy": prop_num(sp, "accuracy", 1.0),
                    "crit_chance": prop_num(sp, "crit_chance", 0.0),
                    "crit_damage": prop_num(sp, "crit_damage", 1.5),
                    "min_range": int(prop_num(sp, "min_range", 0)),
                    "max_range": int(prop_num(sp, "max_range", 300)),
                    "knockback": int(prop_num(sp, "knockback", 0)),
                    "nb_proj": int(prop_num(sp, "nb_projectiles", 1)),
                    "spread": prop_num(sp, "projectile_spread", 0.0),
                    "piercing": int(prop_num(sp, "piercing", 0)),
                    "proj_speed": int(prop_num(sp, "projectile_speed", 3000)),
                    "scaling": scaling,
                    "attack_type": int(prop_num(sp, "attack_type", 0)),
                    "sets": set_mask,
                    "sprite": os.path.relpath(spr, root) if os.path.isfile(spr) else "",
                    "icon": os.path.relpath(icon, root) if os.path.isfile(icon) else "",
                })
    weapons.sort(key=lambda w: (w["key"], w["tier"]))
    _wdyn = [w for w in weapons if w.get("dyn")]
    if _wdyn:
        print("armas con efectos din:", [(w["key"], w["tier"], w["dyn"]) for w in _wdyn])

    # ---- personajes (items/characters, base game; efectos simples + arma/item inicial) ----
    characters = []
    char_gains = []
    char_class = []
    char_scaling = []
    ch_dirs = (sorted(glob.glob(os.path.join(root, "items", "characters", "*"))) +
               sorted(glob.glob(os.path.join(root, "dlcs/dlc_1/characters", "*"))))
    for d in ch_dirs:
        if not os.path.isdir(d):
            continue
        key = os.path.basename(d)
        data = os.path.join(d, key + "_data.tres")
        if not os.path.isfile(data):
            continue
        if any(c["key"] == key for c in characters):
            continue
        ext, p = parse_tres(data)
        effs = []
        for ep in res_list(ext, p.get("effects", "[]")):
            eext, ep_props = parse_tres(os.path.join(root, ep))
            _t = parse_effect(ep_props)
            k = _t[0]
            if not k:
                continue
            effs.append(_t)
            _scr = res_path(eext, ep_props.get("script", "")) or ""
            _sb = os.path.basename(_scr)
            if _sb == "class_bonus_effect.gd":
                _bit = SET_BITS.get(prop_str(ep_props, "set_id", ""), 0)
                if _bit:
                    char_class.append((key, _bit, prop_str(ep_props, "stat_name", ""),
                                       int(prop_num(ep_props, "value", 0))))
            elif _sb == "stat_gains_modification_effect.gd":
                for _st in re.findall(r'"([^"]+)"', ep_props.get("stats_modified", "")):
                    char_gains.append((key, _st, int(prop_num(ep_props, "value", 0))))
            elif _sb == "gain_stat_for_every_stat_effect.gd":
                char_scaling.append((key, k, int(prop_num(ep_props, "value", 0)),
                                     int(prop_num(ep_props, "nb_stat_scaled", 1)),
                                     prop_str(ep_props, "stat_scaled", ""),
                                     1 if prop_bool(ep_props, "perm_stats_only") else 0))
        # arma inicial: primer arma BASE-GAME del pool (los efectos especiales
        # del personaje que no son stats se ignoran por ahora)
        start_w = -1
        for wp in res_list(ext, p.get("starting_weapons", "[]")):
            if "weapons/" not in wp:
                continue
            wkey = os.path.basename(os.path.dirname(os.path.dirname(wp)))
            for wi, w in enumerate(weapons):
                if w["key"] == wkey and w["tier"] == 1:
                    start_w = wi
                    break
            if start_w >= 0:
                break
        # item inicial: primer item base-game (si tiene)
        start_it = -1
        for ip in res_list(ext, p.get("starting_items", "[]")):
            iid = os.path.basename(os.path.dirname(ip))
            for ii, it in enumerate(items):
                if it["id"] == iid:
                    start_it = ii
                    break
            if start_it >= 0:
                break
        icon = os.path.join(d, key + "_icon.png")
        if not os.path.isfile(icon):
            icon = os.path.join(d, key + ".png")  # fallback (p. ej. archaeologist)
        if not os.path.isfile(icon):  # p. ej. poacher_icon01.png
            _ic = sorted(glob.glob(os.path.join(d, key + "_icon*.png")))
            if _ic:
                icon = _ic[0]
        characters.append({
            "key": key,
            "name": key.replace("_", " ").upper(),
            "tier": int(prop_num(p, "tier", 0)),
            "effs": effs,
            "startWeapon": start_w,
            "startItem": start_it,
            "icon": os.path.relpath(icon, root) if os.path.isfile(icon) else "",
        })
    for ch in characters:
        ch["effOff"] = len(flat_eff)
        ch["effCount"] = len(ch["effs"])
        flat_eff.extend(ch["effs"])

    # ---- bonus de sets (items/sets/*/*_set_data.tres): set_bonuses es
    # array de niveles (2..N piezas), cada nivel array de efectos
    set_bonuses = []   # (setIdx, pieces, effOff, effCount)
    for _sidx, _sid in enumerate(SET_ORDER):
        _sf2 = _set_files.get(_sid)
        if not _sf2:
            continue
        _se3, _sp3 = parse_tres(_sf2)
        _levels = re.findall(r"\[([^\[\]]*)\]", _sp3.get("set_bonuses", "[]"))
        for _li, _lvl in enumerate(_levels):
            _off = len(flat_eff)
            _cnt = 0
            for _ep2 in res_list(_se3, _lvl):
                _ee3, _epr3 = parse_tres(os.path.join(root, _ep2))
                _t3 = parse_effect(_epr3)
                if not _t3[0]:
                    continue
                if _t3[4] != 0:
                    print(f"WARN set {_sid} nivel {_li} efecto storage={_t3[4]} "
                          f"key={_t3[0]} custom={_t3[3]!r}")
                flat_eff.append(_t3)
                _cnt += 1
            if _cnt:
                set_bonuses.append((_sidx, _li + 2, _off, _cnt))

    # ---- mascotas (entities/units/pet, para Beast Master) ----
    pets = []
    for d in sorted(glob.glob(os.path.join(root, "entities/units/pet/*"))):
        if not os.path.isdir(d):
            continue
        key = os.path.basename(d)
        icon = os.path.join(d, key + "_icon.png")
        if not os.path.isfile(icon):
            icon = os.path.join(d, key + ".png")
        if not os.path.isfile(icon):
            continue
        pets.append({
            "key": key,
            "name": key.replace("_", " ").upper(),
            "icon": os.path.relpath(icon, root),
        })

    # ---- unidades y grupos aplanados
    flat_units = []
    flat_groups = []
    def emit_group(g):
        off = len(flat_units)
        for u in g["units"]:
            flat_units.append((u["enemy"], u["min"], u["max"], u["chance"]))
        flags = (1 if g["is_horde"] else 0) | (2 if g["is_loot"] else 0) | \
                (4 if g["is_neutral"] else 0) | (8 if g["is_boss"] else 0) | \
                (16 if g["prevent_horde"] else 0) | (32 if g["prevent_elite"] else 0)
        flat_groups.append({
            "timing": g["spawn_timing"], "interval": g["interval"],
            "reduce": g["reduce"], "minInterval": g["min_interval"],
            "repeating": g["repeating"], "minWave": g["min_wave"],
            "maxWave": g["max_wave"], "flags": flags,
            "unitCount": len(g["units"]), "unitOff": off,
            "chance": g["spawn_chance"],
        })

    for g in groups:
        emit_group(g)

    wave_group_flat = []  # idx planos por oleada
    for w in waves:
        w["groupOff"] = len(wave_group_flat)
        wave_group_flat.extend(w["groups"])

    # ---------------------------------------------------------- volcado cpp
    out_c.append('// GENERADO por tools/extract_data.py — NO editar a mano.\n')
    out_c.append('#include "data_gen.h"\n\n')

    out_c.append("const EffectDef kGenEffects[] = {\n")
    for k, v, s, ck, st, v2, ch, iv, rs in flat_eff:
        out_c.append(f"\t{{ {cesc(k)}, {cesc(ck)}, {v}, {s}, {st}, {v2}, {ch}, {iv}, {rs} }},\n")
    out_c.append("};\nconst int kGenEffectCount = sizeof(kGenEffects)/sizeof(kGenEffects[0]);\n\n")

    out_c.append("const SetBonusDef kGenSetBonuses[] = {\n")
    for si, pc, eo, ec in set_bonuses:
        out_c.append(f"\t{{ {si}, {pc}, {eo}, {ec} }},\n")
    out_c.append("};\nconst int kGenSetBonusCount = sizeof(kGenSetBonuses)/sizeof(kGenSetBonuses[0]);\n")
    out_c.append(f"const int kGenSetCount = {SET_COUNT};\n\n")

    _dyn_rows = []
    for _wi, _w in enumerate(weapons):
        for _kind, _stk, _val in _w.get("dyn", []):
            _dyn_rows.append(f"\t{{ {_wi}, {_kind}, {cesc(_stk)}, {_val} }},\n")
    if not _dyn_rows:
        _dyn_rows.append("\t{ -1, 0, \"\", 0 },\n")
    out_c.append("const WeaponDynDef kGenWeaponDyn[] = {\n")
    out_c.extend(_dyn_rows)
    out_c.append("};\nconst int kGenWeaponDynCount = sizeof(kGenWeaponDyn)/sizeof(kGenWeaponDyn[0]);\n\n")

    out_c.append("const ItemDef kGenItems[] = {\n")
    for it in items:
        out_c.append(f"\t{{ {cesc(it['id'])}, {cesc(it['name'])}, {it['tier']}, {it['price']}, "
                     f"{it['max_nb']}, {it['effOff']}, {it['effCount']} }},\n")
    out_c.append("};\nconst int kGenItemCount = sizeof(kGenItems)/sizeof(kGenItems[0]);\n\n")

    out_c.append("const UpgradeDef kGenUpgrades[] = {\n")
    for u in upgrades:
        out_c.append(f"\t{{ {cesc(u['name'])}, {u['tier']}, {u['effOff']}, {u['effCount']} }},\n")
    out_c.append("};\nconst int kGenUpgradeCount = sizeof(kGenUpgrades)/sizeof(kGenUpgrades[0]);\n\n")

    out_c.append("const WUnitDef kGenUnits[] = {\n")
    for e, mn, mx, ch in flat_units:
        out_c.append(f"\t{{ {cesc(e)}, {mn}, {mx}, {ch}f }},\n")
    out_c.append("};\nconst int kGenUnitCount = sizeof(kGenUnits)/sizeof(kGenUnits[0]);\n\n")

    out_c.append("const WGroupDef kGenGroups[] = {\n")
    for g in flat_groups:
        out_c.append(f"\t{{ {g['timing']}f, {g['interval']}f, {g['reduce']}f, {g['minInterval']}f, "
                     f"{g['repeating']}, {g['minWave']}, {g['maxWave']}, {g['flags']}, "
                     f"{g['unitCount']}, {g['unitOff']} }},\n")
    out_c.append("};\nconst int kGenGroupCount = sizeof(kGenGroups)/sizeof(kGenGroups[0]);\n\n")

    zone_wave_off.append(len(waves))    # total final (centinela)
    zone_all_off.append(len(all_idx))
    out_c.append("const int kGenZoneWaveOff[] = { " + ", ".join(str(v) for v in zone_wave_off) + " };\n")
    out_c.append("const int kGenZoneAllOff[] = { " + ", ".join(str(v) for v in zone_all_off) + " };\n")
    out_c.append("const char *const kGenZoneNames[] = { "
                 + ", ".join(f'"{n}"' for n in zone_names) + " };\n")
    out_c.append(f"const int kGenZoneCount = {len(zone_names)};\n\n")

    def emit_pool(flat_name, off_name, pools):
        flat, offs = [], [0]
        for pool in pools:
            flat.extend(pool)
            offs.append(len(flat))
        out_c.append(f"const int {flat_name}[] = {{ " + ", ".join(str(v) for v in flat) + " };\n")
        out_c.append(f"const int {off_name}[] = {{ " + ", ".join(str(v) for v in offs) + " };\n\n")

    emit_pool("kGenZoneElites", "kGenZoneEliteOff", zone_elites)
    emit_pool("kGenZoneBosses", "kGenZoneBossOff", zone_bosses)
    emit_pool("kGenZoneHordeGroups", "kGenZoneHordeOff", zone_hordes)
    out_c.append("const WaveDef kGenWaves[] = {\n")
    for w in waves:
        out_c.append(f"\t{{ {w['duration']}, {w['max_enemies']}, {len(w['groups'])}, {w['groupOff']}, {w['spawn_holes']} }},\n")
    out_c.append("};\nconst int kGenWaveCount = sizeof(kGenWaves)/sizeof(kGenWaves[0]);\n\n")

    out_c.append("const int kGenWaveGroups[] = { " + ", ".join(str(i) for i in wave_group_flat) + " };\n")
    out_c.append(f"const int kGenWaveGroupCount = {len(wave_group_flat)};\n\n")
    out_c.append("const int kGenAllWaveGroups[] = { " + ", ".join(str(i) for i in all_idx) + " };\n")
    out_c.append(f"const int kGenAllWaveGroupCount = {len(all_idx)};\n\n")

    out_c.append("const EnemyDef kGenEnemies[] = {\n")
    for k in enemy_order:
        e = enemies[k]
        out_c.append(f"\t{{ {cesc(k)}, {e['health']}, {e['speed']}, {e['speed_rand']}, "
                     f"{e['damage']}, {e['value']}, {e['armor']}, {cf(e['health_inc'])}, "
                     f"{cf(e['damage_inc'])}, {cf(e['armor_inc'])}, {cf(e['attack_cd'])}, {cf(e['radius'])}, "
                     f"{1 if e['shooting'] else 0}, {cesc(os.path.basename(e['sprite']) if e['sprite'] else '')}, "
                     f"{cf(e['base_drop'])}, {cf(e['item_drop'])}, {e['always_drop']}, "
                     f"{e['min_tier']}, {e['max_tier']} }},\n")
    out_c.append("};\nconst int kGenEnemyCount = sizeof(kGenEnemies)/sizeof(kGenEnemies[0]);\n\n")

    out_c.append("const int kGenFindEnemy(const char *key) {\n")
    out_c.append("\tfor (int i = 0; i < kGenEnemyCount; ++i)\n")
    out_c.append("\t\tif (kGenEnemies[i].key[0] == key[0]) {\n")
    out_c.append("\t\t\tconst char *a = kGenEnemies[i].key, *b = key;\n")
    out_c.append("\t\t\twhile (*a && *b && *a == *b) { ++a; ++b; }\n")
    out_c.append("\t\t\tif (!*a && !*b) return i;\n\t\t}\n")
    out_c.append("\treturn -1;\n}\n")

    out_c.append("const WeaponDef kGenWeapons[] = {\n")
    for w in weapons:
        out_c.append(f"\t{{ {cesc(w['key'])}, {cesc(w['name'])}, {w['tier']}, {w['type']}, {w['value']}, "
                     f"{w['cooldown']}, {w['damage']}, {cf(w['accuracy'])}, {cf(w['crit_chance'])}, "
                     f"{cf(w['crit_damage'])}, {w['min_range']}, {w['max_range']}, {w['knockback']}, "
                     f"{w['nb_proj']}, {cf(w['spread'])}, {w['piercing']}, {w['proj_speed']}, "
                     f"{cf(w['scaling'])}, {w['attack_type']}, {w['sets']} }},\n")
    out_c.append("};\nconst int kGenWeaponCount = sizeof(kGenWeapons)/sizeof(kGenWeapons[0]);\n\n")
    out_c.append("const int kGenFindWeapon(const char *key, int tier) {\n")
    out_c.append("\tfor (int i = 0; i < kGenWeaponCount; ++i) {\n")
    out_c.append("\t\tif (kGenWeapons[i].tier != tier) continue;\n")
    out_c.append("\t\tconst char *a = kGenWeapons[i].key, *b = key;\n")
    out_c.append("\t\twhile (*a && *b && *a == *b) { ++a; ++b; }\n")
    out_c.append("\t\tif (!*a && !*b) return i;\n")
    out_c.append("\t}\n\treturn -1;\n}\n")

    out_c.append("const CharacterDef kGenCharacters[] = {\n")
    for ch in characters:
        out_c.append(f"\t{{ {cesc(ch['key'])}, {cesc(ch['name'])}, {ch['tier']}, "
                     f"{ch['effOff']}, {ch['effCount']}, {ch['startWeapon']}, {ch['startItem']} }},\n")
    out_c.append("};\nconst int kGenCharacterCount = sizeof(kGenCharacters)/sizeof(kGenCharacters[0]);\n\n")
    _chidx = {ch["key"]: i for i, ch in enumerate(characters)}
    out_c.append("const CharGainDef kGenCharGains[] = {\n")
    for _ck, _st, _pct in char_gains:
        if _ck in _chidx:
            out_c.append(f"\t{{ {_chidx[_ck]}, {cesc(_st)}, {_pct} }},\n")
    out_c.append("};\nconst int kGenCharGainCount = sizeof(kGenCharGains)/sizeof(kGenCharGains)[0];\n\n")
    out_c.append("const CharClassBonusDef kGenCharClassBonuses[] = {\n")
    for _ck, _bit, _stn, _val in char_class:
        if _ck in _chidx:
            out_c.append(f"\t{{ {_chidx[_ck]}, {_bit}, {cesc(_stn)}, {_val} }},\n")
    out_c.append("};\nconst int kGenCharClassBonusCount = sizeof(kGenCharClassBonuses)/sizeof(kGenCharClassBonuses)[0];\n\n")
    out_c.append("const CharScalingDef kGenCharScalings[] = {\n")
    for _ck, _tgt, _val, _nb, _sc, _perm in char_scaling:
        if _ck in _chidx:
            out_c.append(f"\t{{ {_chidx[_ck]}, {cesc(_tgt)}, {_val}, {_nb}, {cesc(_sc)}, {_perm} }},\n")
    out_c.append("};\nconst int kGenCharScalingCount = sizeof(kGenCharScalings)/sizeof(kGenCharScalings)[0];\n\n")

    out_c.append("const PetDef kGenPets[] = {\n")
    for pet in pets:
        out_c.append(f"\t{{ {cesc(pet['key'])}, {cesc(pet['name'])} }},\n")
    out_c.append("};\nconst int kGenPetCount = sizeof(kGenPets)/sizeof(kGenPets[0]);\n\n")

    os.makedirs(os.path.join(os.path.dirname(root), "..", "brotato-ps1", "src"), exist_ok=True)
    outdir = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "src")
    with open(os.path.join(outdir, "data_gen.h"), "w") as f:
        f.write("\n".join(out_h))
    with open(os.path.join(outdir, "data_gen.cpp"), "w") as f:
        f.write("\n".join(out_c))

    # lista de sprites de enemigos para prepare_assets
    with open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "build", "enemy_sprites.txt"), "w") as f:
        for k in enemy_order:
            if enemies[k]["sprite"]:
                f.write(enemies[k]["sprite"] + "\n")

    # lista de assets de armas (sprite mundo + icono) para prepare_assets
    with open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "build", "weapon_assets.txt"), "w") as f:
        seen_w = set()
        for w in weapons:
            if w["key"] in seen_w:
                continue
            seen_w.add(w["key"])
            if w["sprite"]:
                f.write("wp|" + w["sprite"] + "\n")
            if w["icon"]:
                f.write("wi|" + w["icon"] + "\n")
                f.write("ws|" + w["icon"] + "\n")

    with open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "build", "character_assets.txt"), "w") as f:
        for ch in characters:
            if ch["icon"]:
                f.write("ci|" + ch["icon"] + "\n")
    with open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "build", "pet_assets.txt"), "w") as f:
        for pet in pets:
            f.write("pt|" + pet["icon"] + "\n")

    from collections import Counter as _Ctr
    _dc = _Ctr(t[3] for t in flat_eff if t[3] in DYN_KINDS)
    _up_nz = sum(1 for t in flat_up_eff if t[4] != 0)
    print(f"efectos din en pool: {dict(_dc)}; mejoras con storage!=0: {_up_nz}; "
          f"niveles de set: {len(set_bonuses)}")
    n_shoot = sum(1 for k in enemy_order if enemies[k]["shooting"])
    print(f"OK: {len(waves)} oleadas, {len(groups)} grupos, {len(flat_units)} unidades, "
          f"{len(enemy_order)} enemigos ({n_shoot} con ataque a distancia), "
          f"{len(items)} items, {len(upgrades)} mejoras, {len(flat_eff)} efectos, "
          f"{len(weapons)} niveles de arma ({len(seen_w)} armas), "
          f"{len(characters)} personajes, {len(pets)} mascotas, "
          f"{len(char_gains)} ganancias, {len(char_class)} class-bonus, {len(char_scaling)} scaling")
    return 0


if __name__ == "__main__":
    sys.exit(main())
