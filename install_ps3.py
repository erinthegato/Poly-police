#!/usr/bin/env python3
"""
Poly Police one-click PS3 install.

Double-click INSTALL_PS3.bat (Windows) or run ./install_ps3.sh (Mac/Linux).
Keep it in the same folder as install_vita.py (they share code).

Your PS3 needs HEN or CFW with webMAN MOD (it runs an FTP server and can install
packages remotely). The first time, it asks for the PS3's IP address
(Settings > Network Settings > Settings and Connection Status List).

What it does, in order:
  1. asks GitHub for the newest Poly Police build (the "latest" release)
  2. downloads polypolice.pkg (skipped if you already have that exact build)
  3. sends it to the PS3 over FTP: /dev_hdd0/packages/polypolice.pkg
  4. asks webMAN to install it. If webMAN can't be reached, it tells you where
     to find it in Package Manager instead (one button press on the PS3)

Only uses what comes with Python 3 -- nothing to pip install.
"""
import ftplib
import os
import socket
import sys
import time
import urllib.parse
import urllib.request
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
try:
    import install_vita as iv   # the shared parts: GitHub download, progress bar, FTP upload, log
except ImportError:
    print("install_vita.py has to be in the same folder as install_ps3.py.")
    if os.name == "nt":
        input("Press Enter to close...")
    sys.exit(1)

say, fail = iv.say, iv.fail
CONFIG = HERE / "install_ps3_config.txt"
ASSET = "polypolice.pkg"
PKG_DIR = "/dev_hdd0/packages"
BUILD_FILE = PKG_DIR + "/polypolice_build.txt"   # which release build was last sent
GAME_DIR = "/dev_hdd0/game/PPOL00027/USRDIR"
LOGS = HERE / "ps3_logs"
FTP_PORT = 21
HTTP_PORT = 80


def ask_ip():
    say("Your PS3's IP address:")
    say("  On the PS3: Settings > Network Settings > Settings and Connection Status List.")
    say("  Type the IP Address shown there, like 192.168.1.40")
    while True:
        text = input("  IP: ").strip()
        if iv.valid_ip(text):
            return text
        say("  That doesn't look like an IP address. Try again.")


def connect(ip, port):
    ftp = ftplib.FTP()
    try:
        ftp.connect(ip, port, timeout=10)
        ftp.login()
    except (OSError, socket.timeout, ftplib.Error) as e:
        fail("Couldn't connect to your PS3's FTP at %s:%d (%s)." % (ip, port, e), [
            "- Is the PS3 on, on the same network as this PC, and on the XMB?",
            "- Is webMAN MOD running (it starts with HEN/CFW)? Its FTP server is on port 21.",
            "- Did the IP change? Delete install_ps3_config.txt to type it again.",
        ])
    ftp.set_pasv(True)
    return ftp


def webman(ip, port, path, timeout=8):
    """Asks webMAN's web server for a page; returns its text, or None if webMAN isn't there."""
    url = "http://%s:%d%s" % (ip, port, urllib.parse.quote(path))
    try:
        with urllib.request.urlopen(urllib.request.Request(url, headers={"User-Agent": "poly-police-installer"}), timeout=timeout) as r:
            return r.read(200000).decode("utf-8", errors="replace")
    except Exception:
        return None


def main(argv):
    ip_arg = local = None
    ftp_port, http_port = FTP_PORT, HTTP_PORT
    for i, a in enumerate(argv):
        if a == "--ip" and i + 1 < len(argv):
            ip_arg = argv[i + 1]
        if a == "--pkg" and i + 1 < len(argv):
            local = Path(argv[i + 1])
        if a == "--ftp-port" and i + 1 < len(argv):
            ftp_port = int(argv[i + 1])
        if a == "--http-port" and i + 1 < len(argv):
            http_port = int(argv[i + 1])

    say("=" * 56)
    say("  Poly Police -- one-click PS3 install")
    say("=" * 56)
    iv.CONFIG = CONFIG            # the PS3's settings live in their own file
    cfg = iv.load_config()
    if ip_arg:
        cfg["ps3_ip"] = ip_arg
    if not cfg.get("ps3_ip"):
        cfg["ps3_ip"] = ask_ip()
        iv.save_config(cfg)
    ip = cfg["ps3_ip"]

    newest = ""
    say("")
    if local:
        say("[1/3] Using %s" % local)
        if not local.exists():
            fail("%s doesn't exist." % local)
        pkg = local
    else:
        say("[1/3] Getting the newest build from GitHub")
        iv.ASSET = ASSET
        asset = iv.latest_asset()
        newest = asset.get("updated_at", "")
        pkg = iv.DOWNLOADS / ASSET
        iv.download(asset, pkg)
    if pkg.read_bytes()[:4] != b"\x7fPKG":
        fail("%s isn't a PS3 package." % pkg.name, ["Delete the downloads folder and run the installer again."])

    say("")
    say("[2/3] Sending it to your PS3 at %s" % ip)
    ftp = connect(ip, ftp_port)
    # How did the game's last start go? (its boot log, next to EBOOT.BIN)
    LOGS.mkdir(exist_ok=True)
    if iv.fetch(ftp, GAME_DIR + "/boot_log.txt", LOGS / "boot_log.txt"):
        say("  copied the game's boot log to ps3_logs")
        iv.summarize_boot_log(LOGS / "boot_log.txt", "ps3_logs")
    _, new_sha = iv.build_line(ftp, BUILD_FILE, newest, "PS3")
    iv.make_dirs(ftp, PKG_DIR, set())
    remote = PKG_DIR + "/" + ASSET
    with open(pkg, "rb") as f:
        iv.upload(ftp, f, pkg.stat().st_size, remote, ASSET)
    if newest:
        iv.write_remote_text(ftp, BUILD_FILE, "build=%s\nsha=%s\n" % (newest, new_sha))
    try:
        ftp.quit()
    except Exception:
        pass

    say("")
    say("[3/3] Installing it")
    home = webman(ip, http_port, "/")
    if home is not None and "webman" in home.lower():
        webman(ip, http_port, "/popup.ps3/Poly Police: installing the new build...")
        answer = webman(ip, http_port, "/install.ps3" + remote, timeout=120)
        if answer is not None:
            say("  webMAN is installing it -- watch the PS3's screen.")
            say("  When it's done, start Poly Police from the Game column.")
            say("")
            return
        say("  webMAN didn't answer the install request.")
    else:
        say("  webMAN's web page didn't answer, so the PS3 can't be told to install it from here.")
    say("")
    say("  One step on the PS3:")
    say("    Game > Package Manager > Install Package Files > Standard,")
    say("    then pick polypolice.pkg (it's already on the PS3's hard drive).")
    say("")


if __name__ == "__main__":
    iv.LOG = HERE / "install_ps3_log.txt"
    iv._open_log()
    code = 0
    try:
        main([a for a in sys.argv[1:] if a != "--no-pause"])
    except KeyboardInterrupt:
        say("\n  Stopped.")
        code = 1
    except SystemExit as e:
        code = e.code if isinstance(e.code, int) else 1
    except Exception:
        import traceback
        say("")
        say("  [FAIL] Something went wrong. Please send this to the developer:")
        say("")
        traceback.print_exc()
        code = 1
    finally:
        if os.name == "nt" and "--no-pause" not in sys.argv:
            try:
                input("Press Enter to close...")
            except EOFError:
                pass
    sys.exit(code)
