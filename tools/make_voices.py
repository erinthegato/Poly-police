#!/usr/bin/env python3
"""Packs the voiced lines into pkgfiles/USRDIR/voices.bin (PS3: next to EBOOT.BIN; the Vita
build puts it in the .vpk).

Input: one take per speaker in assets/voices/, the speaker's lines read in the order listed in
source/game/Voices.h with a clear pause between them (ElevenLabs: "[long pause]" between lines):
    dispatch.mp3  air.mp3  k9.mp3  kowalski.mp3  reyes.mp3  suspect.mp3  suspect_f.mp3
Each take is split at its pauses into exactly that many clips (the longest gaps win), trimmed,
levelled, and stored as 16 kHz mono IMA ADPCM. Speakers without a file are skipped; the game
shows subtitles for any line it has no voice for.

Or one file per line: assets/voices/lines/<LINE ID>.mp3 (for example DSP_PURSUIT.mp3). A
per-line file wins over the speaker's take, so a few lines can be recorded on their own.

Usage: python3 tools/make_voices.py [--check]   (needs ffmpeg and numpy)
"""
import os, re, struct, subprocess, sys
import numpy as np

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
RATE = 16000
SPB = 256   # samples per ADPCM block
FILES = {"SPK_DISPATCH": "dispatch.mp3", "SPK_AIR": "air.mp3", "SPK_K9": "k9.mp3",
         "SPK_KOWALSKI": "kowalski.mp3", "SPK_REYES": "reyes.mp3", "SPK_SUSPECT": "suspect.mp3", "SPK_SUSPECT_F": "suspect_f.mp3",
         "SPK_DISPATCH2": "dispatch2.mp3", "SPK_DESK": "desk.mp3", "SPK_LT": "lieutenant.mp3", "SPK_JUDGE": "judge.mp3"}

STEPS = [7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97,
         107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796,
         876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871,
         5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623,
         27086, 29794, 32767]
ADJ = [-1, -1, -1, -1, 2, 4, 6, 8, -1, -1, -1, -1, 2, 4, 6, 8]


def lines():
    """(id, speaker, text) in the order of Voices.h"""
    src = open(os.path.join(ROOT, "source", "game", "Voices.h")).read()
    return re.findall(r'VO\((\w+),\s*(SPK_\w+),\s*"([^"]*)"\)', src)


def decode(path):
    raw = subprocess.run(["ffmpeg", "-loglevel", "error", "-i", path, "-ac", "1", "-ar", str(RATE), "-f", "s16le", "-"],
                         check=True, capture_output=True).stdout
    return np.frombuffer(raw, dtype="<i2").astype(np.float32) / 32768.0


TARGET_RMS = 0.11   # every line at the same loudness: a shout and a calm radio call sit together


def level(c):
    """Even loudness: scale the speech (the louder 20 ms frames) to TARGET_RMS, then round off peaks."""
    win = int(0.02 * RATE)
    n = len(c) // win
    if n == 0:
        return c
    env = np.sqrt(np.mean(c[:n * win].reshape(n, win) ** 2, axis=1))
    speech = env[env > float(np.max(env)) * 0.15]
    rms = float(np.sqrt(np.mean(speech ** 2))) if len(speech) else float(np.max(env))
    c = c * (TARGET_RMS / max(rms, 1e-6))
    return np.tanh(c * 1.1) / np.tanh(1.1)   # soft limiter: peaks never clip


def trim(x):
    """One line on its own: cut the silence off both ends and level it."""
    win = int(0.02 * RATE)
    frames = len(x) // win
    if frames == 0:
        return x
    env = np.sqrt(np.mean(x[:frames * win].reshape(frames, win) ** 2, axis=1))
    idx = np.where(env > max(0.01, float(np.max(env)) * 0.04))[0]
    if len(idx) == 0:
        return x
    c = x[max(0, idx[0] * win - int(0.03 * RATE)):min(len(x), (idx[-1] + 1) * win + int(0.08 * RATE))].copy()
    f = min(len(c) // 8, int(0.02 * RATE))
    if f > 0:
        c[:f] *= np.linspace(0, 1, f); c[-f:] *= np.linspace(1, 0, f)
    return level(c)


def split(x, n):
    """Cut a take into n clips at its n-1 longest pauses."""
    win = int(0.02 * RATE)
    frames = len(x) // win
    env = np.sqrt(np.mean(x[:frames * win].reshape(frames, win) ** 2, axis=1))
    loud = env > max(0.01, float(np.max(env)) * 0.04)
    gaps, start = [], None   # runs of quiet frames between loud ones
    for i, l in enumerate(loud):
        if not l and start is None:
            start = i
        elif l and start is not None:
            if start > 0:
                gaps.append((i - start, start, i))
            start = None
    if len(gaps) < n - 1:
        raise SystemExit("only %d pauses found, need %d: put clearer pauses between the lines" % (len(gaps), n - 1))
    cuts = sorted(sorted(gaps, reverse=True)[:n - 1], key=lambda g: g[1])
    bounds, prev = [], 0
    for _, a, b in cuts:
        mid = (a + b) // 2
        bounds.append((prev, mid))
        prev = mid
    bounds.append((prev, frames))
    clips = []
    for a, b in bounds:
        seg = loud[a:b]
        idx = np.where(seg)[0]
        lo = a + (idx[0] if len(idx) else 0)
        hi = a + (idx[-1] + 1 if len(idx) else b - a)
        c = x[max(0, lo * win - int(0.03 * RATE)):min(len(x), hi * win + int(0.08 * RATE))].copy()
        f = min(len(c) // 8, int(0.02 * RATE))
        if f > 0:
            c[:f] *= np.linspace(0, 1, f); c[-f:] *= np.linspace(1, 0, f)
        c = level(c)
        clips.append(c)
    return clips


def adpcm(x):
    """Mono IMA ADPCM blocks matching source/game/Adpcm.h (predictor, index, pad, nibbles)."""
    pcm = np.clip(np.round(x * 32767.0), -32768, 32767).astype(np.int32)
    blocks = (len(pcm) + SPB - 1) // SPB
    pcm = np.concatenate([pcm, np.zeros(blocks * SPB - len(pcm), dtype=np.int32)])
    out = bytearray()
    index = 0
    for b in range(blocks):
        blk = pcm[b * SPB:(b + 1) * SPB]
        pred = int(blk[0])
        out += struct.pack("<hBB", pred, index, 0)
        nibs = [0]   # the first sample is the predictor itself
        for s in blk[1:]:
            step = STEPS[index]
            diff = int(s) - pred
            nib = 0
            if diff < 0:
                nib, diff = 8, -diff
            if diff >= step: nib |= 4; diff -= step
            if diff >= step >> 1: nib |= 2; diff -= step >> 1
            if diff >= step >> 2: nib |= 1
            # decode exactly like the game, so the encoder stays in step with it
            d = step >> 3
            if nib & 4: d += step
            if nib & 2: d += step >> 1
            if nib & 1: d += step >> 2
            pred = max(-32768, min(32767, pred - d if nib & 8 else pred + d))
            index = max(0, min(88, index + ADJ[nib]))
            nibs.append(nib)
        for k in range(0, SPB, 2):
            out.append((nibs[k] & 15) | ((nibs[k + 1] & 15) << 4))
    return bytes(out), blocks


def main():
    table = lines()
    by_speaker = {}
    for vid, spk, text in table:
        by_speaker.setdefault(spk, []).append((vid, text))
    if "--check" in sys.argv:
        for spk, ls in by_speaker.items():
            print("%-13s %-14s %2d lines" % (spk, FILES[spk], len(ls)))
            for vid, text in ls:
                print("    %-14s %s%s" % (vid, text, "   [file]" if os.path.exists(os.path.join(ROOT, "assets", "voices", "lines", vid + ".mp3")) else ""))
        return
    entries, data = [], bytearray()
    for spk, ls in by_speaker.items():
        path = os.path.join(ROOT, "assets", "voices", FILES[spk])
        clips = split(decode(path), len(ls)) if os.path.exists(path) else [None] * len(ls)
        for (vid, text), c in zip(ls, clips):
            single = os.path.join(ROOT, "assets", "voices", "lines", vid + ".mp3")
            if os.path.exists(single):
                c = trim(decode(single))
            if c is None:
                continue
            enc, blocks = adpcm(c)
            entries.append((vid, len(c), blocks, enc))
            print("  %-14s %4.1f s  peak %.2f  %s" % (vid, len(c) / RATE, float(np.max(np.abs(c))), text))
    head = 20 + 36 * len(entries)
    out = bytearray(b"PPVO" + struct.pack("<IIII", 1, RATE, SPB, len(entries)))
    offset = head
    for vid, frames, blocks, enc in entries:
        out += vid.encode()[:24].ljust(24, b"\0") + struct.pack("<III", offset, frames, blocks)
        offset += len(enc)
    for _, _, _, enc in entries:
        out += enc
    dst = os.path.join(ROOT, "pkgfiles", "USRDIR", "voices.bin")
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    open(dst, "wb").write(out)
    print("wrote %s: %d lines, %d KB" % (dst, len(entries), len(out) // 1024))


if __name__ == "__main__":
    main()
