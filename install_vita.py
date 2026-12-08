#!/usr/bin/env python3
"""
Poly Police one-click Vita installer.

Double-click INSTALL_VITA.bat (Windows) or run ./install_vita.sh (Mac/Linux).

The first time, it asks for your Vita's IP address (VitaShell shows it when
you press SELECT to start the FTP server). It remembers it after that.

What it does, in order:
  1. asks GitHub for the newest Poly Police build (the "latest" release)
  2. downloads polypolice.vpk (skipped if you already have that exact build)
  3. connects to VitaShell's FTP server on your Vita
  4. if Poly Police is already installed: copies only the changed files
     straight into ux0:app/PPOL00027 -- nothing to do on the Vita
     if it isn't installed yet: puts polypolice.vpk in ux0:data and tells
     you how to install it once in VitaShell (after that, updates are 1 click)

Only uses what comes with Python 3 -- nothing to pip install.
"""
import ftplib
import io
import json
import os
import socket
import sys
import time
import urllib.request
import zipfile
import zlib
from pathlib import Path

HERE = Path(__file__).resolve().parent
CONFIG = HERE / "install_vita_config.txt"
LOG = HERE / "install_vita_log.txt"             # every run is added here, for troubleshooting
MANIFEST = HERE / "install_vita_manifest.json"   # what's on the Vita, file -> crc
DOWNLOADS = HERE / "downloads"
LOGS = HERE / "vita_logs"                         # what the Vita had to say about the last start

REPO = "erinthegato/Poly-police"
RELEASE_API = "https://api.github.com/repos/%s/releases/tags/latest" % REPO
ASSET = "polypolice.vpk"
TITLE_ID = "PPOL00027"
BUILD_FILE = "/ux0:/data/PolyPolice/installed_build.txt"   # which release build the installer put on
APP_DIR = "/ux0:/app/" + TITLE_ID
DATA_DIR = "/ux0:/data"
DEFAULT_PORT = 1337


def say(msg=""):
    print(msg, flush=True)


def fail(msg, hint=None):
    say("")
    say("  [FAIL] " + msg)
    if hint:
        for line in hint:
            say("         " + line)
    say("")
    raise SystemExit(1)


# ---------------------------------------------------------------- config

def load_config():
    cfg = {}
    if CONFIG.exists():
        for line in CONFIG.read_text(encoding="utf-8").splitlines():
            if "=" in line and not line.strip().startswith("#"):
                k, v = line.split("=", 1)
                cfg[k.strip()] = v.strip()
    return cfg


def save_config(cfg):
    lines = ["# Poly Police Vita installer settings. Delete this file to be asked again."]
    lines += ["%s=%s" % (k, v) for k, v in sorted(cfg.items())]
    CONFIG.write_text("\n".join(lines) + "\n", encoding="utf-8")


def valid_ip(text):
    parts = text.split(".")
    return len(parts) == 4 and all(p.isdigit() and 0 <= int(p) <= 255 for p in parts)


def ask_ip():
    say("Your Vita's IP address:")
    say("  On the Vita, open VitaShell and press SELECT. It shows something")
    say("  like  ftp://192.168.1.23:1337  -- type the 192.168.1.23 part.")
    while True:
        text = input("  IP: ").strip()
        if text.startswith("ftp://"):
            text = text[6:]
        port = None
        if ":" in text:
            text, p = text.split(":", 1)
            port = int(p) if p.isdigit() else None
        if valid_ip(text):
            return text, port or DEFAULT_PORT
        say("  That doesn't look like an IP address. Try again.")


# ---------------------------------------------------------------- github

def http_get(url, accept="application/vnd.github+json", timeout=30):
    req = urllib.request.Request(url, headers={"User-Agent": "poly-police-installer", "Accept": accept})
    return urllib.request.urlopen(req, timeout=timeout)


def latest_asset():
    try:
        with http_get(RELEASE_API) as r:
            rel = json.load(r)
    except Exception as e:
        fail("Couldn't reach GitHub (%s)." % e, ["Check your internet connection and try again."])
    for a in rel.get("assets", []):
        if a.get("name") == ASSET:
            return a
    fail("The latest release has no %s yet." % ASSET,
         ["The build may still be running on GitHub Actions. Try again in a few minutes."])


def download(asset, dest):
    stamp = "%s|%s" % (asset.get("updated_at"), asset.get("size"))
    stamp_file = dest.with_name(dest.name + ".stamp")
    if dest.exists() and stamp_file.exists() and stamp_file.read_text() == stamp \
            and dest.stat().st_size == asset.get("size"):
        say("  already have this build (%s)" % asset.get("updated_at"))
        return
    dest.parent.mkdir(parents=True, exist_ok=True)
    if dest.exists():   # keep the build you had: a crash dump from it needs that exact build to read
        try:
            dest.replace(dest.with_name("previous" + dest.suffix))
        except OSError:
            pass
    tmp = dest.with_suffix(".part")
    total = asset.get("size") or 0
    try:
        with http_get(asset["browser_download_url"], accept="application/octet-stream") as r, open(tmp, "wb") as f:
            got = 0
            while True:
                chunk = r.read(1 << 16)
                if not chunk:
                    break
                f.write(chunk)
                got += len(chunk)
                bar(got, total)
        say("")
    except Exception as e:
        fail("Download failed (%s)." % e, ["Try again. Your old download (if any) was kept."])
    if total and tmp.stat().st_size != total:
        fail("The download was cut short.", ["Try again."])
    tmp.replace(dest)
    stamp_file.write_text(stamp)


_last_bar = [None]


def bar(done, total, label=""):
    if total <= 0:
        return
    key = (label, 100 * done // total)
    if key == _last_bar[0]:
        return               # only redraw when the percent changes
    _last_bar[0] = key
    n = int(30 * done / total)
    sys.stdout.write("\r  [%s%s] %3d%%  %s" % ("#" * n, "." * (30 - n), 100 * done // total, label))
    sys.stdout.flush()


# ---------------------------------------------------------------- vpk

def vpk_files(vpk):
    """The VPK is a zip: returns {path: (crc, size)} for every file in it."""
    try:
        z = zipfile.ZipFile(vpk)
    except zipfile.BadZipFile:
        fail("%s is damaged." % vpk.name, ["Delete the downloads folder and run the installer again."])
    files = {i.filename: (i.CRC, i.file_size) for i in z.infolist() if not i.is_dir()}
    for need in ("eboot.bin", "sce_sys/param.sfo"):
        if need not in files:
            fail("%s is missing %s -- it isn't a Vita app." % (vpk.name, need))
    return z, files


# ---------------------------------------------------------------- ftp

def connect(ip, port):
    ftp = ftplib.FTP()
    try:
        ftp.connect(ip, port, timeout=10)
        ftp.login()            # VitaShell takes any login
    except (OSError, socket.timeout, ftplib.Error) as e:
        fail("Couldn't connect to your Vita at %s:%d (%s)." % (ip, port, e), [
            "- Is the Vita on the same Wi-Fi as this PC?",
            "- Is VitaShell open with the FTP screen showing (press SELECT)?",
            "- Did the IP change? Delete install_vita_config.txt to type it again.",
            "- Keep the Vita awake while it copies (Settings > Power Save Settings).",
        ])
    ftp.set_pasv(True)
    return ftp


def exists_dir(ftp, path):
    here = ftp.pwd()
    try:
        ftp.cwd(path)
        return True
    except ftplib.error_perm:
        return False
    finally:
        try:
            ftp.cwd(here)
        except ftplib.Error:
            ftp.cwd("/")


def remote_size(ftp, path):
    try:
        ftp.voidcmd("TYPE I")
        return ftp.size(path)
    except (ftplib.Error, ValueError):
        return None


def free_space(ftp, path):
    """Free bytes on the Vita's memory card, or None if this FTP server can't say.
    Asks with AVBL (an FTP extension for free space); servers without it just refuse."""
    try:
        reply = ftp.sendcmd("AVBL " + path)
    except (ftplib.Error, OSError, EOFError):
        return None
    parts = reply.split()
    if len(parts) >= 2 and parts[0] == "213" and parts[-1].isdigit():
        return int(parts[-1])
    return None


def mb(n):
    return "%.0f MB" % (n / 1048576.0) if n >= 1048576 else "%.1f MB" % (n / 1048576.0)


def check_space(ftp, path, need):
    """Stops before copying anything if the memory card is too full."""
    need += 16 * 1048576   # leave some room for saves and VitaShell
    free = free_space(ftp, path)
    if free is None:
        say("  (VitaShell didn't say how much space is free -- copying anyway)")
        return
    say("  free on ux0: %s, this needs about %s" % (mb(free), mb(need)))
    if free < need:
        fail("Your Vita's memory card is too full: %s free, about %s needed." % (mb(free), mb(need)), [
            "Delete something you don't need (old .vpk files in ux0:data are a good start),",
            "then run the installer again. Nothing was copied.",
        ])


def has_shader_compiler(ftp):
    """True/False if libshacccg.suprx is (not) on the Vita, None if we can't tell.
    The game compiles its shaders with it; without it, it can't start."""
    found = None
    for folder in ("/ur0:/data", "/ur0:/data/external"):
        lines = []
        try:
            ftp.retrlines("LIST " + folder, lines.append)
        except (ftplib.Error, OSError, EOFError):
            continue
        found = found or False
        if any(l.split()[-1].lower() == "libshacccg.suprx" for l in lines if l.split()):
            return True
    return found


def list_names(ftp, folder):
    """File names in a folder on the Vita (empty if it can't be listed)."""
    lines = []
    try:
        ftp.retrlines("LIST " + folder, lines.append)
    except (ftplib.Error, OSError, EOFError):
        return []
    return [l.split()[-1] for l in lines if l.split() and not l.startswith("d")]


def fetch(ftp, remote, local):
    try:
        with open(local, "wb") as f:
            ftp.retrbinary("RETR " + remote, f.write)
        return True
    except (ftplib.Error, OSError, EOFError):
        try:
            local.unlink()
        except OSError:
            pass
        return False


def summarize_boot_log(boot, folder):
    """Says how the game's last start went, from its boot log."""
    if not boot.exists():
        return
    lines = [l.rstrip() for l in boot.read_text(encoding="utf-8", errors="replace").splitlines() if l.strip()]
    if not lines:
        return
    last = lines[-1]
    step = last.split("s  ", 1)[-1].split("free:")[0].strip() if "s  " in last else last
    if "frame" in last and "shown" in last:
        say("  last start: the game got running (\"%s\")" % step)
    else:
        say("  last start STOPPED at: \"%s\"" % step)
        say("  -> please send %s/%s to the developer" % (folder, boot.name))


def fetch_logs(ftp, vpk=None):
    """Copies the game's logs and the newest crash dump from the Vita into vita_logs/
    and says how the last start went."""
    LOGS.mkdir(exist_ok=True)
    got = []
    names = list_names(ftp, "/ux0:/data/PolyPolice")
    for name in ("boot_log.txt", "shader_log.txt", "error.txt"):
        if name in names and fetch(ftp, "/ux0:/data/PolyPolice/" + name, LOGS / name):
            got.append(name)
    dumps = sorted(n for n in list_names(ftp, "/ux0:/data") if n.startswith("psp2core-") and "eboot" in n)
    new_dump = None
    if dumps:
        newest = dumps[-1]
        if not (LOGS / newest).exists() and fetch(ftp, "/ux0:/data/" + newest, LOGS / newest):
            new_dump = LOGS / newest
            got.append(newest)
    if not got:
        say("  no logs from the game on the Vita yet")
        return
    say("  copied to vita_logs: %s" % ", ".join(got))
    summarize_boot_log(LOGS / "boot_log.txt", "vita_logs")
    if (LOGS / "error.txt").exists():
        say("  the game left an error note: " + (LOGS / "error.txt").read_text(errors="replace").strip().splitlines()[0])
    if new_dump:
        say("  a new crash dump: vita_logs/%s" % new_dump.name)
        reader = next((p for p in (HERE / "tools" / "read_vita_crash.py", HERE / "read_vita_crash.py") if p.exists()), None)
        builds = [b for b in (vpk, DOWNLOADS / ("previous" + Path(ASSET).suffix)) if b and b.exists()]
        if reader and builds:
            import subprocess
            report = ""
            for b in builds:   # the crash dump only reads right with the build that crashed
                r = subprocess.run([sys.executable, "-I", str(reader), str(new_dump), str(b)], capture_output=True, text=True)
                report = r.stdout + r.stderr
                if "different builds" not in report:
                    break
            (LOGS / (new_dump.stem + "_report.txt")).write_text(report, encoding="utf-8")
            say("  crash report: vita_logs/%s_report.txt" % new_dump.stem)
        say("  -> please send that file to the developer")


def read_remote_text(ftp, path):
    buf = io.BytesIO()
    try:
        ftp.retrbinary("RETR " + path, buf.write)
    except (ftplib.Error, OSError, EOFError):
        return None
    return buf.getvalue().decode("utf-8", errors="replace")


def write_remote_text(ftp, path, text):
    try:
        ftp.storbinary("STOR " + path, io.BytesIO(text.encode("utf-8")))
        return True
    except (ftplib.Error, OSError, EOFError):
        return False


def nice_date(iso):
    """2026-12-08T15:20:11Z -> 'Tue Dec 8, 10:20' in this PC's time zone."""
    try:
        import datetime
        t = datetime.datetime.strptime(iso, "%Y-%m-%dT%H:%M:%SZ").replace(tzinfo=datetime.timezone.utc).astimezone()
        return t.strftime("%a %b %d, %H:%M").replace(" 0", " ")
    except (ValueError, TypeError):
        return iso or "?"


def github_json(path):
    """A GitHub API answer, or None -- offline, rate-limited, whatever: the changelog is a
    nice-to-have, so it's skipped quietly and quickly."""
    try:
        with http_get("https://api.github.com/repos/%s/%s" % (REPO, path), timeout=8) as r:
            return json.load(r)
    except Exception:
        return None


def commit_at(iso):
    """The commit the release build was made from: the newest one on main at that time."""
    if not iso:
        return ""
    data = github_json("commits?sha=main&per_page=1&until=" + iso)
    try:
        return data[0]["sha"]
    except (TypeError, KeyError, IndexError):
        return ""


def changelog(old_sha, new_sha, limit=10):
    """First lines of the commit messages between two builds (newest first)."""
    if not new_sha or not old_sha or new_sha.startswith(old_sha) or old_sha.startswith(new_sha):
        return []
    data = github_json("compare/%s...%s" % (old_sha, new_sha))
    try:
        commits = data["commits"]
    except (TypeError, KeyError):
        return []
    lines = [c["commit"]["message"].splitlines()[0] for c in commits]
    return list(reversed(lines))[:limit]


def build_line(ftp, remote_file, newest, what, console_sha=""):
    """Says which build is on the console and which is newest, and what changed in between.
    Returns (the console's build date, the newest build's commit)."""
    text = read_remote_text(ftp, remote_file) or ""
    have = ""
    for line in text.splitlines():
        if line.startswith("build="):
            have = line[6:].strip()
        if line.startswith("sha=") and not console_sha:
            console_sha = line[4:].strip()
    say("  on your %s: %s" % (what, "build of " + nice_date(have) if have else
                                ("build " + console_sha[:7] if console_sha else "unknown (installed before this check)")))
    new_sha = ""
    if newest:
        new_sha = commit_at(newest)
        up_to_date = have == newest or (console_sha and new_sha and new_sha.startswith(console_sha))
        say("  newest on GitHub: build of %s%s" % (nice_date(newest), "  -- you're up to date" if up_to_date else ""))
        if not up_to_date:
            changes = changelog(console_sha, new_sha)
            if changes:
                say("  what's new since your build:")
                for c in changes:
                    say("    - " + c)
    return have, new_sha


def console_build_from_log():
    """The build the Vita last started (the game writes it on the first line of its boot log)."""
    boot = LOGS / "boot_log.txt"
    if boot.exists():
        first = boot.read_text(encoding="utf-8", errors="replace").splitlines()[:1]
        if first and "(build " in first[0]:
            tag = first[0].split("(build ", 1)[1].split()[0].strip(")")
            if tag and tag != "dev":
                return tag
    return ""


def make_dirs(ftp, path, made):
    parts = path.strip("/").split("/")
    cur = ""
    for p in parts:
        cur += "/" + p
        if cur in made:
            continue
        if not exists_dir(ftp, cur):
            try:
                ftp.mkd(cur)
            except ftplib.error_perm as e:
                fail("Couldn't make the folder %s on the Vita (%s)." % (cur, e))
        made.add(cur)


def upload(ftp, src_file, size, remote, label):
    sent = [0]

    def tick(block):
        sent[0] += len(block)
        bar(sent[0], size, label)
    for attempt in range(3):
        try:
            src_file.seek(0)
            sent[0] = 0
            ftp.storbinary("STOR " + remote, src_file, blocksize=1 << 16, callback=tick)
            say("")
            # Check it arrived whole: a cut-off eboot.bin makes the game crash on startup
            got = remote_size(ftp, remote)
            if got is not None and got != size:
                raise OSError("only %d of %d bytes arrived" % (got, size))
            return
        except (OSError, ftplib.Error) as e:
            say("")
            code = str(e)[:3]
            if code in ("452", "552"):   # the server's "no space left" replies
                fail("The console ran out of space while copying %s." % label,
                     ["Free some space, then run the installer again."])
            if attempt == 2:
                fail("Sending %s to the Vita failed (%s)." % (label, e),
                     ["Keep the console close to the router and awake, then run the installer again."])
            say("  connection hiccup, trying again...")
            time.sleep(2)


# ---------------------------------------------------------------- steps

def update_in_place(ftp, z, files, full=False):
    """Poly Police is installed: copy only what changed into ux0:app/PPOL00027."""
    try:
        old = json.loads(MANIFEST.read_text()) if MANIFEST.exists() and not full else {}
    except ValueError:
        old = {}
    todo = []
    for name, (crc, size) in sorted(files.items()):
        remote = APP_DIR + "/" + name
        if old.get(name) == crc and remote_size(ftp, remote) == size:
            continue
        todo.append(name)
    if not todo:
        say("  your Vita already has this build -- nothing to copy")
        return 0
    say("  %d of %d files changed" % (len(todo), len(files)))
    check_space(ftp, APP_DIR, sum(files[n][1] for n in todo))
    made = set()
    done = dict(old)
    # eboot.bin goes last: if anything fails part way, the old game still starts
    todo.sort(key=lambda n: n == "eboot.bin")
    for name in todo:
        remote = APP_DIR + "/" + name
        make_dirs(ftp, remote.rsplit("/", 1)[0], made)
        with z.open(name) as f:
            data = f.read()
        upload(ftp, io.BytesIO(data), len(data), remote, name)
        done[name] = files[name][0]
        MANIFEST.write_text(json.dumps(done, indent=1, sort_keys=True))
    return len(todo)


def first_install(ftp, vpk):
    """Not installed yet: drop the VPK in ux0:data for a one-time VitaShell install."""
    remote = DATA_DIR + "/" + ASSET
    # The .vpk itself, plus room for VitaShell to unpack it when you install
    unpacked = sum(size for crc, size in vpk_files(vpk)[1].values())
    check_space(ftp, "/ux0:", vpk.stat().st_size + unpacked)
    make_dirs(ftp, DATA_DIR, set())
    with open(vpk, "rb") as f:
        upload(ftp, f, vpk.stat().st_size, remote, ASSET)
    if MANIFEST.exists():
        MANIFEST.unlink()
    say("")
    say("  One-time step on the Vita (only this first time):")
    say("    1. In VitaShell press CIRCLE to close the FTP screen")
    say("    2. Go to ux0: > data and press CROSS on polypolice.vpk")
    say("    3. Choose Yes to install, then you can delete the .vpk")
    say("  From now on, this installer updates the game by itself.")


def main(argv):
    full = "--full" in argv          # re-send every file
    logs_only = "--logs" in argv     # just copy the game's logs off the Vita
    local = None
    ip_arg = port_arg = None
    for i, a in enumerate(argv):
        if a == "--vpk" and i + 1 < len(argv):
            local = Path(argv[i + 1])          # use a VPK you already have
        if a == "--ip" and i + 1 < len(argv):
            ip_arg = argv[i + 1]
        if a == "--port" and i + 1 < len(argv):
            port_arg = int(argv[i + 1])

    say("=" * 56)
    say("  Poly Police -- one-click Vita install")
    say("=" * 56)
    cfg = load_config()
    if ip_arg:
        cfg["vita_ip"], cfg["vita_port"] = ip_arg, str(port_arg or DEFAULT_PORT)
    if not cfg.get("vita_ip"):
        ip, port = ask_ip()
        cfg["vita_ip"], cfg["vita_port"] = ip, str(port)
        save_config(cfg)
    ip, port = cfg["vita_ip"], int(cfg.get("vita_port") or DEFAULT_PORT)

    if logs_only:
        say("")
        say("Copying the game's logs from your Vita at %s:%d" % (ip, port))
        ftp = connect(ip, port)
        fetch_logs(ftp, DOWNLOADS / ASSET)
        ftp.quit()
        return
    say("")
    newest = ""
    if local:
        say("[1/3] Using %s" % local)
        if not local.exists():
            fail("%s doesn't exist." % local)
        vpk = local
    else:
        say("[1/3] Getting the newest build from GitHub")
        asset = latest_asset()
        newest = asset.get("updated_at", "")
        vpk = DOWNLOADS / ASSET
        download(asset, vpk)
    z, files = vpk_files(vpk)

    say("")
    say("[2/3] Connecting to your Vita at %s:%d" % (ip, port))
    ftp = connect(ip, port)
    say("  connected")
    shaders = has_shader_compiler(ftp)
    if shaders is False:
        say("")
        say("  [WARNING] ur0:data/libshacccg.suprx is missing on your Vita.")
        say("            Poly Police compiles its shaders with it and can't start without it")
        say("            (this is what an error code on startup usually means).")
        say("            Get it once with the ShaRKF00D app, then start the game.")
    elif shaders:
        say("  shader compiler (libshacccg.suprx) found")
    # How did the game do last time? (before this update replaces anything)
    fetch_logs(ftp, vpk)
    _, new_sha = build_line(ftp, BUILD_FILE, newest, "Vita", console_build_from_log())

    say("")
    if exists_dir(ftp, APP_DIR):
        say("[3/3] Poly Police is installed -- updating it")
        say("  (close the game on the Vita first if it's running)")
        n = update_in_place(ftp, z, files, full)
        if newest:
            make_dirs(ftp, "/ux0:/data/PolyPolice", set())
            write_remote_text(ftp, BUILD_FILE, "build=%s\nsha=%s\n" % (newest, new_sha))
        say("")
        say("  Done! %s" % ("Start Poly Police from the LiveArea." if n else "You're up to date."))
    else:
        say("[3/3] First install -- sending %s to ux0:data" % ASSET)
        first_install(ftp, vpk)
        if newest:
            make_dirs(ftp, "/ux0:/data/PolyPolice", set())
            write_remote_text(ftp, BUILD_FILE, "build=%s\nsha=%s\n" % (newest, new_sha))
    try:
        ftp.quit()
    except Exception:
        pass
    say("")


class _Tee(object):
    """Writes to the screen and to install_vita_log.txt (without the progress bar redraws)."""
    def __init__(self, screen, log):
        self.screen, self.log = screen, log

    def write(self, text):
        self.screen.write(text)
        if "\r" not in text:
            self.log.write(text)

    def flush(self):
        self.screen.flush()
        self.log.flush()


def _open_log():
    try:
        if LOG.exists() and LOG.stat().st_size > 200000:   # keep the file small: drop old runs
            LOG.write_text(LOG.read_text(encoding="utf-8", errors="replace")[-100000:], encoding="utf-8")
        f = open(LOG, "a", encoding="utf-8")
        f.write("\n\n----- %s  (Python %s, %s) -----\n" % (time.strftime("%Y-%m-%d %H:%M:%S"),
                                                     sys.version.split()[0], sys.platform))
        sys.stdout = _Tee(sys.stdout, f)
        sys.stderr = _Tee(sys.stderr, f)
    except OSError:
        pass   # no log is fine


if __name__ == "__main__":
    _open_log()
    code = 0
    try:
        main([a for a in sys.argv[1:] if a != "--no-pause"])
    except KeyboardInterrupt:
        say("\n  Stopped.")
        code = 1
    except SystemExit as e:
        code = e.code if isinstance(e.code, int) else 1
    except Exception:
        # Anything unexpected: show it instead of closing the window
        import traceback
        say("")
        say("  [FAIL] Something went wrong. Please send this to the developer:")
        say("")
        traceback.print_exc()
        say("")
        say("  This is also saved in install_vita_log.txt next to the installer.")
        code = 1
    finally:
        if os.name == "nt" and "--no-pause" not in sys.argv:
            try:
                input("Press Enter to close...")
            except EOFError:
                pass
    sys.exit(code)
