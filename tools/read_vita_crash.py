#!/usr/bin/env python3
"""Reads a PS Vita crash dump (ux0:data/psp2core-*.psp2dmp) and says where Poly Police died.

    python3 tools/read_vita_crash.py psp2core-....psp2dmp [eboot.bin or polypolice.vpk]

What it prints:
  - the app, the crashed thread and why it stopped (data abort, undefined instruction...)
  - its registers, and which module the PC and LR are in (with the offset)
  - the call chain from return addresses on the stack (inside the game)
  - with the matching eboot.bin / .vpk: the instructions around each game address, and
    which system function the crash was in (import stubs mapped to their NIDs; names come
    from vita-headers' db if --db points at it, or from the short list below)

The dump must come from the same build as the eboot (download that build's .vpk).
Disassembly needs capstone (pip install capstone); everything else is standard Python 3.
"""
import gzip
import os
import struct
import sys
import zipfile
import zlib

STOP_REASONS = {
    0: "no reason",
    0x30002: "undefined instruction",
    0x30003: "prefetch abort (jumped to a bad address)",
    0x30004: "data abort (read or wrote a bad address)",
    0x60080: "division by zero",
}
# A few NIDs worth knowing without vita-headers; --db adds all of them
KNOWN_NIDS = {
    0xD5D5FCCD: "sceGxmProgramGetParameterCount",
    0xBB58267D: "sceGxmProgramParameterGetContainerIndex",
    0x5C79D59A: "sceGxmProgramGetParameter",
}


def u32(b, o):
    return struct.unpack_from("<I", b, o)[0]


# ------------------------------------------------------------------ the core file

def load_core(path):
    raw = open(path, "rb").read()
    if raw[:2] == b"\x1f\x8b":
        raw = gzip.decompress(raw)
    if raw[:4] != b"\x7fELF":
        raise SystemExit("not a Vita crash dump: %s" % path)
    phoff, = struct.unpack_from("<I", raw, 0x1C)
    phnum, = struct.unpack_from("<H", raw, 0x2C)
    notes, segs = {}, []
    for i in range(phnum):
        p_type, off, vaddr, _, filesz, _, _, _ = struct.unpack_from("<8I", raw, phoff + i * 32)
        if p_type == 4:
            o, end = off, off + filesz
            while o < end:
                nsz, dsz, _ = struct.unpack_from("<3I", raw, o)
                o += 12
                name = raw[o:o + nsz].rstrip(b"\0").decode("latin1")
                o += (nsz + 3) & ~3
                notes[name] = raw[o:o + dsz]
                o += (dsz + 3) & ~3
        elif p_type == 1:
            segs.append((vaddr, raw[off:off + filesz]))
    return notes, segs


def threads(notes):
    t = notes.get("THREAD_INFO", b"")
    out, o = [], 8
    while o + 0xA0 <= len(t):
        size = u32(t, o)
        e = t[o:o + size]
        out.append({"uid": u32(e, 4), "name": e[8:40].split(b"\0")[0].decode("latin1"),
                    "stop": u32(e, 0x74), "pc": u32(e, 0x9C)})
        o += size
    return out


def registers(notes, uid):
    r = notes.get("THREAD_REG_INFO", b"")
    o = 8
    while o + 8 <= len(r):
        size, tid = struct.unpack_from("<2I", r, o)
        if tid == uid:
            return list(struct.unpack_from("<17I", r, o + 8))   # r0..r15, cpsr
        o += size
    return None


def modules(notes):
    """[(name, [(base, size), ...])] from MODULE_INFO: each module's name sits 0x24 into its
    record; after it come the segment count and, every 20 bytes, (?, attr, base, size, align)."""
    m = notes.get("MODULE_INFO", b"")
    out, seen = [], set()
    i = 0x24
    while i < len(m) - 0x40:
        name = m[i:i + 28].split(b"\0")[0]
        if len(name) >= 3 and all(32 < c < 127 for c in name) and m[i - 1:i] in (b"\0", b"") and name not in seen:
            for k in range(i + 28, min(i + 0x70, len(m) - 24), 4):
                n = u32(m, k)
                if not 1 <= n <= 4 or k + 4 + n * 20 > len(m):
                    continue
                seg = [(u32(m, k + 4 + j * 20 + 8), u32(m, k + 4 + j * 20 + 12)) for j in range(n)]
                if all(b >= 0x80000000 and 0 < sz < 0x8000000 for b, sz in seg):
                    out.append((name.decode(), seg))
                    seen.add(name)
                    break
            i += 28
        else:
            i += 4
    return out


def where(addr, mods):
    for name, segs in mods:
        for k, (base, size) in enumerate(segs):
            if base <= addr < base + size:
                return name, k, addr - base
    return None


# ------------------------------------------------------------------ the eboot

def load_eboot(path):
    """Returns (text bytes, text vaddr in the ELF, the ELF) from eboot.bin or a .vpk."""
    data = open(path, "rb").read()
    if data[:2] == b"PK":
        data = zipfile.ZipFile(path).read("eboot.bin")
    if data[:4] != b"SCE\0":
        raise SystemExit("%s isn't a Vita eboot.bin" % path)
    elfoff, phdroff, secinfo = struct.unpack_from("<QQ", data, 0x40)[0], struct.unpack_from("<Q", data, 0x48)[0], struct.unpack_from("<Q", data, 0x58)[0]
    elfsize, = struct.unpack_from("<Q", data, 0x18)
    ehdr = data[elfoff:elfoff + 0x34]
    phnum, = struct.unpack_from("<H", ehdr, 0x2C)
    elf = bytearray(elfsize)
    elf[0:0x34] = ehdr
    phs = []
    for i in range(phnum):
        ph = struct.unpack_from("<8I", data, phdroff + i * 32)
        off, length, comp, _ = struct.unpack_from("<4Q", data, secinfo + i * 32)
        seg = data[off:off + length]
        if comp == 2:
            seg = zlib.decompress(seg)
        elf[ph[1]:ph[1] + len(seg)] = seg
        phs.append(ph)
    text = phs[0]
    return bytes(elf[text[1]:text[1] + text[4]]), text[2], bytes(elf)


def import_stubs(text, text_va, elf):
    """{stub address (ELF vaddr): (library, nid)}"""
    entry, = struct.unpack_from("<I", elf, 0x18)   # module info offset in the text segment
    imp_top, imp_btm = struct.unpack_from("<2I", text, entry + 0x2C)
    stubs, o = {}, imp_top

    def at(va):
        return va - text_va
    while o < imp_btm:
        size, = struct.unpack_from("<H", text, o)
        if size == 0x34:
            nf = struct.unpack_from("<H", text, o + 6)[0]
            lib, fnid, fent = struct.unpack_from("<I", text, o + 0x14)[0], u32(text, o + 0x1C), u32(text, o + 0x20)
        else:
            nf = struct.unpack_from("<H", text, o + 6)[0]
            lib, fnid, fent = u32(text, o + 0x10), u32(text, o + 0x14), u32(text, o + 0x18)
        libname = text[at(lib):at(lib) + 40].split(b"\0")[0].decode("latin1") if text_va <= lib < text_va + len(text) else "?"
        for k in range(nf):
            stubs[u32(text, at(fent) + 4 * k)] = (libname, u32(text, at(fnid) + 4 * k))
        o += size if size else 0x34
    return stubs


def nid_names(db):
    names = dict(KNOWN_NIDS)
    if not db:
        return names
    for root, _, files in os.walk(db):
        for f in files:
            if f.endswith(".yml"):
                for line in open(os.path.join(root, f), encoding="utf-8", errors="replace"):
                    if ":" in line and "0x" in line:
                        k, v = line.strip().split(":", 1)
                        v = v.strip()
                        if v.startswith("0x"):
                            try:
                                names[int(v, 16)] = k.strip()
                            except ValueError:
                                pass
    return names


def disasm(text, text_va, va, before=10, after=2):
    try:
        import capstone
    except ImportError:
        return ["  (pip install capstone to see the instructions)"]
    md = capstone.Cs(capstone.CS_ARCH_ARM, capstone.CS_MODE_THUMB)
    start = max(text_va, (va & ~1) - before * 4)
    lines = []
    for ins in md.disasm(text[start - text_va:(va & ~1) - text_va + after * 4], start):
        mark = "  <--" if ins.address + ins.size == (va & ~1) else ""
        lines.append("    %08x  %-8s %s%s" % (ins.address, ins.mnemonic, ins.op_str, mark))
    return lines


# ------------------------------------------------------------------ report

def main(argv):
    args = [a for a in argv if not a.startswith("--")]
    db = None
    for i, a in enumerate(argv):
        if a == "--db" and i + 1 < len(argv):
            db = argv[i + 1]
            args = [x for x in args if x != db]
    if not args:
        print(__doc__)
        return 1
    notes, segs = load_core(args[0])
    import re
    app = " / ".join(x.decode("latin1") for x in re.findall(rb"[\x20-\x7e]{3,}", notes.get("APP_INFO", b""))[:2])
    print("App: %s" % app)
    mods = modules(notes)
    crashed = [t for t in threads(notes) if t["stop"]]
    if not crashed:
        print("No thread stopped with an error in this dump.")
        return 0
    game = next(((n, s) for n, s in mods if n.endswith(".elf")), None)
    eboot = None
    if len(args) > 1 and game:
        text, text_va, elf = load_eboot(args[1])
        if len(text) != game[1][0][1]:
            print("WARNING: this eboot's code is %d bytes, the crashed one had %d: different builds." % (len(text), game[1][0][1]))
        eboot = (text, text_va, elf, import_stubs(text, text_va, elf), nid_names(db))

    def describe(addr):
        w = where(addr, mods)
        return "%08x" % addr + ("  (%s seg %d +0x%x)" % w if w else "  (a system module)")

    def to_elf(addr):
        return addr - game[1][0][0] + eboot[1]

    for t in crashed:
        print("")
        print("Thread %s: %s" % (t["name"], STOP_REASONS.get(t["stop"], "stop reason 0x%x" % t["stop"])))
        regs = registers(notes, t["uid"])
        if not regs:
            continue
        names = ["r0", "r1", "r2", "r3", "r4", "r5", "r6", "r7", "r8", "r9", "r10", "r11", "r12", "sp", "lr", "pc"]
        print("  " + "  ".join("%s=%08x" % (names[k], regs[k]) for k in range(8)))
        print("  " + "  ".join("%s=%08x" % (names[k], regs[k]) for k in range(8, 16)))
        print("  PC " + describe(regs[15]))
        print("  LR " + describe(regs[14]))
        sp, lr = regs[13], regs[14]
        chain = [lr]
        for base, data in segs:
            if base <= sp < base + len(data):
                for o in range(sp - base, min(len(data), sp - base + 0x800), 4):
                    v = u32(data, o)
                    w = where(v, mods)
                    if v & 1 and w and w[0] == (game[0] if game else None) and w[1] == 0 and v not in chain:
                        chain.append(v)
                break
        if game:
            print("  Called from (newest first, return addresses in %s):" % game[0])
            for v in chain:
                w = where(v, mods)
                if w and w[0] == game[0]:
                    print("    +0x%06x%s" % (w[2], "  (ELF 0x%08x)" % to_elf(v) if eboot else ""))
        if eboot:
            text, text_va, elf, stubs, nids = eboot
            # The call just before LR: if it goes to an import stub, that's the system function
            site = to_elf(lr)
            print("")
            print("  Code before LR (the call that crashed):")
            for line in disasm(text, text_va, site):
                print(line)
                parts = line.split()
                if len(parts) >= 3 and parts[1] in ("bl", "blx") and "#" in line:
                    try:
                        target = int(line.split("#")[-1].split()[0], 16)
                    except ValueError:
                        continue
                    if target in stubs:
                        lib, nid = stubs[target]
                        print("        -> %s %s (NID 0x%08X)" % (lib, nids.get(nid, "?"), nid))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
