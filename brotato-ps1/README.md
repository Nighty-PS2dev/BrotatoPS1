# Brotato PS1 — port retro

Port fiel de **Brotato** (base-game del port PS3 de Nighty-PS2dev) a
**PlayStation 1**, hecho con [PSn00bSDK](https://github.com/Lameguy64/PSn00bSDK).

> **Fase 2 (actual):** sistemas data-driven reales leídos del GDScript original
> (`BrotatoSC/`): **oleadas 1-20 con spawn tables**, **shop completo con
> reroll y precios reales**, **level-up con 4 mejoras reales**, combate con
> stats (daño, armadura, crítico, dodge, lifesteal, regen), enemigos con
> escalado por oleada e íconos de items reales. Fase 3: contenido masivo
> **Fase 3a (armas) hecha**: 79 armas, 6 ranuras, fusión, shop con ofertas.
> **Fase 3b-1 (personajes) hecha**: 57 con pantalla de selección y arma inicial.
> **Fase 3b-3 (items avanzados) hecha**:15 efectos especiales que antes se
> ignoraban. Zonas Abyss/Jungle descartadas (son DLC; alcance sin DLCs).
> Fase 4 completa: música SPU, guardado en memcard y UI (splashes,
> menú, HUD, game over, créditos).

---

## Cómo jugar (en tu PC)

Necesitas un emulador de PS1. **DuckStation** es el más fácil:

1. Descarga DuckStation de https://duckstation.org/ (Windows/Linux/macOS).
2. Arrástralo o usa `File → Open File` y elige **`brotato_ps1.exe`**.
   (También funciona con **PCSX-Redux**: `File → Open PS-EXE`.)
3. El juego arranca directo en el menú principal. No hace falta imagen de CD.

### Controles

| Botón        | Acción                                  |
|--------------|-----------------------------------------|
| D-Pad / Stick| Mover al personaje                      |
| (fuego)      | **Automático** — dispara al enemigo más cercano |
| **Cross (✕)**| Confirmar (empezar run, comprar, reroll, elegir mejora) |
| **Circle (◯)**| Volver / cancelar (en shop: saltar)     |
| **Start**    | Pausa (y reanudar)                      |

### Qué hay en el juego

- Menú principal (arte real de Brotato) y pantalla de opciones.
- **Oleadas 1 a 20 reales**: duración, grupos de spawn, intervalos,
  cantidades y tipos de enemigo según las `wave_XX.tres` + tablas de la zona
  (extraídas a `src/data_gen.*`), con límite de enemigos por hardware.
- Enemigos con stats reales del GDScript (vida/daño/armadura/velocidad
  escalando por oleada), 7 con ataque a distancia y proyectiles.
- Combate fiel: cooldown `max(2, base/(1+atk_spd))`, daño con crítico,
  armadura `max(1, dmg-armor)`, dodge (cap 60 %), lifesteal, regeneración
  por timer, materiales = oro + XP, XP por nivel `(4+lvl)²`.
- **Level-up con 4 mejoras reales** (76 mejoras con sus efectos y tiers).
- **Shop entre oleadas**: 4 ítems aleatorios con nombre/efectos/precio
  reales (`max(1, base + wave + base·wave·0.1)`), **reroll** con la fórmula
  del juego, botón de continuar, íconos de item reales.
- Pausa, pantallas de fin (victoria a las 20 oleadas / derrota) y estadísticas.
- **Selector de zona (3 zonas)**: Crash Zone, Abyss y Jungle — cada una con
  sus oleadas reales (20 c/u), sus grupos de spawn, sus enemigos propios
  (87 en total), su suelo (`tiles_1` / `tiles_0` / `tiles_jungle_1`) y su
  color; **fuera del mundo se ve NEGRO** (el suelo está recortado al mapa).
- **Selector de arma inicial** (95 armas tier 1, con DLC) y **selector de
  mascota** para Beast Master (12 mascotas, por defecto la oruga `lootworm`
  que recoge los materiales por ti; Beast Master no lleva armas).
- **DLC incluido (dlc_1)**: +16 armas, +32 items, +17 personajes (74 en
  total), zonas Abyss/Jungle. `dlc_2` solo contiene challenges (no portados).
- **Presentación de arena tipo Brotato**: cámara que sigue al jugador con
  **zoom 2×**, **suelo recortado al mundo** (color por zona + decoración
  escasa — un relleno + ~5 blits por frame, optimizado para los 30 fps),
  **todas las armas equipadas dibujadas alrededor del jugador** y spawn de
  enemigos **progresivo por oleada**
  y spawn de enemigos **progresivo por oleada** (oleada 1 ≈ 10 enemigos en
  total y 8 a la vez; crece hasta el tope de 40 en la oleada 9; el timeline
  real se conserva a partir de la oleada 5).
- **Vida**: curación completa al terminar cada oleada (como el Brotato
  original) y subir la vida máxima cura la diferencia en la barra.

### Cortes hechos para la PS1 (por hardware)

- Resolución **320×240** (el mundo 1280×720 se mapea al dibujar).
- Límites: **40 enemigos, 32 balas, 40 pickups** (PS3: 100/80/80).
- Sprites comprimidos con LZP y “streaming” por escena (400 assets en
  DOS archivos LZP — base 245 + armas 155, límite de 255 archivos por LZP
  del SDK —; la arena de 400 KB solo carga lo que la escena usa).
- Nombres de asset > 15 chars acortados a 12 + hash (límite del formato LZP).
- Sin audio (Fase 4: SPU), sin DLC, solo base-game.
- Sin mod loader, bug reporter, logros Steam ni integración de SO (PC-only).
- Fase 2: sin élites/hordes/boss meta (solo spawn tables de oleada).

---

## Diagnóstico de congelamientos (build actual)

- **Parpadeo gris ↔ último frame** = el bucle principal se colgó en un
  bucle infinito (el hardware de video sigue vivo).
- **Trazas TTY**: el juego imprime líneas `TRACE …` que marcan cada etapa
  al iniciar una partida. En **DuckStation**: `Settings → Console →
  Enable TTY Logging` (y `View → Show Log`), reproducí el congelamiento y
  fijate **última línea `TRACE`** que apareció — esa es la etapa donde se
  atasca:
  - `TRACE boot` → arranque
  - `TRACE present1` → primer frame mostrado (menú OK)
  - `TRACE resetRun` → pulsaste START RUN
  - `TRACE startWave ok` → oleada montada
  - `TRACE updateGame1` → primer frame de lógica de juego
  - `TRACE enterScene1` → cargando escena de juego
  - `TRACE enemySpr N nombre` → cargando sprite de enemigo N
  - `TRACE drawGame1` → primer dibujo de partida

---

## Cómo compilar

### Requisitos

- Python 3 con **Pillow** (`pip install Pillow`)
- `gcc`, `cmake` ≥ 3.21
- **PSn00bSDK v0.24** precompilado (lo tienes en `tools/` de este entorno;
  en otra máquina: bájalo de
  https://github.com/Lameguy64/PSn00bSDK/releases y exporta `PSN00BSDK_HOME`
  apuntando a la carpeta descomprimida).

### Build completo (assets + datos + exe)

```bash
./build_ps1.sh
```

Eso hace, en orden:

1. **`tools/prepare_assets.py`** — toma los PNG de `BrotatoSC/` (repo del
   port PS3): escenarios, HUD, **26 sprites de enemigo**, **192 íconos de
   item**, **155 assets de armas** (`wp_*` sprite de mundo ≤24 px +
   `wi_*` icono 32×32, de las 79 armas base) y **55 iconos de personaje**
   (`ci_*` 32×32) → `.bin` crudos en `build/assets_raw/` (455 assets).
2. **`build/pack_assets`** — empaqueta en **dos** archivos porque el LZP
   de PSn00bSDK guarda `numFiles` en `uint8` (**máx 255 por archivo**):
   `build/assets.lzp` (245) + `build/weapons.lzp` (210: armas + personajes), cada uno
   **validado con round-trip** (CRC-32 byte a byte).
3. **CMake + PSn00bSDK** — compila `src/` (incluye `data_gen.cpp` con todas
   las tablas) con el toolchain `mipsel-none-elf` y embebe los dos LZP.

Resultado: **`brotato_ps1.exe`** (~880 KB) en la raíz del proyecto.

### Regenerar los datos desde el GDScript

```bash
python3 tools/extract_data.py /ruta/a/BrotatoSC
```

Lee `zones/`, `entities/units/`, `items/all/00_base_game/`,
`items/upgrades/`, `weapons/{melee,ranged}/` y `items/characters/` del repo
PS3 y genera `src/data_gen.h/.cpp`: 20 oleadas, 154 grupos, 166 unidades,
26 enemigos, 192 items, 76 mejoras, 760 efectos, 265 niveles de arma
(79 armas) y **57 personajes**.

### Build de PC (para probar sin emulador)

```bash
./build_host.sh
BROTATO_ASSETS=$PWD/build/assets_raw ./build/brotato_host game
```

Compila la **misma lógica y el mismo renderer** pero dibujando a un
framebuffer en RAM, y guarda capturas PPM en `out/`. Escenarios disponibles:
`menu select options game pause levelup shop shop2 end endlose`
(`select` = pantalla de selección de personaje; `shop2` = compra un arma
del shop y arranca la oleada2).
(Para verlas: `python3 -c "from PIL import Image; Image.open('out/x.ppm').save('out/x.png')"`.)

---

## Estructura

```
brotato-ps1/
├── brotato_ps1.exe        ← el juego (PS1), listo para el emulador
├── build_ps1.sh           ← build completo de PS1 (assets + pack + exe)
├── build_host.sh          ← build de prueba en PC
├── CMakeLists.txt         ← build PSn00bSDK (embebe assets.lzp)
├── src/
│   ├── gfx.h/.cpp         ← renderer 320×240 RGB555: blits escalados,
│   │                         elipses, texto 5×7, barras
│   ├── platform.h         ← API entre juego y plataforma (pad, assets, present)
│   ├── platform_ps1.cpp   ← video doble-buffer, pad BIOS/DualShock, main PS1
│   ├── platform_host.cpp  ← implementación PC (archivos + capturas)
│   ├── assets.h/.cpp      ← arena de 400 KB + streaming LZP por escena
│   │                         + íconos de shop + nombres acortados
│   ├── game.h/.cpp        ← TODO el juego (port del main.cpp del PS3)
│   ├── data_gen.h/.cpp    ← tablas generadas: oleadas, grupos, unidades,
│   │                         enemigos, items, mejoras, efectos (2262 líneas)
│   ├── stats.h/.cpp       ← stats del jugador: refresh, daño, curación
│   ├── waves.h/.cpp       ← timeline de spawns (wave_manager port)
│   ├── math.h/mymath.cpp  ← shim de sqrtf/fabsf/fmodf (el SDK no trae libm)
│   └── host_main.cpp      ← harness de escenarios/capturas (solo PC)
├── tools/
│   ├── extract_data.py    ← GDScript/.tres de BrotatoSC → data_gen.*
│   ├── prepare_assets.py  ← PNG → .bin (PIL), nombres acortados
│   ├── pack_assets.c      ← .bin → assets.lzp con verify
│   └── lzp/               ← fuentes LZP de PSn00bSDK (compress/crc/…)
├── build/                 ← binarios intermedios (assets_raw, assets.lzp, …)
└── out/                   ← capturas PPM/PNG de las pantallas
```

## Fases (plan acordado)

| Fase | Contenido | Estado |
|------|-----------|--------|
| 1 | Motor PS1 (renderer, pad, streaming LZP, build) + slice de 3 oleadas | **✅ Hecha** (validada a 30 fps) |
| 2 | Sistemas data-driven reales: oleadas 1-20 con spawn tables, shop completo con reroll, level-up real (leyendo el GDScript de `BrotatoSC/`) | **✅ Hecha** |
| 3a | **Armas**: 79 armas reales (datos GDScript), 6 ranuras, apuntado,
escopetas/melee/piercing, crítico por arma, shop con ofertas de armas y
fusión de duplicados | **✅ Hecha** |
| 3b-1 | **Personajes**: 57 con pantalla de selección, efectos (stats) y arma inicial | **✅ Hecha** |
| 3b-2 | ~~Zonas Abyss/Jungle~~ → **revertido**: el usuario pidió incluir TODO el contenido DLC | — |
| 3b-3 | Items avanzados: 15 efectos especiales implementados | **✅ Hecha** |
| 3b-4 | **Arreglos + DLC + zonas**: arreglos de captura, selector de arma/mascota, zonas Abyss/Jungle, DLC completo | **✅ Hecha** |
| 3b-5 | Efectos pendientes (estructuras, fuego, explosiones…) | **✅ Hecha** |
| 4 | **UI pulida + música SPU + optimización + guardado** | **✅ Hecha** |

## Fase 3b-3 — items avanzados (efectos especiales)

- Auditoría inicial: de **68 keys** de efectos de items, solo **18** eran
  stats soportados; **50 keys (96 efectos = 21%) se ignoraban**.
- Ahora el juego soporta **35 keys** (enum `StatId` + `STAT_KEYS`): se
  implementaron **15 efectos especiales**:
  - `knockback` — empuja al enemigo en la dirección del golpe (bala y melee)
  - `piercing` — +golpes extra a todos los proyectiles
  - `enemy_health` / `enemy_damage` / `enemy_speed` — % sobre los enemigos
    al aparecer
  - `lose_hp_per_second` — drena vida (puede matar → fin de partida)
  - `heal_when_pickup_gold` — cura al recoger material/oro
  - `chance_double_gold` — % de oro doble por material
  - `hp_start_wave` / `hp_start_next_wave` — cura al empezar oleada
  - `gain_pct_gold_start_wave` — % extra de oro al empezar oleada
  - `items_price` — % de descuento en los items de la tienda
  - `free_rerolls` — rerolls gratis (mientras `shopRerollCount` no los supere)
  - `harvesting_growth` — harvesting extra por oleada; `stat_harvesting`
    ahora da oro al final de cada oleada
  - `instant_gold_attracting` — imán de pickups enorme (`MAGNET` en shop)
- Todos se aplican con el **mismo sistema** (`statsApplyEffect` →
  `g_statAccum`), se compran como cualquier item y se muestran en las
  tarjetas del shop con labels nuevos (`KNOCKBACK`, `MAGNET`, `HP/S DRAIN`…).
- **Pendiente (35 keys / 64 efectos)**: requieren sistemas que aún no
  existen — estructuras/torres (`tree_turrets`, `structure_*`,
  `wandering_bot`), fuego (`burning_*`), explosiones (`explode_*`,
  `explosion_*`), árboles (`trees`, `one_shot_trees`), y varios menores
  (`gold_on_crit_kill`, `hit_protection`, `hp_cap`, `fog_visibility`…).

## Fase 3b-4 — arreglos + contenido DLC + zonas

- **Arreglos de captura del usuario**:
  1. Ícono del personaje sin `_icon.png` (p. ej. `archaeologist`) →
     fallback al sprite del personaje en `extract_data.py`.
  2. Personajes al **mismo tamaño que un enemigo común** (blit de 52
     unidades de mundo ≈ 26 px, en vez de 150 gigante).
  3. **Negro fuera del mundo**: `gfxClear` negro + suelo recortado al rect
     1280×720 + cámara con margen de 32 px (se ve el borde del mapa).
  4. **Todas las armas equipadas** se dibujan alrededor del jugador
     (abanico perpendicular al apuntado, sin trigonometría — solo flip
     horizontal según `aimX`).
  5. **Selector de arma inicial**: pantalla nueva con las 95 armas tier 1
     (`ws_` 16×16 en su propio LZP, `SCENE_WEAPONS`), preseleccionada el
     arma del personaje.
  6. **Beast Master**: sin armas (`wSlotCount = 0`, sin ofertas de arma en
     la tienda) + **selector de mascota** (12 `pt_` 32×32, por defecto
     `lootworm`); la mascota sigue al jugador y **recoge los materiales**
     en un radio de 44 (mismo código de recolección que el jugador,
     `collectPickup`).
- **DLC habilitado** (`git sparse-checkout add BrotatoSC/dlcs/dlc_1`):
  - `extract_data.py` lee `dlcs/dlc_1/{weapons,items,characters}` y quita
    el filtro `required_dlc_stat` → **95 armas / 224 items / 74
    personajes**.
  - `dlc_2` solo tiene challenges → fuera de alcance.
- **3 zonas reales**: el extract parsea `zone_crash_data.tres`,
  `zone_abyss_data.tres` y `zone_jungle_data.tres` → **60 oleadas, 492
  grupos, 87 enemigos** (29 shooters) con offsets `kGenZoneWaveOff` /
  `kGenZoneAllOff`; `wavesInit(wave, zone)` indexa por zona. El selector
  de zona añade `SCREEN_SELECT_ZONE` al flujo
  (personaje → arma/mascota → zona → partida) y el suelo/tiles/arena
  cambian por zona (`arena`/`arena2`/`arena3`, colores `0x786758` /
  `0x383848` / `0x486858`).
- **Packs LZP re-partidos en 4** (límite de 255 entradas por archivo):
  `assets.lzp` (223) + `weapons.lzp` (187) + `extra.lzp` (189: ws/pt/enemy)
  + `chars.lzp` (73).
- **EXE**: `brotato_ps1.exe` = **1.212.416 B** (PS-X EXE verificado).

## Fase 4 — música SPU, optimización y guardado

- **Música (solo música, a petición del usuario; sin efectos)**:
  - `tools/make_audio.py` convierte3 pistas MP3 del repo a `.VAG`
    (SPU-ADPCM PS1) a **11025 Hz mono — calidad estándar PS1 tipo Crash
    Bandicoot**: `mu_menu` (menú), `mu_shop` (tienda), `mu_battle`
    (oleadas), loops de8 s con repetición automática por flags de bloque
    (`0x06` loop start / `0x03` loop end+repeat), ~126 KB por pista.
  - Encoder ADPCM propio (filtros SPU {0,0}/{60,0}/{115,-52}/{98,-55}/
    {122,-60}) con verificación de round-trip (-23 a -28 dB de error).
  - En la PS1: `SpuInit` + subida por DMA a SPU RAM (desde0x1010) y una
    voz reservada con **fade automático** entre pistas al cambiar de
    pantalla (menú→0, tienda→1, batalla→2). En PC solo traza `[music]`.
  - Empaquetado en el5º archivo `audio.lzp` (límite de255/pack).
- **Optimización de render**: *culling* — enemigos, balas, proyectiles
  enemigos y materiales **fuera de la cámara no se dibujan**
  (helper `onScreen()` con margen), además del culling de celdas que ya
  tenía el suelo.
- **Proyectiles enemigos**: máximo reducido de **16 a10** simultáneos.
- **Guardado (memcard)**:
  - `platformSaveWrite/Read` — en PS1 usa la API de archivos de la BIOS
    (`bu00:BROTATO1`, creación con1 bloque de8 KB, `_bu_init()`), en PC
    guarda `brotato_save.dat`.
  - Cabecera estándar de save PS1 ("SC" + título + paleta + icono16×16
    de un potato) para que se vea en el navegador de la memcard.
  - Se guarda al terminar cada oleada (al entrar a la tienda): personaje,
    arma/zona elegidas, oro, nivel, XP, vida, oleada, rerolls, mascota,
    armas equipadas, items comprados y todos los stats acumulados.
  - El menú principal muestra **CONTINUE** cuando hay partida guardada y
    la restaura directamente en la tienda de la oleada correspondiente.
- **EXE**: `brotato_ps1.exe` = **1.619.968 B** (PS-X EXE verificado).
- **Arreglo de pantalla negra (DuckStation)**: el build anterior dejaba
  `_end` en **0x8020B518, fuera de la RAM de 2 MB** (el stack del ISR
  caía en el espejo de RAM sobre la zona del kernel → lecturas
  `0xFFFFFF00` en `pc 0x8000B000`). Causa: el buffer temporal de audio
  (128 KB en BSS) + el patrón de diagnóstico a pantalla completa
  (153 KB) + el pack de música en LZP (402 KB: el ADPCM no comprime).
  Arreglo: la música pasa a un pack crudo `music_pack.bin` (cabecera de
  offsets + 3 VAG, subida directa desde ROM, sin buffer), el patrón de
  cuelgue es un tile de 32×32 repetido, y `_end` queda en **0x801C4A44**.

## Fase 4 (UI) — splashes, menú, HUD y game over

- **Splases de arranque (con fundido in/out de 30 frames, ✕ salta)**:
  1. La splash original del juego (`BrotatoSC/splash.png`): logo de
     **Blobfish Games** en el centro y **GODOT** abajo a la derecha.
  2. Logo de **NightyCraft200** reescalado a 320×240
     (`tools/nighty_logo.png`, recreado fiel a la imagen del usuario:
     fondo blanco, letras rojas con borde negro, cara a la izquierda).
- **Menú de título**: opciones a la **izquierda** — **JUGAR** (y
  **CONTINUAR** si hay partida guardada), abajo **AJUSTES**, **CREDITOS**
  y **SALIR**. El logo de Brotato (asset original) se balancea arriba y
  el fondo es el splash-art original del juego.
- **AJUSTES adaptados a PS1**: MÚSICA on/off y SCREEN SHAKE on/off
  (efectos reales), VIDEO fijo **320×240 NTSC** (resoluciones de PS1;
  nada de efectos pesados de PC).
- **HUD**: barra de vida **roja** con `actual/total` dentro, debajo la
  barra de XP **verde**, debajo los **materiales** (ícono + cantidad),
  más oleada/bajas/nivel/tiempo e íconos de armas.
- **Game over**: al morir, **todos los enemigos mueren** uno tras otro
  encogiéndose, y el texto **"perdiste"** aparece **letra por letra**
  (lento); después ◯ vuelve al menú principal y ✕ reintenta.
- **CRÉDITOS**: desarrollo Blobfish Games, distribuidor Evil Empire,
  arte/assets del juego original, motor Godot, **port a PS1 por
  NightyCraft200**, música y guardado de memcard.
- **Bug de datos corregido**: `kGenZoneWaveOff`/`kGenZoneAllOff` les
  faltaba el total final ({0,0,20,40} → {0,20,40,60}), lo que hacía
  durar ~0 s la oleada 1 de la zona Crash en el build de PC.
- **EXE**: `brotato_ps1.exe` = **1.613.824 B** (PS-X EXE verificado,
  PC=0x80020920, destino 0x80010000, `_end`=0x801C4A44).
- **Corrección de texturas (builds siguientes)**: el pack de música
  de378 KB dejaba solo243 KB de heap libre y el arena de texturas
  (400 KB vía `malloc`) fallaba, así que **ninguna textura cargaba**
  (menús con fondos de reserva y splashes en negro). Arreglo: loops de
  música de8 s (pack de151 KB) → heap libre472 KB, y el arena pide
  tamaños alternativos decrecientes por seguridad. La splash2 usa el
  logo real de NightyCraft200 (`uploads/image-6.png` comissionado a
  `tools/nighty_logo.png`).

## Fase 3b-1 — personajes (cómo funciona)

- **57 personajes base-game** extraídos de `items/characters/*/*_data.tres`
  (filtro: sin `required_dlc_stat` ni rutas `dlcs/`). Cada uno: nombre,
  tier, icono, **efectos** (mismo formato EffectDef que los items → se
  aplican con `statsApplyEffect`: hp, daño, velocidad, etc.), **arma
  inicial** (primer arma base-game de su pool; si no tiene → pistola) e
  **item inicial** (si tiene).
- **Pantalla SELECT CHARACTER** (nuevo `SCREEN_SELECT`/`SCENE_SELECT`):
  grid de 8 columnas con scroll, iconos `ci_*` cargados en la arena de la
  escena, panel con nombre, arma inicial y los primeros 4 efectos.
  D-pad mueve, ✕ empieza, ◯ vuelve.
- **Flujo**: menú → START RUN → SELECT → partida. El sprite del jugador
  en la arena pasa a ser el **ícono del personaje elegido** (los rasgos
  hardcoded de la papa se omiten en ese caso).
- **Pendiente (acordado)**: pasivas especiales que no son stats
  (cajas con XP, sitios de excavación, etc.); los efectos que no son
  stats simples se ignoran por ahora.

## Fase 3a — armas (cómo funciona)

- **Datos reales del juego**: `tools/extract_data.py` lee
  `weapons/{melee,ranged}/<arma>/<1-4>/*_data.tres` + `*_stats.tres` del
  repo PS3 y genera la tabla `kGenWeapons[]` (265 entradas = 79 armas ×
  tiers 1-4): cooldown, damage, accuracy, crítico, rango, proyectiles,
  dispersión, piercing, velocidad, escalado por stat y tipo (0 melee /
  1 ranged).
- **6 ranuras de arma** (límite del juego base). Al empezar una partida:
  una pistola tier 1. El HUD (fila 2) muestra el icono de cada arma.
- **Disparo automático**: cada slot tiene su propio timer; al empezar la
  oleada los timers se escalonan. Si no hay enemigo en el rango, reintenta
  cada 0.15 s (Brotato no dispara sin objetivo).
- **Daño**: `statsApplyDamage(base + flat×scaling)` con la stat
  correspondiente (melee/ranged), y **crítico horneado al disparar**
  (`prob = weapon.crit_chance + stat`, multiplicador `weapon.crit_damage`).
- **Piercing**: la bala guarda golpes restantes (`hits`) y un `lastHit`
  para no golpear dos veces al mismo enemigo al atravesarlo.
- **Melee**: golpe instantáneo en cono (≤ rango, dot > 0.35) con
  animación de golpe del sprite.
- **Shop**: las 2 primeras tiendas ofrecen siempre 2 armas; las oleadas
  3-5 garantizan ≥1; después 25% por ranura. Precio
  `max(1, value + wave + value×wave×0.1)`. Al comprar: si ya tienes el
  **mismo arma en el mismo tier → fusión a tier+1**; si no, se equipa en
  una ranura libre (máx. 6, si no, no se puede comprar).
- **Gráficos**: cada arma lleva su sprite de mundo (`wp_*`, lado ≤24 px)
  y su icono (`wi_*`, 32×32). En mano se dibuja el sprite del slot 0
  apuntando al objetivo (los demás se ven en los iconos del HUD).
- **Límite LZP**: el formato del SDK admite 255 archivos por archivo, así
  que los assets se empaquetan en dos LZP (`assets.lzp` + `weapons.lzp`);
  el loader de `platform_ps1.cpp` busca en ambos.

## Notas técnicas (por qué está así)

- **Espacio de coordenadas:** la lógica conserva el mundo 1280×720 del port
  PS3 (así el port es “exacto”); `gfx.cpp` lo mapea a 320×240 al dibujar.
- **Doble buffer en VRAM:** se dibuja a RAM (RGB555) y cada frame se sube a
  VRAM con `LoadImage` por DMA; alternancia de buffers sincronizada con
  `VSync`.
- **Sin `<math.h>` en el SDK:** PSn00bSDK no incluye libm; el juego solo
  usa `sqrtf/fabsf/fmodf` (shim en `src/mymath.cpp`); sin `atan2f/sinf` —
  el jitter de puntería usa rotación por matriz + polinomio de Taylor, y
  sin `lroundf` (redondeo manual).
- **Sin `translations.csv` en el repo:** los nombres de items/mejoras son la
  carpeta en mayúsculas (p. ej. `head_injury` → “HEAD INJURY”).
- **Assets embebidos:** el `.exe` lleva `assets.lzp` dentro (461 KB) — no
  necesita disco ni CD. En la consola, cada escena descomprime solo sus
  texturas al arena de 400 KB.

## Fase 3b-5 — efectos pendientes (fuego, explosiones y estructuras)

De los 933 efectos de items/armas del original se implementaron los
sistemas que aún faltaban (nuevos `StatId` en `src/stats.h`):

- **Quemado**: tabla de armas que queman leída de los `*_burning_data.tres`
  del fuente (flamethrower, molotov, torch, wand, fireball, flaming
  knuckles, particle accelerator) con daño por segundo y duración; el
  `stat_elemental_damage` suma al quemado. Extra: `burn_weapon`,
  `burning_spread` (Snake), `burning_enemy_hp_percent_damage` (Greek
  Fire), `burning_cooldown_reduction` (Eyes Surgery / Frozen Heart) y
  charcos de fuego al morir quemado (`fire_puddle_on_burning_death`).
- **Explosiones**: `explode_on_hit` (Kraken's Eye), `explode_on_death`
  (Rip and Tear), `explode_on_consumable` (Spicy Sauce, al comer fruta),
  `explode_when_below_hp` (Sunken Bell), `fire_explosion` y las
  **explosiones de proyectil** (molotov, lanzacohetes, granadas, cañón),
  con `explosion_damage` y `explosion_size`. Guarda anti-recursión.
- **Estructuras de la oleada**: torretas (item `turret`, `structure`,
  variante flame/laser/rocket/healing), torretas de árbol
  (`tree_turrets`, Pocket Factory), **wandering bot**, **clockwork
  wasp**, árboles del Garden/item `garden` (dan fruta cada 7 s; los
  enemigos los dañan y `one_shot_trees`/Lumberjack Shirt los tumba por
  +5 de oro) y **landmines** (explotan al contacto y spawnean cada 12 s).
  `structure_attack_speed`, `structures_can_crit`, `stat_engineering`
  (daño de estructuras) y `max_turret_count`. Sprites originales nuevos
  en la escena GAME (`tree_str`, `turret_str`, `bot_str`, `wasp_str`,
  `mine_str`, `fruit`); torretas variantes reutilizan el sprite de torreta.
- **Fruta**: pickup propio (sprite `fruit`, 20×20 del fuente) que cura;
  `consumable_heal`, `consumable_heal_percent` y `consumable_heal_over_time`.
- **Combate menor**: `heal_on_kill` (Goblet), `heal_on_crit_kill`
  (Tentacle), `gold_on_crit_kill` (Hunting Trophy), `hit_protection`
  (Tardigrade), `pierce_on_crit` (Eyepatch), `piercing_damage` (Pumpkin /
  Sharp Bullet), `bounce` (Ricochet), `time_shift_on_hit` (ralentiza
  enemigos 1 s), `knockback_aura` (Lantern), `reload_when_pickup_gold`,
  `enemy_gold_drops` (Starfish), `bonus_damage_against_targets_above_hp`
  (Small Fish), `bonus_non_elemental_damage_against_burning_targets`,
  `damage_against_bosses` (Silver Bullet) y `dodge_cap`.
- Etiquetas de tienda para todos los efectos nuevos.

Verificado en host (escena `fx3b5` con gancho `gameDebugFx` solo-host:
lanzallamas + torreta + árboles + bot + avispa + minas) y en PS1.
Ejecutable: **1.413.120 B**, `_end=0x80194B9C`, heap libre ≈439 KB
(arena 409.600 B entra con margen, con fallback decreciente).

## Fase pasivas — habilidades especiales de personaje

Los 74 personajes ya no son solo stats planas: el extractor lee los
`custom_args` reales de cada efecto (`tools/extract_data.py`) y genera
tres tablas nuevas en `data_gen` (`CharGainDef`, `CharClassBonusDef`,
`CharScalingDef`) más el campo `sets` de cada arma (máscara
U=unarmed, E=ethereal, M=medical, T=tool, P=precise, V=primitive,
N=naval). `stats.cpp` aplica las tres mecánicas del original:

- **Ganancias de stat** (`effect_increase/reduce_stat_gains`): factor
  `1+pct/100` por stat (`get_stat_gain`), aplicado a items, mejoras y
  stats del propio personaje (cyborg, golem, lazy... unos 96 filas).
- **Scaling** (`gain_stat_for_every_stat`): bonus derivado del acumulado
  de otro stat (chunky: +%daño por HP máx, hunter: por rango, knight:
  por armadura...). Se suma solo durante `statsRecalc` para no contaminar
  el acumulado. Los escalados por conteos no-stat (oro en mano, items
  legendarios, HP faltante...) quedan fuera.
- **Bonus de clase de arma** (`effect_weapon_class_bonus`): si el arma
  pertenece al set, `stat_percent_damage` suma al multiplicador,
  `damage` suma plano, `attack_speed_mod` entra en el cooldown,
  `crit_damage`/`lifesteal` suman valor/100 y `max_range` suma rango
  (brawler, doctor, ghost, artificer, crazy, diver, wildling).

Pasivas jugables implementadas en `game.cpp`: restricciones de arma
(`no_ranged_weapons`, `no_melee_weapons`, `max_melee/ranged_weapons`,
`min/max_weapon_tier`, `no_duplicate_weapons`, `effect_no_weapon_in_shop`)
en selector, tienda y fusiones; `weapon_slot` (baby/one_arm: 1 ranura;
tope PS1 = 6) y mejoras de ranura del baby en level-up;
`next_level_xp_needed` (baby, captain, mutant); `weapons_price`
(arms_dealer −95%); `minimum_weapons_in_shop`; captain (+2% enemigo por
oleada vía stats de fin de oleada y mejoras de nivel ×2); wounded
(`die_in_one_hit`); golem (`no_heal`: sin curaciones de ningún tipo);
veteran (`no_cure_between_wave`); droid (`materials_as_health` paga con
oro y `no_level_upgrades`: +1 HP máx y piezas por nivel); pacifist
(oro+XP por enemigo vivo al acabar la oleada); ogre
(`explode_on_overkill`); druid (`enemy_fruit_drops`, `poisoned_fruit`
reutilizando el quemado como veneno); buccaneer
(`increase_material_value`); demon (convierte 50% del oro en +HP máx);
hiker (oro inicial); sailor (armas navales ×3 vs enemigos "jefe" como
aproximación de los malditos, que no existen en PS1); time_shifter
(`effect_mixing_up_wave`: 4 intercambios de oleadas, distancia ≤3);
renegade (`projectiles` +2 y penalización de `accuracy`); diver (arpón
tier II inicial); item inicial vía efecto `item_*` cuando el personaje
no tiene `starting_items` (pacifist, fisherman, wounded, saver...).

**Correcciones colaterales importantes**

- **Signo de efectos**: el original aplica `value` tal cual (`effect.gd`);
  `effect_sign` es solo visual. PS1 invertía sign 0/1, lo que rompía
  p. ej. `weapons_price -95` (salía +95), `items_price -20`, los
  `no_ranged_weapons` y los topes de tier. `statsApplyEffect` ahora suma
  el valor crudo (con el factor de ganancias).
- **Zonas**: `kGenZoneWaveOff`/`kGenZoneAllOff` tenían un 0 inicial de
  más ({0,0,20,40,60}), dejando la zona 0 vacía y la duración de oleada
  leyendo fuera del array (oleadas de ~0 s en el flujo de menús). Ahora
  {0,20,40,60} y {0,3,6,9}.
- Guardado: magic `BRT2` y `stats[128]` (las partidas BRT1 se descartan).

**No implementado** (documentado): textos de efectos de sonido, enemigos
malditos/elites especiales, `stat_curse`, crates/dig sites, aliens de
loot, `hp_shop` (tienda de HP), `percent_materials` de streamer (stats
temporales), `materials` convertido con ganancias, fog of war, mapa
(`map_size`), mascotas grupales de estructuras, dual evolution/mutaciones
de mad_scientist/variant, `destroy_weapons` de arms_dealer, `meca_only`
de droid (los items no llevan marca meca en PS1).

Verificado en host con el escenario `passive <pj> <arma> <tier> <modo>`
(solo host: caveman sin ranged en tienda, baby con "WEAPON SLOT +1",
arms_dealer a 1 G, captain +2/oleada, bonus de clase por arma) y regresión
de `game/hud/shop/levelup/pause/stick/fx3b5/cont`. Ejecutable:
**1.425.408 B**, `_end=0x80197A78`, heap libre ≈428 KB.

## Fase mecánicas del original — lote 1: sets y efectos dinámicos

- **Bonus de sets de armas** (antes solo existía el dato por arma, y solo
  para 7 de los 17 sets): el extractor ahora mapea los **17 sets**
  (`set_unarmed`…`set_support`; los 7 originales conservan su bit, naval=64)
  y extrae las tablas `kGenSetBonuses` (85 niveles: 17 sets × 5 niveles de
  2–6 piezas). En `statsRefresh` se recomputan los conteos desde las armas
  equipadas (`update_sets` del original: solo cuentan armas;
  `all_weapons_count_for_sets` usa el total y `weapon_set_bonus` suma a
  todos) y se aplican como delta idempotente.
- **Efectos dinámicos por arma**: pares `[stat, valor]` con `custom_key`
  `unique_weapon_effects` / `additional_weapon_effects` /
  `tier_iv_weapon_effects` / `tier_i_weapon_effects` (storage KEY_VALUE).
  Van a buckets en `stats.cpp` y se multiplican por armas únicas/totales/
  legendarias/comunes. Incluye los de **arma** (tabla `kGenWeaponDyn`:
  excalibur IV −2 armor por arma). Personajes afectados: multitasker
  (−5% daño por arma), king (±% daño/vel. según tier), gladiator
  (+20 vel. por arma única); items: focus, jelly, spider…
- **Bug corregido**: los efectos de las mejoras de nivel (`flat_up_eff`)
  nunca se volcaban a `kGenEffects`; las mejoras aplicaban efectos de los
  primeros items. Ahora fusionados en el pool único.
- Verificado con el escenario host `dyntest` (multitasker 15→10→5 %daño,
  set gun +10 rango, king −15→−30→−15→+10) y regresión de escenarios
  `passive`/`game`/`shop`/`levelup`/`pause`/`stick`/`hud`.
- Exe: 1.447.936 B, `_end=0x8019DBEC`, heap ≈403 KB (la arena de música
  usa el escalón de respaldo 393216 B).
- Pendiente de lotes siguientes: tienda (`lock`, `hp_shop`,
  `destroy_weapons`, `upgrade_random_weapon`), temp stats por movimiento/
  intervalo, elites/hordas, escala maldita, crates y dig sites, `map_size`.

## Fase mecánicas — lote 2a: tienda

- **Lock de ofertas** (botón **Select** en la tienda): la oferta bloqueada
  persiste entre visitas y sobrevive a los rerolls; se limpia al comprarla.
  Desactivado si `disable_item_locking` (gangster). Marcador "LOCKED" en la
  tarjeta. (`PadHeld` suma `select/square/triangle`; en PS1 el mando debe
  estar en modo analógico: Select funciona igual). Los locks no se guardan
  en la memcard (se pierden al cargar partida).
- **`hp_shop`** (demon): la moneda de la tienda es la vida máxima; los
  precios se convierten a `ceil(precio/20)` HP y cada compra/reroll reduce
  el máximo permanente (acumulador `stat_max_hp`). Cabecera, precios y
  botón REROLL muestran HP en rojo.
- **`destroy_weapons`** (arms_dealer): al entrar a cada tienda se borran
  todas las armas (sin refund de oro; en el original solo hay refund de
  partes para armas meca del DLC).
- **`upgrade_random_weapon`** (anvil): al entrar a la tienda, cada par
  sube un arma aleatoria elegible (con tier superior, respetando
  `max_weapon_tier`; bloqueado por `lock_current_weapons`/knot) o, si no
  hay ninguna, suma su stat de forma permanente (+2 armor del anvil).
- **Storage REPLACE** implementado en `stats.cpp` (delta sobre último
  valor fijado): aplica a `hp_shop`, `destroy_weapons`, `weapon_slot` de
  multitasker, `die_in_one_hit`, etc.
- Verificado con `shoptest`: arms_dealer 1→0 armas en tienda; demon compra
  17G=1 HP (maxHp 10→9, oro intacto); anvil tier 1→2 y +2 armor sin armas;
  lock persiste tras rerolls. Captura demon shop revisada.
- Exe: 1.449.984 B, `_end=0x8019F0E0`, heap ≈400 KB.
- Pendiente: temp stats (movimiento/intervalo), elites/hordas, escala
  maldita, crates/dig sites, `map_size`, `group_structures`, steals.

## Fase mecánicas — lote 2b: temp stats y triggers

- **Temp stats por movimiento** (`temp_stats_while_moving/not_moving`):
  buckets que se aplican al moverse/quedarse quieto (barricade +8 armor
  quieto, streamer +40% daño/+40 vel. moviéndose, speedy −100 armor
  quieto, statue, chameleon…). Delta idempotente desde `statsTickTemp`
  (llamado cada frame en `updatePlayer`); al cambiar recalcula derivados
  y sincroniza velocidad/armor/maxHp sin curar la diferencia.
- **`percent_materials`** (streamer): cada segundo en el estado, ±% del
  oro actual (mín 1, tope `value2`=25), componiendo.
- **`temp_stats_per_interval`** (medikit +2 regen/5s, wisdom…): tick cada
  segundo de oleada; con `reset_on_hit` se pierde lo ganado al recibir daño.
- **Eventos**: `temp_stats_on_hit` (triangle −2% daño/golpe, masochist),
  `temp_stats_on_dodge` (cryptid), `temp_consumable_stats_while_max`
  (extra_stomach/farmer/glutton al comer con vida llena),
  `stats_below_half_health` (golem +40 vel/+20 velocidad bajo 50% HP).
- **Permanentes**: `stats_end_of_wave` (grinds_magical_leaf, robot_arm,
  vigilante_ring, celery_tea; captain conserva su vía especial),
  `stats_on_level_up` (apprentice, decomposing_flesh, baby_squid…),
  `stats_next_wave` (peacock, celery: se activan la oleada siguiente y se
  consumen). Todo se resetea/guarda limpio entre oleadas (sin temp en la
  partida guardada).
- **Triggers de daño por stat** knit: `dmg_when_death` (cyberball),
  `dmg_when_pickup_gold` (baby elephant, lucky), `dmg_when_heal` (lich:
  100% de tu vida máxima a un enemigo aleatorio) con la fórmula
  `floor(max(1, %×stat)) × (1+%daño)`; `dmg_on_dodge` (riposte contra el
  atacante) y `heal_on_dodge` (adrenaline) al esquivar.
- Extractor: `EffectDef` suma `chance`, `interval`, `resetFlag` (subclases).
- Verificado con `temptest`: barricade 8→0→8 armor, medikit +2 a los 5s,
  streamer +5 oro en 5,5s quieto, golem +40/0 atkspd, triangle −6% tras
  3 golpes. Sin regresiones (dyntest/shoptest/passive/game OK).
- Exe: 1.470.464 B, `_end=0x801A5378`, heap ≈372 KB (arena de música en el
  escalón de respaldo 360448 B).
- Pendiente (lote 3): elites/hordas, escala por curse, crates, dig sites,
  `map_size`, `group_structures`, `item_steals` y menores (smoke/shadow
  de `structures_cooldown_reduction`, `convert_stats_*`,
  `gain_stat_for_*`, `weapon_scaling_stats`, puddle stats…).

## Fase mecánicas — lote 3: elites/hordas, escala boss/curse, cajas, steals y agujeros

- **Datos**: el extractor ahora lee `elites`, `bosses` y `horde_groups`
  de cada `zone_data.tres` (115 enemigos: +28 elites/jefes reales con sus
  stats), los campos de drop por enemigo (`base_drop_chance`,
  `item_drop_chance`, `always_drop_consumables`, tiers de consumible),
  `spawn_holes` por oleada y los flags `prevent_if_horde/elite`.
- **Elites y hordas** (`init_elites_spawn`): PS1 no tiene niveles Danger,
  se fija dificultad 2 → 1 elite por batch (oleadas 11-12, 21-22, ...a
  partir de cada múltiplo de 10). Elite aleatoria del pool de la zona sin
  repetir; 40% horda (jack/gangster 0%, ogre en solitario 100%); oleadas
  de horda spawnean los grupos de horda de la zona en su rango. Veteran
  (`more_horde`) añade hordas en 9/10 y en [base+1, base+9]. Los jefes de
  oleada (grupos con flag boss) se marcan kind=2; en endless (>20) las
  oleadas de jefes reciben además `ceil((w-20)/10)` elites.
- **Escala de boss/elite** (`boss.gd`, fiel): primero
  `stronger_elites_on_kill` (gangster: HP ×(1+15%·kills), daño
  ×(1+7,5%·kills)), luego oleada ≤8 HP×0,5; oleada ≤12 HP×0,75 y daño
  −25%. La rama ×0,9 de la oleada 20 exige Danger≤0, nunca en PS1.
- **Curse + endless** (`entity_service`): los factores de vida/daño
  multiplican el factor endless `((w-20)(w-21)/2)/100 × mult`; la curse
  (`stat_curse`, p. ej. krakens_eye) solo amplifica ese factor (en el
  código original no afecta a oleadas ≤20). Verificado en oleada 25:
  85,42 HP sin curse vs 98,76 con curse 15 (baby_alien).
- **Cajas de botín**: al matar, tirada de consumible
  (`base_drop × (1+suerte)`) → fruta, o caja si pasa la tirada de item
  (`item_drop × suerte / (1+cajas en oleada) × (1+crate_chance)`).
  Caja UNCOMMON → item tier II; LEGENDARY (jefe, oleada ≤20) → item
  tier IV. Survivor (`effect_crate_give_weapon`): las cajas dan armas.
  Pala: matar con la shovel en melee → 50% caja UNCOMMON (subida
  `crate_dig_chance` por arma). Sin drops de la vía antigua (3% fijo):
  manda `enemy_fruit_drops` como recurso.
- **Steals** (gangster): TRIANGLE en la tienda roba la oferta enfocada
  (gratis), 1 por visita. Probabilidad de ser atrapado con la fórmula
  original (oleada/precio/tier, tope 95%): si te pillan, una elite del
  pool de la zona aparece la oleada siguiente. `item_steals` se recarga
  al entrar a la tienda (no se guarda el resto entre tiendas).
- **Agujeros** (`spawn_holes`, jungla): 10 agujeros de radio 85 sin
  solaparse en esas oleadas, con colisión para jugador y enemigos.
- **group_structures** (engineer): las estructuras de items nacen
  agrupadas en un centro común con radio `min(600, 400 + 10·n)` (sin la
  distinción `can_be_grouped` del original).
- **map_size**: el stat se acumula (explorer) pero el mapa PS1 no se
  escala: limitación conocida.
- Verificado con `lot3test`: schedule (elite oleada 11, jack sin hordas,
  veteran 4 hordas), boss ×0,5/×0,75 y −25% daño exactos, curse/endless,
  caja → +1 item, survivor → +1 arma, steal gratis, holes=10, engineer
  agrupado. Sin regresiones (dyntest/shoptest/temptest/passive/game OK).
- Exe: 1.488.896 B, `_end=0x801AA22C`.
- Pendiente para fases siguientes: harvesting completo, loot aliens,
  escenas endless propias (>20), `map_size` real, fog of war, menores
  (smoke/shadow, `convert_stats_*`, `gain_stat_for_*`,
  `weapon_scaling_stats`, puddle stats) y SFX.

## Hotfix: texturas de suelo desaparecidas (post-lote 3)

Síntoma: en DuckStation el suelo salía como fondo oscuro de respaldo
(sin tiles ni decoraciones) aunque el resto de sprites cargaba.

Causas encontradas:
- El build del lote 3 se hizo con `cmake` directo, sin regenerar los
  packs LZP: el exe llevaba los packs del lote 2b (87 enemigos). Ahora
  se usa siempre `./build_ps1.sh` (paso 1-2 regeneran y verifican los
  packs; `extra.lzp` pasa a 215 entradas con los sprites de las elites).
- La entrada `arena` (98 KB, ratio de compresión ~12x) no cargaba en
  MIPS pese a desempaquetar bien en host. Ahora `arena.bin` va embebido
  en crudo (incbin) y se copia directo al arena de texturas, sin LZP.
- El cap de sprites de enemigo sube de 32 a 128: el cargador ya paraba
  al llenar el arena, y con la tabla de 115 enemigos los ids >=32 salían
  como blob rojo de respaldo. Ahora se cargan en orden hasta llenar.

Exe: 1.642.496 B, `_end=0x801CFCC8`. Si el suelo siguiera sin verse,
revisar en DuckStation las líneas `assets:` del log/TTY (dicen si el
arena de texturas bajó de escalón o si alguna carga falla).

## Hotfix 2: fondos grandes (titlebg/shopbg/splash) tampoco cargaban

El fondo del menú (titlebg, 153 KB fmt1) también salía como respaldo:
el exe enlazaba la `liblzp` del SDK y su descompresor fallaba en MIPS
con los streams grandes (arena, titlebg, shopbg, splash), pese a que el
pack es válido (verificado desempaquetando las 706 entradas en host).
Solución: el exe ahora compila la copia vendored `tools/lzp/*.c` (la
misma que usa el empaquetador), con `bit_buf` como `unsigned int` para
eliminar la dependencia de shifts aritméticos sobre negativos. El suelo
sigue embebido en crudo por seguridad. Exe: 1.642.496 B,
`_end=0x801CFCC8`.
