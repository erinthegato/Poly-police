#!/usr/bin/env python3
"""Checks the Vita shaders before they ever reach a Vita (run by CI; python3 tools/check_vita_shaders.py).

The Vita compiles shaders when the game starts, so a broken one only shows up there, as a crash.
This catches what we can on a PC:
  1. shaders/vita/*.cg are up to date with the PS3 shaders (tools/make_vita_shaders.py)
  2. the renderer creates them as Cg shaders (GL_CG_*_SHADER_EXT). Plain GL_VERTEX_SHADER makes
     vitaGL treat them as GLSL and translate them, which broke them (the Dec 8 startup crash)
  3. no GLSL-only words in the Cg files
  4. every varying the pixel shader reads is written by the vertex shader, with semantics the
     Vita has (POSITION, TEXCOORD0-9, COLOR, WPOS)
  5. every shader the renderer loads is packed into the VPK (Makefile.vita)
  6. if NVIDIA's cgc is installed: each file compiles as Cg (gp4vp / gp4fp profiles), which
     catches syntax and type errors. The Vita's compiler is close to it, not identical.
Exits with 1 and says what's wrong if any check fails.
"""
import os
import re
import shutil
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
import make_vita_shaders as mvs  # noqa: E402

VITA = os.path.join(ROOT, "shaders", "vita")
RENDERER = os.path.join(ROOT, "source", "platform", "vita", "Renderer.cpp")
MAKEFILE = os.path.join(ROOT, "Makefile.vita")
GLSL_WORDS = ["#version", "gl_Position", "gl_FragColor", "gl_FragCoord", "varying ", "attribute ",
              "vec2 ", "vec3 ", "vec4 ", "mat4 ", "texture2D(", "precision "]
SEMANTICS = re.compile(r"^(POSITION|COLOR[01]?|WPOS|TEXCOORD[0-9])$")

problems = []


def problem(msg):
    problems.append(msg)
    print("  FAIL  " + msg)


def ok(msg):
    print("  ok    " + msg)


def read(path):
    with open(path, encoding="utf-8") as f:
        return f.read()


def main_params(text):
    m = re.search(r"void\s+main\s*\((.*?)\)\s*\{", text, re.S)
    if not m:
        return None
    out = []
    for raw in m.group(1).split("\n"):
        line = raw.split("//")[0].strip().rstrip(",").strip()
        if not line:
            continue
        sem = re.search(r":\s*(\w+)$", line)
        out.append((line.startswith("out "), line, sem.group(1) if sem else None))
    return out


def check_up_to_date():
    stale = []
    for name in sorted(os.listdir(os.path.join(ROOT, "shaders"))):
        base, ext = os.path.splitext(name)
        if ext not in (".vcg", ".fcg"):
            continue
        vertex = ext == ".vcg"
        want = mvs.convert(read(os.path.join(ROOT, "shaders", name)), vertex)
        path = os.path.join(VITA, base + ("_v.cg" if vertex else "_f.cg"))
        if not os.path.exists(path) or read(path) != want:
            stale.append(os.path.basename(path))
    if stale:
        problem("out of date: %s (run python3 tools/make_vita_shaders.py)" % ", ".join(stale))
    else:
        ok("shaders/vita matches the PS3 shaders")


def check_renderer():
    src = read(RENDERER)
    calls = re.findall(r"glCreateShader\(([^;]*)\);", src)
    bad = [c for c in calls if "GL_CG_VERTEX_SHADER_EXT" not in c or "GL_CG_FRAGMENT_SHADER_EXT" not in c]
    if not calls:
        problem("Renderer.cpp: no glCreateShader call found")
    elif bad:
        problem("Renderer.cpp creates shaders without GL_CG_*_SHADER_EXT (vitaGL would treat our Cg as GLSL): " + "; ".join(bad))
    else:
        ok("Renderer.cpp creates Cg shaders (GL_CG_*_SHADER_EXT)")
    return re.findall(r'"app0:(shaders/[\w.]+)"', src)


def check_files(loaded):
    mk = read(MAKEFILE)
    packed = set(re.findall(r"=([\w/.]+\.cg)\b", mk))
    missing = [p for p in loaded if p not in packed]
    if missing:
        problem("loaded by the renderer but not in the VPK (Makefile.vita): " + ", ".join(missing))
    else:
        ok("every shader the renderer loads is in the VPK (%d files)" % len(loaded))


def check_pairs():
    for vname in sorted(f for f in os.listdir(VITA) if f.endswith("_v.cg")):
        fname = vname.replace("_v.cg", "_f.cg")
        vtext, ftext = read(os.path.join(VITA, vname)), read(os.path.join(VITA, fname))
        for name, text in ((vname, vtext), (fname, ftext)):
            code = "\n".join(l.split("//")[0] for l in text.split("\n"))
            hits = [w.strip() for w in GLSL_WORDS if w in code]
            if hits:
                problem("%s: GLSL words in a Cg shader: %s" % (name, ", ".join(hits)))
        vp, fp = main_params(vtext), main_params(ftext)
        if vp is None or fp is None:
            problem("%s / %s: no main()" % (vname, fname))
            continue
        written = {sem for out, _, sem in vp if out and sem}
        for out, line, sem in vp + fp:
            if sem and not SEMANTICS.match(sem):
                problem("%s: semantic %s isn't one the Vita has (%s)" % (vname if (out, line, sem) in vp else fname, sem, line))
        if "POSITION" not in written:
            problem("%s: no POSITION output" % vname)
        for out, line, sem in fp:
            if not out and sem and sem.startswith("TEXCOORD") and sem not in written:
                problem("%s reads %s but %s never writes it" % (fname, sem, vname))
        tex = [s for s in written if s.startswith("TEXCOORD")]
        ok("%s -> %s: %d varyings line up" % (vname, fname, len(tex)))


def check_cgc():
    cgc = shutil.which("cgc")
    if not cgc:
        print("  skip  NVIDIA cgc isn't installed: Cg syntax not compiled here (CI's shaders job has it)")
        return
    for name in sorted(os.listdir(VITA)):
        if not name.endswith(".cg"):
            continue
        profile = "gp4vp" if name.endswith("_v.cg") else "gp4fp"
        with tempfile.TemporaryDirectory() as tmp:
            r = subprocess.run([cgc, "-quiet", "-profile", profile, "-entry", "main",
                                "-o", os.path.join(tmp, "out.asm"), os.path.join(VITA, name)],
                               capture_output=True, text=True)
        if r.returncode != 0:
            problem("%s doesn't compile as Cg (%s):\n%s" % (name, profile, (r.stdout + r.stderr).strip()))
        else:
            ok("%s compiles as Cg (%s)" % (name, profile))


def main():
    print("Vita shader checks")
    check_up_to_date()
    loaded = check_renderer()
    check_files(loaded)
    check_pairs()
    check_cgc()
    if problems:
        print("%d problem(s)" % len(problems))
        return 1
    print("all good")
    return 0


if __name__ == "__main__":
    sys.exit(main())
