#!/usr/bin/env python3
#
# webui_dev_server.py
#
# BMC64 - A bare metal Commodore emulator for Raspberry Pi
# Copyright (C) 2026 aminch <https://github.com/aminch>
#
# This program is free software: you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation, either version 3 of the License, or
# (at your option) any later version.
#
# This program is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
# GNU General Public License for more details.
#
# You should have received a copy of the GNU General Public License
# along with this program.  If not, see <https://www.gnu.org/licenses/>.
#
# Modified for BMA800XL from BMC64's tools/webui_dev_server.py: mocks
# BMA800XL's /api/* (its machine, header, protected and editable files and
# run types), BMA800XL's profiles from --root's /profiles folder, without
# BMC64's tools/webui_test/ run; USB sticks (--usb); the Atari's drives,
# cartridge and tape.
#

"""Local preview server for the BMA800XL web UI.

Serves src/webui/assets/ exactly as the on-device server would (root
paths like /style.css and /js/app.js resolve), plus mock implementations of
the /api/* endpoints so the dashboard and file browser actually work
without a Raspberry Pi.

    python3 tools/webui_dev_server.py            # http://localhost:8000
    python3 tools/webui_dev_server.py --root ~/  # browse a real folder
    python3 tools/webui_dev_server.py --usb /tmp/stick  # this folder as the USB stick
    python3 tools/webui_dev_server.py --no-usb   # no USB stick (default: build/webui_dev_usb)
    python3 tools/webui_dev_server.py --no-watch # disable live reload

With live reload on (default) the browser refreshes whenever a file in
src/webui/assets/ changes, so you can edit and watch side by side.

The Update page's generated files (settings.js from updater.cfg,
official_releases.js from release/release_digests.txt) are refreshed first,
as in a build.
"""

import argparse
import base64
import datetime as _dt
import json
import os
import posixpath
import re
import shutil
import subprocess
import sys
import time
import urllib.parse
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

REPO_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ASSET_DIR = os.path.join(REPO_ROOT, "src", "webui", "assets")


CONTENT_TYPES = {
    ".html": "text/html; charset=utf-8",
    ".js": "application/javascript; charset=utf-8",
    ".css": "text/css; charset=utf-8",
    ".json": "application/json",
    ".png": "image/png",
    ".svg": "image/svg+xml",
    ".ico": "image/x-icon",
}

RELOAD_SNIPPET = """
<script>
(function () {
  var last = null;
  setInterval(function () {
    fetch("/__version", { cache: "no-store" })
      .then(function (r) { return r.text(); })
      .then(function (v) {
        if (last === null) { last = v; }
        else if (v !== last) { location.reload(); }
      })
      .catch(function () {});
  }, 700);
})();
</script>
"""

# The USB sticks' volumes (webui_fs.cpp), and the folder that is the stick
# unless --usb or --no-usb says otherwise.
USB_VOLUMES = ["USB", "USB2", "USB3"]
DEFAULT_USB = os.path.join(REPO_ROOT, "build", "webui_dev_usb")

# Largest file the editor will open or save (matches webui_fs.cpp).
EDIT_MAX = 256 * 1024

ARGS = None

# What the mock Atari has in its drives, cartridge slot, cassette recorder
# and hard disk; it starts with D1: and D2: on and empty, the rest off,
# and no hard disk.
MEDIA = {
    "drives": [{"unit": u, "state": "empty" if u <= 2 else "off", "vol": "", "path": ""}
               for u in range(1, 9)],
    "cart": {"type": 0, "name": "", "vol": "", "path": ""},
    "cassette": {"vol": "", "path": ""},
    "hard_disk": {"interface": "off", "running": "off", "vol": "", "path": "",
                  "rom": {"vol": "", "path": ""}, "reboot_needed": False},
}
# Each hard disk interface's own disk image and ROM, as atari800.cfg keeps them.
HARD_DISKS = {
    "mio": {"vol": "", "path": "", "rom": {"vol": "SD", "path": "/roms/mio.rom"}},
    "bb": {"vol": "", "path": "", "rom": {"vol": "SD", "path": "/roms/blackbox.rom"}},
}


def assets_version():
    newest = 0.0
    for folder, _dirs, names in os.walk(ASSET_DIR):
        for name in names:
            newest = max(newest, os.path.getmtime(os.path.join(folder, name)))
    return "%.3f" % newest


def safe_join(root, rel):
    rel = urllib.parse.unquote(rel or "/")
    parts = [p for p in rel.split("/") if p not in ("", ".")]
    if any(p == ".." for p in parts):
        return None
    return os.path.join(root, *parts)


BAD_NAME_TEXT = ("invalid name: use plain ASCII without / \\ : * ? \" < > |, and no "
                 "leading space or trailing space or dot\n")


def valid_entry_name(name):
    """Same rule as IsValidEntryName in webui_fs.cpp."""
    if not name or len(name) > 200:
        return False
    if name[0] == " " or name[-1] in " .":
        return False
    return all(0x20 <= ord(c) < 0x7F and c not in '/\\:*?"<>|' for c in name)


def iso(ts):
    return _dt.datetime.fromtimestamp(ts).strftime("%Y-%m-%dT%H:%M:%S")


class Handler(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def log_message(self, fmt, *a):
        sys.stderr.write("  %s\n" % (fmt % a))

    # -- helpers ----------------------------------------------------------

    def _send(self, code, body, ctype="text/plain; charset=utf-8", extra=None):
        if isinstance(body, str):
            body = body.encode("utf-8")
        self.send_response(code)
        self.send_header("Content-Type", ctype)
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Cache-Control", "no-store")
        for k, v in (extra or {}).items():
            self.send_header(k, v)
        self.end_headers()
        if self.command != "HEAD":
            self.wfile.write(body)

    def _json(self, code, obj):
        self._send(code, json.dumps(obj), "application/json")

    # -- auth ---------------------------------------------------------

    def _check_auth(self):
        if not ARGS.pin:
            return True
        hdr = self.headers.get("Authorization", "")
        if hdr.startswith("Basic "):
            try:
                decoded = base64.b64decode(hdr[6:]).decode("utf-8", "replace")
                if decoded.split(":", 1)[-1] == ARGS.pin:
                    return True
            except Exception:
                pass
        try:
            self._drain_body()
        except Exception:
            pass
        self.send_response(401)
        self.send_header(
            "WWW-Authenticate",
            'Basic realm="BMA800XL Web UI - any username, PIN as password"')
        self.send_header("Content-Type", "text/plain; charset=utf-8")
        self.send_header("Content-Length", "0")
        self.end_headers()
        return False

    # -- routing --------------------------------------------------------

    def do_GET(self):
        if self._check_auth():
            self.route()

    def do_HEAD(self):
        if self._check_auth():
            self.route()

    def do_POST(self):
        if not self._check_auth():
            return
        parsed = urllib.parse.urlparse(self.path)
        path = parsed.path
        if path in ("/api/reboot", "/api/shutdown"):
            self._drain_body()
            # Same cross-site protection as the device.
            if not self.headers.get("X-BMA800XL-Web"):
                return self._send(403, "missing X-BMA800XL-Web header\n")
            sys.stderr.write("  [mock] %s (no-op)\n" % path)
            # After a reboot the hard disk set is the one running.
            hdd = MEDIA["hard_disk"]
            hdd.update(running=hdd["interface"], reboot_needed=False)
            return self._json(202, {"ok": True})
        if path == "/api/reset":
            self._drain_body()
            sys.stderr.write("  [mock] /api/reset (no-op)\n")
            return self._json(202, {"ok": True})
        if path == "/api/webui/disable":
            self._drain_body()
            sys.stderr.write("  [mock] /api/webui/disable - stopping server\n")
            self._json(200, {"ok": True})
            import threading
            threading.Thread(target=self.server.shutdown, daemon=True).start()
            return
        if path in ("/api/profiles/switch", "/api/profiles/rename",
                    "/api/profiles/delete"):
            return self.api_profile_change(path, parsed.query)
        if path == "/api/fs/upload":
            return self.api_fs_upload(parsed.query)
        if path == "/api/fs/save":
            return self.api_fs_save(parsed.query)
        if path == "/api/fs/delete":
            return self.api_fs_delete(parsed.query)
        if path == "/api/fs/mkdir":
            return self.api_fs_mkdir(parsed.query)
        if path == "/api/fs/rename":
            return self.api_fs_rename(parsed.query)
        if path == "/api/fs/autostart":
            return self.api_fs_autostart(parsed.query)
        if path in ("/api/drive/attach", "/api/drive/detach", "/api/drive/off",
                    "/api/cart/detach",
                    "/api/tape/attach", "/api/tape/detach",
                    "/api/hard-disk/set"):
            return self.api_media(path, parsed.query)
        return self._send(404, "not found\n")

    def _drain_body(self):
        length = int(self.headers.get("Content-Length") or 0)
        while length > 0:
            chunk = self.rfile.read(min(length, 65536))
            if not chunk:
                break
            length -= len(chunk)

    def route(self):
        parsed = urllib.parse.urlparse(self.path)
        path = parsed.path
        query = parsed.query

        if path == "/__version":
            return self._send(200, assets_version())
        if path == "/api/status":
            return self.api_status()
        if path == "/api/volumes":
            return self.api_volumes()
        if path == "/api/profiles":
            return self.api_profiles()
        if path == "/api/fs/list":
            return self.api_fs_list(query)
        if path == "/api/fs/download":
            return self.api_fs_download(query)
        if path.startswith("/api/"):
            return self._send(404, "unknown mock endpoint\n")
        return self.static(path)

    # -- static assets -------------------------------------------------

    def static(self, path):
        if path in ("/", "/index.html"):
            with open(os.path.join(ASSET_DIR, "index.html"), "rb") as fh:
                html = fh.read().decode("utf-8")
            if ARGS.watch:
                html = html.replace("</body>", RELOAD_SNIPPET + "</body>", 1)
            return self._send(200, html, CONTENT_TYPES[".html"])

        name = posixpath.normpath(path).lstrip("/")
        full = os.path.join(ASSET_DIR, name)
        if not full.startswith(ASSET_DIR) or not os.path.isfile(full):
            return self._send(404, "not found\n")
        ext = os.path.splitext(full)[1].lower()
        with open(full, "rb") as fh:
            self._send(200, fh.read(),
                       CONTENT_TYPES.get(ext, "application/octet-stream"))

    # -- mock API -----------------------------------------------------

    # The uptime counts from BOOT_TIME.
    BOOT_TIME = time.time() - 8123

    # What the device's webui_machine.cpp reports: the machine, its
    # settings file and the file types a click starts.
    RUN_TYPES = ["atr", "atx", "xfd", "dcm", "pro", "xex", "com", "exe", "obx",
                 "bas", "lst", "car", "rom", "bin", "a52", "cas"]

    def api_status(self):
        try:
            with open(os.path.join(REPO_ROOT, "VERSION")) as fh:
                version = fh.read().strip()
        except OSError:
            version = "dev"
        self._json(200, {
            "api_version": 1,
            "hostname": "bma800xl-dev",
            "version": version,
            "git": "dev",
            "machine": "Atari 800XL",
            "model": "Raspberry Pi 3 Model B (dev mock)",
            "ip": "127.0.0.1",
            "net_status": 13,
            "net_text": "connected (Wi-Fi)",
            "uptime_secs": int(time.time() - type(self).BOOT_TIME),
            "soc_temp_c": 48.6,
            "throttled": int(ARGS.throttled, 0),
            "caps": {"settings": self.profile_file(self.running_profile(), "atari800.cfg"),
                     "run": self.RUN_TYPES, "basic": ""},
            "profile": {"id": self.running_profile(),
                        "name": self.profile_name(self.running_profile())},
            "drives": [dict(d) for d in MEDIA["drives"]],
            "cart": dict(MEDIA["cart"]),
            "cassette": dict(MEDIA["cassette"]),
            "hard_disk": json.loads(json.dumps(MEDIA["hard_disk"])),
        })

    # -- profiles: --root's /profiles folder, as on the card --------------

    @staticmethod
    def read_keys(path):
        """A key=value file as a dict; empty if it can't be read."""
        keys = {}
        try:
            with open(path, encoding="latin-1") as fh:
                for line in fh:
                    if "=" in line and not line.lstrip().startswith(("#", ";")):
                        k, v = line.split("=", 1)
                        keys[k.strip()] = v.strip()
        except OSError:
            pass
        return keys

    def profile_ids(self):
        """Main, then the folders with a profile.txt, by name."""
        base = os.path.join(ARGS.root, "profiles")
        ids = []
        try:
            for name in os.listdir(base):
                if (re.fullmatch(r"[a-z0-9_-]{1,32}", name) and name != "main"
                        and os.path.isfile(os.path.join(base, name, "profile.txt"))):
                    ids.append(name)
        except OSError:
            pass
        return ["main"] + sorted(ids, key=lambda i: self.profile_name(i).lower())

    def profile_file(self, pid, name):
        return "/" + name if pid == "main" else "/profiles/%s/%s" % (pid, name)

    def profile_name(self, pid):
        if pid == "main":
            return "Main"
        path = os.path.join(ARGS.root, "profiles", pid, "profile.txt")
        return self.read_keys(path).get("name") or pid

    def running_profile(self):
        pid = self.read_keys(os.path.join(ARGS.root, "profiles", "active.txt")).get("profile")
        return pid if pid in self.profile_ids() else "main"

    def profile_summary(self, pid):
        """A rough summary from the profile's files (the device reads many more)."""
        cfg = self.read_keys(ARGS.root + self.profile_file(pid, "atari800.cfg"))
        bma = self.read_keys(ARGS.root + self.profile_file(pid, "bma800xl.cfg"))
        ram = cfg.get("RAM_SIZE", "")
        ram_kb = int(ram) if ram.isdigit() else 64
        machine = {"Atari 400/800": "400/800", "Atari 5200": "5200"}.get(
            cfg.get("MACHINE_TYPE"), {64: "800XL", 128: "130XE"}.get(ram_kb, "XL/XE"))
        return {
            "ram_kb": ram_kb,
            "machine": machine,
            "tv": "NTSC" if cfg.get("DEFAULT_TV_MODE") == "NTSC" else "PAL",
            "resolution": bma.get("resolution", ""),
            "os": "Automatic", "basic": "On" if cfg.get("DISABLE_BASIC") == "0" else "Off",
            "cartridge": "" if cfg.get("CARTRIDGE_TYPE") == "0"
                         else os.path.basename(cfg.get("CARTRIDGE_FILENAME", "")),
            "hard_disk": "", "hard_disk_image": "",
            "disk_set": os.path.basename(bma.get("disk_set", "")),
            "disks": self.disk_set_disks(bma.get("disk_set", "")),
            "autostart": os.path.basename(bma.get("autostart", "")),
            "ports": "", "keyboard": "UK" if bma.get("keyboard") == "uk" else "US",
            "picture": "CRT" if bma.get("crt_shader") in ("1", "on") else "Sharp",
        }

    @staticmethod
    def disk_set_disks(path):
        """The disk set's images for D1: to D8: ("" for none), read from
        --root as the device reads it from the card."""
        disks = [""] * 8
        if not path:
            return disks
        try:
            with open(os.path.join(ARGS.root, path.split(":", 1)[-1].lstrip("/")),
                      encoding="latin-1") as fh:
                for i, line in zip(range(8), fh):
                    line = line.strip()
                    if line not in ("", "Empty", "Off"):
                        disks[i] = line.rsplit("/", 1)[-1]
        except OSError:
            pass
        return disks

    def api_profiles(self):
        running = self.running_profile()
        profiles = []
        for pid in self.profile_ids():
            files = {"settings": self.profile_file(pid, "bma800xl.cfg"),
                     "atari800": self.profile_file(pid, "atari800.cfg")}
            if pid != "main":
                files = dict(profile=self.profile_file(pid, "profile.txt"), **files)
            profiles.append({"id": pid, "name": self.profile_name(pid),
                             "files": files, "summary": self.profile_summary(pid)})
        self._json(200, {"running": running, "message": "", "profiles": profiles})

    def api_profile_change(self, path, query):
        self._drain_body()
        if not self.headers.get("X-BMA800XL-Web"):
            return self._send(403, "missing X-BMA800XL-Web header\n")
        q = urllib.parse.parse_qs(query)
        pid = (q.get("id") or [""])[0]
        if not pid:
            return self._send(400, "missing id\n")
        if pid not in self.profile_ids():
            return self._send(404, "no such profile\n")
        running = self.running_profile()
        folder = os.path.join(ARGS.root, "profiles", pid)
        if path.endswith("/switch"):
            if pid == running:
                return self._send(409, "already running\n")
            os.makedirs(os.path.join(ARGS.root, "profiles"), exist_ok=True)
            with open(os.path.join(ARGS.root, "profiles", "active.txt"), "w") as fh:
                fh.write("config_version=1\nprofile=%s\n" % pid)
            # As a reboot: the uptime starts again.
            type(self).BOOT_TIME = time.time()
            sys.stderr.write("  [mock] switched to profile %s (reboot)\n" % pid)
            return self._json(202, {"ok": True})
        if pid == "main":
            return self._send(403, "Main can't be %s\n" %
                              ("renamed" if path.endswith("/rename") else "deleted"))
        if path.endswith("/rename"):
            name = (q.get("name") or [""])[0]
            if not name or len(name) > 32:
                return self._send(400, "missing or too long name\n")
            if any(ord(c) < 0x20 or ord(c) >= 0x7F for c in name):
                return self._send(400, "name must be plain ASCII\n")
            with open(os.path.join(folder, "profile.txt"), "w") as fh:
                fh.write("config_version=1\nname=%s\n" % name)
            sys.stderr.write("  [mock] renamed profile %s to %s\n" % (pid, name))
            return self._json(200, {"ok": True})
        if pid == running:
            return self._send(409, "the running profile can't be deleted\n")
        shutil.rmtree(folder, ignore_errors=True)
        sys.stderr.write("  [mock] deleted profile %s\n" % pid)
        return self._json(200, {"ok": True})

    def api_volumes(self):
        volumes = []
        for i, root in enumerate([ARGS.root] + ARGS.usb):
            usage = os.statvfs(root)
            volumes.append({
                "id": "SD" if i == 0 else USB_VOLUMES[i - 1],
                "kind": "sdcard" if i == 0 else "usb",
                "total_kb": usage.f_blocks * usage.f_frsize // 1024,
                "free_kb": usage.f_bavail * usage.f_frsize // 1024,
            })
        self._json(200, {"volumes": volumes})

    def api_fs_list(self, query):
        q = urllib.parse.parse_qs(query)
        rel = (q.get("path") or ["/"])[0]
        target = self.vol_join(q, rel)
        if target is None or not os.path.isdir(target):
            return self._send(404, "no such directory\n")
        entries = []
        dir_parts = [p for p in rel.split("/") if p not in ("", ".")]
        for name in sorted(os.listdir(target)):
            p = os.path.join(target, name)
            try:
                st = os.stat(p)
            except OSError:
                continue
            is_dir = os.path.isdir(p)
            entry = {
                "name": name,
                "size": 0 if is_dir else st.st_size,
                "dir": is_dir,
                "mtime": iso(st.st_mtime),
            }
            if (not is_dir and st.st_size <= EDIT_MAX
                    and self.is_editable(dir_parts + [name])):
                entry["edit"] = True
            if self.is_protected(dir_parts + [name]):
                entry["protected"] = True
            entries.append(entry)
            if len(entries) >= 6000:
                break
        self._json(200, {
            "vol": (q.get("vol") or ["SD"])[0],
            "path": "/" + "/".join(p for p in rel.split("/") if p not in ("", ".")),
            "entries": entries,
            "truncated": False,
        })

    def api_fs_download(self, query):
        q = urllib.parse.parse_qs(query)
        rel = (q.get("path") or [""])[0]
        target = self.vol_join(q, rel)
        if target is None or not os.path.isfile(target):
            return self._send(404, "cannot open file\n")
        with open(target, "rb") as fh:
            data = fh.read()
        self._send(200, data, "application/octet-stream", {
            "Content-Disposition": 'attachment; filename="%s"'
                                   % os.path.basename(target),
        })

    # Same lists as webui_fs.cpp: upload/delete refuse PROTECTED, and only the
    # editor's save endpoint may change EDITABLE files (root folder only), and
    # the profiles' files (PROFILE_EDITABLE in /profiles/<id>/, and
    # /profiles/active.txt).
    CONFIG_FILES = {"wpa_supplicant.conf", "cmdline.txt", "config.txt"}
    PROTECTED = CONFIG_FILES
    # Set by vol_join: the request is for the SD card.
    on_sd = True
    EDITABLE = CONFIG_FILES | {"atari800.cfg", "bma800xl.cfg", "bma800xl-global.cfg"}
    PROFILE_EDITABLE = {"profile.txt", "bma800xl.cfg", "atari800.cfg"}

    def is_protected(self, parts):
        """parts: the path segments below the volume's root, the name last.
        The entries the device will not rename or delete (on the SD card)."""
        return self.on_sd and bool(parts) and (parts[0].lower() == "firmware"
                                               or parts[-1].lower() in self.PROTECTED)

    def is_editable(self, parts):
        """parts: the path segments below the volume's root, the file name
        last. Only on the SD card."""
        if not self.on_sd or not parts or parts[0].lower() != "profiles":
            return self.on_sd and len(parts) == 1 and parts[0].lower() in self.EDITABLE
        if len(parts) == 2:
            return parts[1].lower() == "active.txt"
        return len(parts) == 3 and parts[2].lower() in self.PROFILE_EDITABLE

    def vol_join(self, q, rel):
        """The file for the request's vol and path: the SD card is --root,
        USB, USB2 and USB3 the --usb folders. None for an unknown volume or
        an unsafe path."""
        vol = (q.get("vol") or ["SD"])[0]
        self.on_sd = vol == "SD"
        if self.on_sd:
            return safe_join(ARGS.root, rel)
        for i, root in enumerate(ARGS.usb):
            if vol == USB_VOLUMES[i]:
                return safe_join(root, rel)
        return None

    def api_fs_upload(self, query):
        length = self.headers.get("Content-Length")
        if length is None:
            self._drain_body()
            return self._send(411, "Content-Length header required\n")
        length = int(length)
        q = urllib.parse.parse_qs(query)
        rel = (q.get("path") or [""])[0]
        target = self.vol_join(q, rel)
        if target is None or rel in ("", "/"):
            self._drain_body()
            return self._send(400, "bad path\n")
        parts = [p for p in rel.split("/") if p not in ("", ".")]
        if self.is_protected(parts):
            self._drain_body()
            return self._send(403, "that path is protected\n")
        if os.path.isdir(target):
            self._drain_body()
            return self._send(409, "target is a directory\n")
        overwrite = (q.get("overwrite") or ["0"])[0] == "1"
        if os.path.exists(target) and not overwrite:
            self._drain_body()
            return self._send(409, "file exists\n")

        os.makedirs(os.path.dirname(target), exist_ok=True)
        tmp = target + ".part"
        got = 0
        try:
            with open(tmp, "wb") as fh:
                while got < length:
                    chunk = self.rfile.read(min(length - got, 65536))
                    if not chunk:
                        break
                    fh.write(chunk)
                    got += len(chunk)
        except OSError as e:
            if os.path.exists(tmp):
                os.remove(tmp)
            return self._send(507, "write failed: %s\n" % e)
        if got != length:
            os.remove(tmp)
            return self._send(400, "upload truncated\n")
        os.replace(tmp, target)
        # Like the device: keep the file's original (local) modified time.
        mtime = (q.get("mtime") or [""])[0]
        try:
            ts = _dt.datetime.strptime(mtime, "%Y-%m-%dT%H:%M:%S").timestamp()
            os.utime(target, (ts, ts))
        except (ValueError, OverflowError, OSError):
            pass
        sys.stderr.write("  [mock] uploaded %s (%d bytes)\n" % (target, got))
        self._json(200, {"ok": True, "size": got})

    def api_fs_save(self, query):
        if not self.headers.get("X-BMA800XL-Web"):
            self._drain_body()
            return self._send(403, "missing X-BMA800XL-Web header\n")
        length = self.headers.get("Content-Length")
        if length is None:
            self._drain_body()
            return self._send(411, "Content-Length header required\n")
        length = int(length)
        q = urllib.parse.parse_qs(query)
        rel = (q.get("path") or [""])[0]
        target = self.vol_join(q, rel)
        parts = [p for p in rel.split("/") if p not in ("", ".")]
        if target is None or not self.is_editable(parts):
            self._drain_body()
            return self._send(403, "that file cannot be edited\n")
        if length > EDIT_MAX:
            self._drain_body()
            return self._send(413, "file too large to edit\n")
        if os.path.isdir(target):
            self._drain_body()
            return self._send(409, "target is a directory\n")

        data = self.rfile.read(length)
        if len(data) != length:
            return self._send(400, "upload truncated\n")
        if b"\0" in data:
            return self._send(400, "not a text file\n")

        # Same .part / .bak dance as the device.
        tmp = target + ".part"
        with open(tmp, "wb") as fh:
            fh.write(data)
        if os.path.exists(target):
            os.replace(target, target + ".bak")
        os.replace(tmp, target)
        sys.stderr.write("  [mock] saved %s (%d bytes)\n" % (target, length))
        self._json(200, {"ok": True, "size": length})

    def api_fs_autostart(self, query):
        self._drain_body()
        q = urllib.parse.parse_qs(query)
        rel = (q.get("path") or [""])[0]
        target = self.vol_join(q, rel)
        if target is None or rel in ("", "/"):
            return self._send(400, "bad path\n")
        ext = os.path.splitext(target)[1].lstrip(".").lower()
        if ext not in self.RUN_TYPES:
            return self._send(400, "not an autostartable file type\n")
        if not os.path.isfile(target):
            return self._send(404, "no such file\n")
        save = (urllib.parse.parse_qs(query).get("save") or [""])[0] == "1"
        sys.stderr.write("  [mock] autostart %s%s (no-op)\n" % (target, ", save" if save else ""))
        self._json(202, {"ok": True})

    def api_media(self, path, query):
        """The media requests, done at once (the device queues them)."""
        self._drain_body()
        if not self.headers.get("X-BMA800XL-Web"):
            return self._send(403, "missing X-BMA800XL-Web header\n")
        q = urllib.parse.parse_qs(query)
        unit = None
        if path.startswith("/api/drive/"):
            try:
                unit = int((q.get("unit") or [""])[0])
            except ValueError:
                unit = 0
            if not 1 <= unit <= 8:
                return self._send(400, "unit must be 1 to 8\n")
        if path == "/api/hard-disk/set":
            iface = (q.get("interface") or [""])[0]
            if iface not in ("off", "mio", "bb"):
                return self._send(400, "interface must be off, mio or bb\n")
            rel = (q.get("path") or [""])[0]
            hdd = MEDIA["hard_disk"]
            if iface != "off" and rel:
                target = self.vol_join(q, rel)
                if target is None or rel == "/":
                    return self._send(400, "bad path\n")
                if not os.path.isfile(target):
                    return self._send(404, "no such file\n")
                HARD_DISKS[iface].update(vol=(q.get("vol") or ["SD"])[0], path=rel)
            if iface != hdd["interface"] or rel:
                hdd["reboot_needed"] = True
            hdd["interface"] = iface
            own = HARD_DISKS.get(iface, {"vol": "", "path": "", "rom": {"vol": "", "path": ""}})
            hdd.update(vol=own["vol"], path=own["path"], rom=dict(own["rom"]))
        elif path.endswith("/attach"):
            rel = (q.get("path") or [""])[0]
            target = self.vol_join(q, rel)
            if target is None or rel in ("", "/"):
                return self._send(400, "bad path\n")
            if not os.path.isfile(target):
                return self._send(404, "no such file\n")
            image = {"vol": (q.get("vol") or ["SD"])[0], "path": rel}
            if unit is not None:
                MEDIA["drives"][unit - 1].update(state="inserted", **image)
            else:
                MEDIA["cassette"].update(image)
        elif path == "/api/drive/off":
            MEDIA["drives"][unit - 1].update(state="off", vol="", path="")
        elif unit is not None:
            drive = MEDIA["drives"][unit - 1]
            if drive["state"] == "inserted":
                drive.update(state="empty", vol="", path="")
        elif path == "/api/cart/detach":
            MEDIA["cart"].update(type=0, name="", vol="", path="")
            if (q.get("save") or [""])[0] == "1":
                sys.stderr.write("  [mock] atari800.cfg saved\n")
        else:
            MEDIA["cassette"].update(vol="", path="")
        sys.stderr.write("  [mock] %s %s\n" % (path, query))
        self._json(202, {"ok": True})

    def api_fs_delete(self, query):
        self._drain_body()
        q = urllib.parse.parse_qs(query)
        rel = (q.get("path") or [""])[0]
        target = self.vol_join(q, rel)
        if target is None or rel in ("", "/"):
            return self._send(400, "bad path\n")
        parts = [p for p in rel.split("/") if p not in ("", ".")]
        if self.is_protected(parts):
            return self._send(403, "that path is protected\n")
        # Like the device: any "recursive" parameter needs the custom header,
        # and =1 deletes a folder together with its contents.
        if "recursive" in q and not self.headers.get("X-BMA800XL-Web"):
            return self._send(403, "missing X-BMA800XL-Web header\n")
        if (q.get("recursive") or [""])[0] == "1" and os.path.isdir(target):
            return self._delete_tree(target)
        try:
            if os.path.isdir(target):
                os.rmdir(target)
            elif os.path.exists(target):
                os.remove(target)
            else:
                return self._send(404, "no such file\n")
        except OSError as e:
            return self._send(409, "cannot delete: %s\n" % e)
        sys.stderr.write("  [mock] deleted %s\n" % target)
        self._json(200, {"ok": True})

    def _delete_tree(self, target):
        """Folder plus contents (the device also stops at 24 levels deep)."""
        removed = sum(len(d) + len(f) for _, d, f in os.walk(target)) + 1
        try:
            shutil.rmtree(target)
        except OSError as e:
            return self._send(409, "could not delete everything: %s\n" % e)
        sys.stderr.write("  [mock] deleted folder tree %s (%d items)\n" % (target, removed))
        self._json(200, {"ok": True})

    def api_fs_mkdir(self, query):
        self._drain_body()
        if not self.headers.get("X-BMA800XL-Web"):
            return self._send(403, "missing X-BMA800XL-Web header\n")
        q = urllib.parse.parse_qs(query)
        rel = (q.get("path") or [""])[0]
        target = self.vol_join(q, rel)
        parts = [p for p in rel.split("/") if p not in ("", ".")]
        if target is None or not parts:
            return self._send(400, "bad path\n")
        if not valid_entry_name(parts[-1]):
            return self._send(400, BAD_NAME_TEXT)
        if self.is_protected(parts):
            return self._send(403, "that path is protected\n")
        if os.path.lexists(target):
            return self._send(409, "already exists\n")
        if not os.path.isdir(os.path.dirname(target)):
            return self._send(404, "parent folder not found\n")
        try:
            os.mkdir(target)
        except OSError as e:
            return self._send(500, "cannot create folder: %s\n" % e)
        sys.stderr.write("  [mock] created folder %s\n" % target)
        self._json(200, {"ok": True})

    def api_fs_rename(self, query):
        self._drain_body()
        if not self.headers.get("X-BMA800XL-Web"):
            return self._send(403, "missing X-BMA800XL-Web header\n")
        q = urllib.parse.parse_qs(query)
        rel = (q.get("path") or [""])[0]
        new_name = (q.get("to") or [""])[0]
        target = self.vol_join(q, rel)
        parts = [p for p in rel.split("/") if p not in ("", ".")]
        if target is None or not parts:
            return self._send(400, "bad path\n")
        if not valid_entry_name(new_name):
            return self._send(400, BAD_NAME_TEXT)
        if self.is_protected(parts) or self.is_protected(parts[:-1] + [new_name]):
            return self._send(403, "that path is protected\n")
        if not os.path.lexists(target):
            return self._send(404, "no such file\n")
        new_target = os.path.join(os.path.dirname(target), new_name)
        if parts[-1] == new_name:
            return self._json(200, {"ok": True})
        # On the card a change of case only is the same name, not a clash.
        if os.path.lexists(new_target) and not os.path.samefile(target, new_target):
            return self._send(409, "already exists\n")
        try:
            os.rename(target, new_target)
        except OSError as e:
            return self._send(500, "rename failed: %s\n" % e)
        sys.stderr.write("  [mock] renamed %s -> %s\n" % (target, new_target))
        self._json(200, {"ok": True})


def main():
    global ARGS
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--port", type=int, default=8000)
    parser.add_argument("--root", default=REPO_ROOT,
                        help="folder the mock file browser serves (default: repo root)")
    parser.add_argument("--usb", action="append", default=[], metavar="DIR",
                        help="a folder to serve as a USB stick (up to three; "
                             "default: build/webui_dev_usb)")
    parser.add_argument("--no-usb", dest="no_usb", action="store_true",
                        help="no USB stick")
    parser.add_argument("--throttled", default="0x0",
                        help="mock /get_throttled bitmask, e.g. 0x50000 for past under-voltage")
    parser.add_argument("--pin", default="",
                        help="require this PIN via HTTP Basic Auth (like the device)")
    parser.add_argument("--no-watch", dest="watch", action="store_false",
                        help="disable browser live reload")
    ARGS = parser.parse_args()
    ARGS.root = os.path.abspath(os.path.expanduser(ARGS.root))
    if ARGS.no_usb:
        ARGS.usb = []
    elif not ARGS.usb:
        ARGS.usb = [DEFAULT_USB]
        os.makedirs(DEFAULT_USB, exist_ok=True)
    ARGS.usb = [os.path.abspath(os.path.expanduser(d)) for d in ARGS.usb[:3]]

    if not os.path.isdir(ASSET_DIR):
        sys.exit("asset directory not found: " + ASSET_DIR)

    print("BMA800XL web UI dev server")
    # The Update page's settings and list of official releases, as in a build.
    update_tools = os.path.join(REPO_ROOT, "tools", "update")
    subprocess.run([sys.executable, os.path.join(update_tools, "updater_cfg.py"),
                    "webui-js"], check=True)
    subprocess.run([sys.executable, os.path.join(update_tools, "gen_update_manifest.py"),
                    "webui"], check=True)

    server = ThreadingHTTPServer(("0.0.0.0", ARGS.port), Handler)
    print("  assets : %s" % ASSET_DIR)
    print("  browse : %s" % ARGS.root)
    for vol, root in zip(USB_VOLUMES, ARGS.usb):
        print("  %-6s : %s" % (vol.lower(), root))
    print("  reload : %s" % ("on" if ARGS.watch else "off"))
    print("  pin    : %s" % (ARGS.pin if ARGS.pin else "(none)"))
    print("  open   : http://localhost:%d/" % ARGS.port)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass


if __name__ == "__main__":
    main()
