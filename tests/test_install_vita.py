#!/usr/bin/env python3
"""Tests the Vita installer against a local FTP server laid out like VitaShell's.
Needs pyftpdlib (pip install pyftpdlib). Run: python3 tests/test_install_vita.py"""
import io
import sys
import tempfile
import threading
import zipfile
from pathlib import Path

from pyftpdlib.authorizers import DummyAuthorizer
from pyftpdlib.handlers import FTPHandler
from pyftpdlib.servers import FTPServer

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
import install_vita as iv  # noqa: E402

fails = 0


def check(ok, what):
    global fails
    print(("  ok    " if ok else "  FAIL  ") + what)
    if not ok:
        fails += 1


FREE = [None]   # bytes the fake Vita reports as free (None = no AVBL, like a server without it)


class VitaHandler(FTPHandler):
    proto_cmds = dict(FTPHandler.proto_cmds)
    proto_cmds["AVBL"] = dict(perm=None, auth=True, arg=None, help="Syntax: AVBL [<sp> path] (free space).")

    def ftp_AVBL(self, line):
        if FREE[0] is None:
            self.respond("502 Command not implemented.")
        else:
            self.respond("213 %d" % FREE[0])


def make_vpk(path, files):
    with zipfile.ZipFile(path, "w") as z:
        for name, data in files.items():
            z.writestr(name, data)


def run(vpk, port):
    out = io.StringIO()
    old = sys.stdout
    sys.stdout = out
    try:
        iv.main(["--vpk", str(vpk), "--ip", "127.0.0.1", "--port", str(port)])
    finally:
        sys.stdout = old
    return out.getvalue()


def main():
    tmp = Path(tempfile.mkdtemp())
    root = tmp / "vita"
    (root / "ux0:" / "data").mkdir(parents=True)
    (root / "ur0:" / "data").mkdir(parents=True)
    iv.CONFIG = tmp / "cfg.txt"
    iv.MANIFEST = tmp / "manifest.json"
    iv.LOGS = tmp / "vita_logs"

    auth = DummyAuthorizer()
    auth.add_anonymous(str(root), perm="elradfmwMT")
    handler = VitaHandler
    handler.authorizer = auth
    server = FTPServer(("127.0.0.1", 0), handler)
    port = server.socket.getsockname()[1]
    threading.Thread(target=server.serve_forever, kwargs={"timeout": 0.2}, daemon=True).start()

    files = {"eboot.bin": b"E" * 5000, "sce_sys/param.sfo": b"SFO",
             "sce_sys/livearea/contents/template.xml": b"<x/>", "voices.bin": b"V" * 20000}
    vpk = tmp / "polypolice.vpk"
    make_vpk(vpk, files)

    print("first install (game not on the Vita yet)")
    log = run(vpk, port)
    check((root / "ux0:/data/polypolice.vpk").exists(), "the VPK lands in ux0:data")
    check("WARNING] ur0:data/libshacccg.suprx is missing" in log, "warns when the shader compiler is missing")
    (root / "ur0:/data").mkdir(parents=True, exist_ok=True)
    (root / "ur0:/data/libshacccg.suprx").write_bytes(b"x")
    check("One-time step" in log, "it explains the one-time VitaShell install")

    print("update in place")
    (root / "ux0:/app/PPOL00027").mkdir(parents=True)
    log = run(vpk, port)
    check("shader compiler (libshacccg.suprx) found" in log, "finds the shader compiler")
    app = root / "ux0:/app/PPOL00027"
    check(all((app / n).read_bytes() == d for n, d in files.items()), "every file copied into ux0:app/PPOL00027")
    check("4 of 4 files changed" in log, "all 4 files were new")

    print("nothing changed")
    log = run(vpk, port)
    check("already has this build" in log, "a second run copies nothing")

    print("one file changed")
    files["eboot.bin"] = b"F" * 5000          # same size, different content
    make_vpk(vpk, files)
    log = run(vpk, port)
    check("1 of 4 files changed" in log and (app / "eboot.bin").read_bytes() == files["eboot.bin"],
          "only the changed eboot.bin is sent")

    print("file removed on the Vita")
    (app / "voices.bin").unlink()
    log = run(vpk, port)
    check((app / "voices.bin").exists(), "a missing file is sent again")

    print("free space")
    FREE[0] = 5 * 1048576            # 5 MB free: not enough for the update
    files["voices.bin"] = b"W" * 20000
    make_vpk(vpk, files)
    try:
        run(vpk, port)
        check(False, "a full memory card stops the update")
    except SystemExit:
        check((app / "voices.bin").read_bytes() != files["voices.bin"], "a full memory card stops the update before copying")
    FREE[0] = 4000 * 1048576
    log = run(vpk, port)
    check("free on ux0" in log and (app / "voices.bin").read_bytes() == files["voices.bin"], "with room it copies, and says how much is free")
    FREE[0] = None

    print("logs from the Vita")
    (root / "ux0:/data/PolyPolice").mkdir(parents=True, exist_ok=True)
    (root / "ux0:/data/PolyPolice/boot_log.txt").write_text(
        "    0.01 s  starting                           free: user 1 KB\n    0.40 s  compiling shaders                  free: user 1 KB\n")
    (root / "ux0:/data/psp2core-1796722617-0x00023e2a1d-eboot.bin.psp2dmp").write_bytes(b"dump")
    log = run(vpk, port)
    check((iv.LOGS / "boot_log.txt").exists(), "the boot log is copied off the Vita")
    check('STOPPED at: "compiling shaders"' in log, "it says where the last start stopped")
    check((iv.LOGS / "psp2core-1796722617-0x00023e2a1d-eboot.bin.psp2dmp").exists(), "the newest crash dump is copied")
    log = run(vpk, port)
    check("a new crash dump" not in log, "the same dump isn't reported twice")
    out = io.StringIO(); old = sys.stdout; sys.stdout = out
    try:
        iv.main(["--logs", "--ip", "127.0.0.1", "--port", str(port)])
    finally:
        sys.stdout = old
    check("copied to vita_logs" in out.getvalue() and "files changed" not in out.getvalue(), "--logs only copies the logs")

    print("build check")
    import types
    real_latest, real_download = iv.latest_asset, iv.download
    iv.latest_asset = lambda: {"updated_at": "2026-12-08T15:20:11Z", "size": vpk.stat().st_size, "browser_download_url": ""}
    def fake_download(asset, dest):
        dest.parent.mkdir(parents=True, exist_ok=True)
        dest.write_bytes(vpk.read_bytes())
    iv.download = fake_download
    def fake_github(path):
        if path.startswith("commits"):
            return [{"sha": "bbbbbbb1111"}]
        return {"commits": [{"commit": {"message": "Older change\n\nbody"}}, {"commit": {"message": "Newest change"}}]}
    real_github = iv.github_json
    iv.github_json = fake_github
    iv.DOWNLOADS = tmp / "dl"
    def run_net():
        out = io.StringIO(); old = sys.stdout; sys.stdout = out
        try:
            iv.main(["--ip", "127.0.0.1", "--port", str(port)])
        finally:
            sys.stdout = old
        return out.getvalue()
    log = run_net()
    check("on your Vita: unknown" in log, "a Vita without the build file: unknown")
    check((root / "ux0:/data/PolyPolice/installed_build.txt").read_text().split() == ["build=2026-12-08T15:20:11Z", "sha=bbbbbbb1111"], "the installed build and its commit are written to the Vita")
    log = run_net()
    check("you're up to date" in log, "next time: the Vita's build matches the newest")
    # An older build on the Vita: the changes since then are listed, newest first
    (root / "ux0:/data/PolyPolice/installed_build.txt").write_text("build=2026-12-07T10:00:00Z\nsha=aaaaaaa0000\n")
    log = run_net()
    check("what's new since your build" in log and log.index("Newest change") < log.index("Older change"), "the changelog since the Vita's build, newest first")
    iv.github_json = lambda path: None   # GitHub's API unreachable: no changelog, no error
    log = run_net()
    check("what's new" not in log and "Done" in log, "offline: the changelog is skipped quietly")
    iv.github_json = real_github
    iv.latest_asset, iv.download = real_latest, real_download

    print("bad VPK")
    (tmp / "bad.vpk").write_bytes(b"not a zip")
    try:
        run(tmp / "bad.vpk", port)
        check(False, "a damaged VPK stops the install")
    except SystemExit:
        check(True, "a damaged VPK stops the install")

    print("Vita not reachable")
    try:
        iv.main(["--vpk", str(vpk), "--ip", "127.0.0.1", "--port", "1"])
        check(False, "no Vita: clear error")
    except SystemExit:
        check(True, "no Vita: clear error")

    server.close_all()
    print("%d failures" % fails)
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
