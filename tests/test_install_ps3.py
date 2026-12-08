#!/usr/bin/env python3
"""Tests the PS3 installer against a pretend webMAN MOD: an FTP server and its web page.
Needs pyftpdlib. Run: python3 tests/test_install_ps3.py"""
import io
import sys
import tempfile
import threading
from http.server import BaseHTTPRequestHandler, HTTPServer
from pathlib import Path

from pyftpdlib.authorizers import DummyAuthorizer
from pyftpdlib.handlers import FTPHandler
from pyftpdlib.servers import FTPServer

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
import install_ps3 as ip3  # noqa: E402
import install_vita as iv  # noqa: E402

fails = 0
requests = []
WEBMAN = [True]


def check(ok, what):
    global fails
    print(("  ok    " if ok else "  FAIL  ") + what)
    if not ok:
        fails += 1


class WebMan(BaseHTTPRequestHandler):
    def do_GET(self):
        if not WEBMAN[0]:
            self.send_response(404); self.end_headers(); return
        requests.append(self.path)
        self.send_response(200)
        self.end_headers()
        self.wfile.write(b"<html>webMAN MOD 1.47</html>")

    def log_message(self, *a):
        pass


def run(args):
    out = io.StringIO()
    old = sys.stdout
    sys.stdout = out
    try:
        ip3.main(args)
    finally:
        sys.stdout = old
    return out.getvalue()


def main():
    tmp = Path(tempfile.mkdtemp())
    root = tmp / "ps3"
    (root / "dev_hdd0").mkdir(parents=True)
    ip3.CONFIG = tmp / "cfg.txt"
    auth = DummyAuthorizer()
    auth.add_anonymous(str(root), perm="elradfmwMT")
    FTPHandler.authorizer = auth
    ftp = FTPServer(("127.0.0.1", 0), FTPHandler)
    fport = ftp.socket.getsockname()[1]
    threading.Thread(target=ftp.serve_forever, kwargs={"timeout": 0.2}, daemon=True).start()
    web = HTTPServer(("127.0.0.1", 0), WebMan)
    hport = web.server_address[1]
    threading.Thread(target=web.serve_forever, daemon=True).start()

    pkg = tmp / "polypolice.pkg"
    pkg.write_bytes(b"\x7fPKG" + b"x" * 50000)
    args = ["--pkg", str(pkg), "--ip", "127.0.0.1", "--ftp-port", str(fport), "--http-port", str(hport)]

    ip3.LOGS = tmp / "ps3_logs"
    (root / "dev_hdd0/game/PPOL00027/USRDIR").mkdir(parents=True)
    (root / "dev_hdd0/game/PPOL00027/USRDIR/boot_log.txt").write_text("    0.10 s  starting (build abc1234 2026-12-08)\n    1.20 s  building models\n")
    print("with webMAN")
    log = run(args)
    sent = root / "dev_hdd0/packages/polypolice.pkg"
    check(sent.exists() and sent.read_bytes() == pkg.read_bytes(), "the package lands in /dev_hdd0/packages")
    check(any(r.startswith("/install.ps3/dev_hdd0/packages/polypolice.pkg") for r in requests), "webMAN is asked to install it")
    check("webMAN is installing it" in log, "it says the PS3 is installing")
    check((ip3.LOGS / "boot_log.txt").exists() and 'STOPPED at: "building models"' in log, "the PS3's boot log is copied and read")

    print("without webMAN's web page")
    WEBMAN[0] = False
    log = run(args)
    check("Package Manager > Install Package Files > Standard" in log, "it says where to install it by hand")

    print("not a package")
    bad = tmp / "bad.pkg"
    bad.write_bytes(b"nope")
    try:
        run(["--pkg", str(bad), "--ip", "127.0.0.1", "--ftp-port", str(fport)])
        check(False, "a file that isn't a PS3 package is refused")
    except SystemExit:
        check(True, "a file that isn't a PS3 package is refused")

    ftp.close_all()
    web.shutdown()
    print("%d failures" % fails)
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
