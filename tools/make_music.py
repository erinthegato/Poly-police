#!/usr/bin/env python3
"""Converts the soundtrack (assets/music/*.mp3) into the game's compressed .adp format
in pkgfiles/USRDIR/music/, where the PS3 game loads it from.

Each track: decoded to 24 kHz stereo, levelled to the same loudness, looping tracks get
their end crossfaded into their start, then IMA ADPCM (4:1) with tools/adpcm_encode.cpp.
Usage: python3 tools/make_music.py   (needs ffmpeg, numpy and g++)
"""
import os, subprocess, sys, tempfile
import numpy as np

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
RATE = 24000
# game name, source file, loops?
TRACKS = [
    ("main",    "main_theme.mp3",   True),
    ("patrol",  "patrol.mp3",       True),
    ("pursuit", "pursuit.mp3",      True),
    ("tension", "tension.mp3",      True),
    ("arrest",  "arrest_sting.mp3", False),
    ("indoors", "indoors.mp3",      True),
]


def main():
    enc = os.path.join(tempfile.gettempdir(), "adpcm_encode")
    subprocess.run(["g++", "-O2", "-o", enc, os.path.join(ROOT, "tools", "adpcm_encode.cpp")], check=True)
    outdir = os.path.join(ROOT, "pkgfiles", "USRDIR", "music")
    os.makedirs(outdir, exist_ok=True)
    for name, fname, loop in TRACKS:
        raw = subprocess.run(["ffmpeg", "-loglevel", "error", "-i", os.path.join(ROOT, "assets", "music", fname),
                              "-ac", "2", "-ar", str(RATE), "-f", "s16le", "-"], check=True, capture_output=True).stdout
        x = np.frombuffer(raw, dtype="<i2").astype(np.float32).reshape(-1, 2) / 32768.0
        # Same loudness for every track (RMS), with headroom for sound effects on top
        rms = float(np.sqrt(np.mean(x ** 2))) + 1e-9
        x *= min(0.16 / rms, 0.95 / (float(np.max(np.abs(x))) + 1e-9))
        if loop:
            f = int(2.0 * RATE)
            t = np.linspace(0.0, 1.0, f, dtype=np.float32)[:, None]
            head, body, tail = x[:f], x[f:-f], x[-f:]
            x = np.concatenate([tail * np.cos(t * np.pi / 2) + head * np.sin(t * np.pi / 2), body])
        pcm = np.clip(np.round(x * 32767.0), -32768, 32767).astype("<i2")
        tmp = os.path.join(tempfile.gettempdir(), name + ".raw")
        pcm.tofile(tmp)
        out = os.path.join(outdir, name + ".adp")
        subprocess.run([enc, tmp, out, str(RATE), "2", "1" if loop else "0"], check=True)
        os.remove(tmp)
        print(f"  {name:8s} {len(x) / RATE:6.1f} s  {'loop' if loop else '    '}  {os.path.getsize(out) / 1048576:.1f} MB")


if __name__ == "__main__":
    sys.exit(main())
