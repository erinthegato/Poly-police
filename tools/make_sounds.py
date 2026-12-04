#!/usr/bin/env python3
"""Packs the game's sound effects (assets/sfx/*.mp3) into data/sounds.bin.

Every sound is decoded with ffmpeg to 22050 Hz mono, trimmed, normalized and (for
looping sounds) given a seamless loop by crossfading its end into its start.
The PS3 build embeds data/sounds.bin; the game reads it with SoundBank.

File layout (all little endian):
  "PPSB" u32 version(1) u32 count
  count x { char name[16]; u32 rate; u32 offset_bytes; u32 samples; u32 flags(1=loop) }
  then the samples: int16 mono

Usage: python3 tools/make_sounds.py   (needs ffmpeg and numpy)
"""
import os, struct, subprocess, sys
import numpy as np

RATE = 22050
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

# name in the game, file, loop?, peak level, max seconds
SOUNDS = [
    ("siren_wail",  "siren_wail.mp3",  True,  0.90, 5.0),
    ("siren_yelp",  "siren_yelp.mp3",  True,  0.90, 4.0),
    ("engine",      "engine_idle.mp3", True,  0.85, 6.0),
    ("skid",        "tire_skid.mp3",   True,  0.80, 2.5),
    ("city",        "city_night.mp3",  True,  0.55, 20.0),
    ("radio",       "radio_chirp.mp3", False, 0.80, 2.0),
    ("crash",       "crash.mp3",       False, 0.95, 4.0),
    ("door",        "car_door.mp3",    False, 0.90, 1.5),
    ("tackle",      "tackle.mp3",      False, 0.90, 2.0),
    ("cuffs",       "handcuffs.mp3",   False, 0.80, 2.0),
    ("horn",        "horn.mp3",        False, 0.85, 2.5),
    ("shop_door",   "shop_door.mp3",   False, 0.75, 3.0),
]


def decode(path):
    raw = subprocess.run(["ffmpeg", "-loglevel", "error", "-i", path, "-ac", "1", "-ar", str(RATE),
                          "-f", "s16le", "-"], check=True, capture_output=True).stdout
    return np.frombuffer(raw, dtype="<i2").astype(np.float32) / 32768.0


def trim(x, thresh=0.01):
    loud = np.where(np.abs(x) > thresh)[0]
    if len(loud) == 0:
        return x
    a = max(0, loud[0] - int(0.005 * RATE))
    b = min(len(x), loud[-1] + int(0.05 * RATE))
    return x[a:b]


def make_loop(x, fade_s=0.3):
    # Skip the attack, keep a steady middle part, and crossfade its end into its start.
    x = x[int(len(x) * 0.08):int(len(x) * 0.96)]
    f = min(int(fade_s * RATE), len(x) // 4)
    head, body, tail = x[:f], x[f:len(x) - f], x[len(x) - f:]
    t = np.linspace(0.0, 1.0, f, dtype=np.float32)
    blended = tail * np.cos(t * np.pi / 2) + head * np.sin(t * np.pi / 2)   # equal-power crossfade
    return np.concatenate([blended, body])


def main():
    entries, blobs, offset = [], [], 0
    for name, fname, loop, peak, max_s in SOUNDS:
        path = os.path.join(ROOT, "assets", "sfx", fname)
        x = decode(path)
        if loop:
            # cut first, then loop, so the crossfade sits exactly at the loop point
            start = int(len(x) * 0.08)
            x = make_loop(x[:start + int((max_s + 0.4) * RATE)])
        else:
            x = trim(x)[:int(max_s * RATE)]
        if not loop:   # short fade out so a cut never clicks
            f = min(len(x) // 8, int(0.04 * RATE))
            x[-f:] *= np.linspace(1.0, 0.0, f, dtype=np.float32)
        x = x * (peak / max(1e-6, float(np.max(np.abs(x)))))
        pcm = np.clip(np.round(x * 32767.0), -32768, 32767).astype("<i2").tobytes()
        entries.append((name, RATE, offset, len(x), 1 if loop else 0))
        blobs.append(pcm)
        offset += len(pcm)
        print(f"  {name:11s} {len(x) / RATE:5.2f} s {'loop' if loop else ''}")
    header = b"PPSB" + struct.pack("<II", 1, len(entries))
    for name, rate, off, n, flags in entries:
        header += name.encode().ljust(16, b"\0")[:16] + struct.pack("<IIII", rate, off, n, flags)
    out = os.path.join(ROOT, "data", "sounds.bin")
    os.makedirs(os.path.dirname(out), exist_ok=True)
    with open(out, "wb") as fh:
        fh.write(header)
        for b in blobs:
            fh.write(b)
    print(f"wrote {out}: {os.path.getsize(out) / 1024:.0f} KB")


if __name__ == "__main__":
    sys.exit(main())
