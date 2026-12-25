#!/usr/bin/env python3
"""Convierte la música del repo (mp3) a .VAG (SPU-ADPCM PS1) calidad retro.

- Mono, ~11025 Hz (estilo PS1/Crash Bandicoot).
- Loop infinito por flags de bloque:0x06 (loop start) /0x03 (loop end+repeat).
- Genera build/audio_raw/mu_<pista>.vag listos para empaquetar en audio.lzp.

Uso: python3 tools/make_audio.py <ruta_repo_BrotatoSC>
"""
import os
import struct
import sys

import numpy as np
import soundfile as sf

RATE = 11025          # Hz — calidad estándar PS1
SECONDS = 8   # loops cortos: el pack de musica comparte la RAM de 2 MB con el arena de texturas (400 KB)          # duración de cada loop
COEF = [(0, 0), (60, 0), (115, -52), (98, -55), (122, -60)]

# pista -> (archivo origen, nombre de salida)
TRACKS = [
    ("resources/music/after-midnight by luke-melville Artlist.mp3", "mu_menu"),
    ("resources/music/time-jumper by 2050 Artlist.mp3", "mu_shop"),
    ("resources/music/density-wave by _aviad-zinemanas__ Artlist.mp3", "mu_battle"),
]


def resample(x, src_rate, dst_rate):
    n = int(round(len(x) * dst_rate / src_rate))
    t_old = np.arange(len(x)) / src_rate
    t_new = np.arange(n) / dst_rate
    return np.interp(t_new, t_old, x)


def pick_window(mono, rate, seconds):
    """Elige la ventana de N segundos con energía más estable."""
    need = int(seconds * rate)
    if len(mono) <= need:
        return mono
    # RMS de ventanas de0.5 s
    hop = rate // 2
    rms = [np.sqrt(np.mean(mono[i:i + hop] ** 2)) for i in range(0, len(mono) - hop, hop)]
    win = seconds * 2  # ventanas de0.5 s
    best_i, best_score = 0, -1e18
    for i in range(0, len(rms) - win):
        seg = rms[i:i + win]
        m = float(np.mean(seg))
        s = float(np.std(seg))
        score = m - s * 1.5   # energía alta y constante
        if score > best_score:
            best_score, best_i = score, i
    start = best_i * hop
    return mono[start:start + need]


def decode_block(block, prev, older):
    """Decodifica un bloque SPU-ADPCM de16 bytes ->28 muestras + nuevo estado."""
    shift = block[0] & 0x0F
    filt = (block[0] >> 4) & 0x07
    if shift > 12:
        shift = 9
    if filt > 4:
        filt = 4
    p0, p1 = COEF[filt]
    out = np.empty(28, dtype=np.float64)
    for i in range(28):
        byte = block[2 + i // 2]
        nib = (byte & 0x0F) if (i % 2 == 0) else ((byte >> 4) & 0x0F)
        if nib >= 8:
            nib -= 16
        s = nib << shift
        s += (int(prev) * p0 + int(older) * p1 + 32) >> 6
        s = max(-32768, min(32767, s))
        out[i] = s
        older, prev = prev, s
    return out, prev, older


def encode_block(samples, prev, older, loop_flag):
    """Elige (shift, filtro) con menor error cuadrático y codifica el bloque."""
    best = None
    for filt in range(5):
        for shift in range(0, 13):
            p, o = prev, older
            nibbles = []
            err = 0.0
            p0, p1 = COEF[filt]
            for target in samples:
                pred = (int(p) * p0 + int(o) * p1 + 32) >> 6
                delta = int(target) - pred
                nib = delta >> shift if shift else delta
                nib = max(-8, min(7, nib))
                s = (nib << shift) + pred
                s = max(-32768, min(32767, s))
                err += (s - target) ** 2
                nibbles.append(nib)
                o, p = p, s
            if best is None or err < best[0]:
                best = (err, filt, shift, nibbles, p, o)
    _, filt, shift, nibbles, p, o = best
    block = bytearray(16)
    block[0] = (filt << 4) | shift
    block[1] = loop_flag
    for i, nib in enumerate(nibbles):
        v = nib & 0x0F
        if i % 2 == 0:
            block[2 + i // 2] |= v
        else:
            block[2 + i // 2] |= v << 4
    return bytes(block), p, o


def encode_vag(mono, rate, name):
    """PCM mono float -> VAG completo con header de48 bytes."""
    # lead-in de16 bytes en cero (evita clicks al key-on)
    data = bytearray(b"\x00" * 16)
    prev, older = 0.0, 0.0
    n_blocks = (len(mono) + 27) // 28
    for b in range(n_blocks):
        seg = mono[b * 28:(b + 1) * 28]
        if len(seg) < 28:
            seg = np.pad(seg, (0, 28 - len(seg)))
        if b == 0:
            flag = 0x06   # loop start + repeat
        elif b == n_blocks - 1:
            flag = 0x03   # loop end + repeat -> salta al loop start
        else:
            flag = 0x00
        blk, prev, older = encode_block(seg, prev, older, flag)
        data += blk
    header = struct.pack(
        ">4sIIII5H H16s",
        b"VAGp", 0x20, 0, len(data), rate, 0, 0, 0, 0, 0, 1, name[:15].ljust(15, b"\0"),
    )
    return bytes(header) + bytes(data)


def main():
    root = sys.argv[1] if len(sys.argv) > 1 else "/home/user/brotato-ps3/BrotatoSC"
    out_dir = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "build", "audio_raw")
    os.makedirs(out_dir, exist_ok=True)
    for rel, out_name in TRACKS:
        path = os.path.join(root, rel)
        if not os.path.isfile(path):
            print(f"  !! falta {rel}")
            continue
        x, sr = sf.read(path, dtype="float64", always_2d=True)
        mono = x.mean(axis=1)
        mono = pick_window(mono, sr, SECONDS)
        mono = resample(mono, sr, RATE)
        # normalizar + fades cortos en los extremos (evita pops en el loop)
        peak = float(np.max(np.abs(mono))) or 1.0
        mono = mono / peak * 0.92 * 32767.0   # float -> PCM16
        fade = int(0.05 * RATE)
        mono[:fade] *= np.linspace(0, 1, fade)
        mono[-fade:] *= np.linspace(1, 0, fade)
        vag = encode_vag(mono, RATE, out_name.encode())
        out_path = os.path.join(out_dir, out_name + ".vag")
        with open(out_path, "wb") as f:
            f.write(vag)
        # verificación: decodificar y comparar (calidad del encoder)
        dec = []
        prev = older = 0.0
        for off in range(64, len(vag), 16):  # salta header48 + lead-in16
            out, prev, older = decode_block(vag[off:off + 16], prev, older)
            dec.extend(out)
        dec = np.array(dec[:len(mono)])
        rms_orig = float(np.sqrt(np.mean(mono ** 2))) or 1.0
        rms_err = float(np.sqrt(np.mean((dec - mono) ** 2)))
        print(f"OK {out_name}: {len(mono)/RATE:.1f}s @ {RATE} Hz -> "
              f"{len(vag)} bytes (err {20*np.log10(rms_err/rms_orig):.1f} dB)")


if __name__ == "__main__":
    main()
