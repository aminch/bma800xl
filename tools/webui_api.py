#!/usr/bin/env python3
#
# webui_api.py - a menu for trying BMA800XL's web API from a PC.
#
# BMA800XL - A bare metal Atari 800XL emulator for Raspberry Pi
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
# Source: docs/API.md.
#

"""Menu for trying BMA800XL's web API (docs/API.md) from a PC.

    python3 tools/webui_api.py 192.168.1.50
    python3 tools/webui_api.py 192.168.1.50:8080 --pin 1234

Also works against tools/webui_dev_server.py (localhost:8000).
"""

import argparse
import base64
import json
import sys
import time
import urllib.error
import urllib.parse
import urllib.request

ARGS = None

DRIVE_STATE = {"off": "off", "empty": "empty", "inserted": ""}
HARD_DISK = {"off": "off", "mio": "ICD MIO", "bb": "CSS Black Box"}


class ApiError(Exception):
    pass


def call(method, path, params=None, raw=False):
    """Sends one request; returns the parsed JSON (or text with raw)."""
    url = "http://%s%s" % (ARGS.host, path)
    if params:
        url += "?" + urllib.parse.urlencode(params)
    headers = {"X-BMA800XL-Web": "1"}
    if ARGS.pin:
        token = base64.b64encode(("bma800xl:" + ARGS.pin).encode()).decode()
        headers["Authorization"] = "Basic " + token
    request = urllib.request.Request(url, method=method, headers=headers,
                                     data=b"" if method == "POST" else None)
    try:
        with urllib.request.urlopen(request, timeout=10) as reply:
            body = reply.read().decode("utf-8", "replace")
            status = reply.status
    except urllib.error.HTTPError as e:
        raise ApiError("HTTP %d: %s" % (e.code, e.read().decode("utf-8", "replace").strip()))
    except (urllib.error.URLError, OSError) as e:
        raise ApiError("cannot reach %s: %s" % (ARGS.host, getattr(e, "reason", e)))
    if raw or not body:
        return body if raw else {"status": status}
    try:
        return json.loads(body)
    except ValueError:
        return body


def image(entry):
    if not entry.get("path"):
        return ""
    return "%s:%s" % (entry.get("vol") or "?", entry["path"])


def show_media(status):
    if "drives" not in status:
        print("  (this BMA800XL is too old to report its media)")
        return
    for d in status["drives"]:
        print("  D%d:  %s" % (d["unit"], image(d) or DRIVE_STATE.get(d["state"], d["state"])))
    cart = status.get("cart") or {}
    print("  Cart: %s" % ("%s  (%s)" % (image(cart), cart.get("name")) if cart.get("type") else "none"))
    print("  C:   %s" % (image(status.get("cassette") or {}) or "none"))
    hdd = status.get("hard_disk")
    if hdd:
        line = HARD_DISK.get(hdd["interface"], hdd["interface"])
        if hdd["interface"] != "off":
            line += "  %s" % (image(hdd) or "(no disk image)")
        if hdd["reboot_needed"]:
            line += "  (after a reboot)"
        elif hdd["running"] != hdd["interface"]:
            line += "  (not started: see the log)"
        print("  HDD:  %s" % line)


def ask(prompt, default=None):
    text = input("%s%s: " % (prompt, " [%s]" % default if default else "")).strip()
    return text or (default or "")


def ask_unit():
    text = ask("Drive (1-8)", "1")
    if not text.isdigit() or not 1 <= int(text) <= 8:
        raise ApiError("not a drive: " + text)
    return int(text)


def choose_volume():
    volumes = call("GET", "/api/volumes")["volumes"]
    if len(volumes) == 1:
        return volumes[0]["id"]
    for i, v in enumerate(volumes, 1):
        print("  %d) %s" % (i, v["id"]))
    text = ask("Volume", "1")
    if not text.isdigit() or not 1 <= int(text) <= len(volumes):
        raise ApiError("no such volume: " + text)
    return volumes[int(text) - 1]["id"]


def pick_file(title):
    """Browses the card or a USB stick; returns (vol, path), or None."""
    vol = choose_volume()
    folder = "/"
    while True:
        listing = call("GET", "/api/fs/list", {"vol": vol, "path": folder})
        entries = sorted(listing["entries"], key=lambda e: (not e["dir"], e["name"].lower()))
        print("\n%s  %s:%s" % (title, vol, folder))
        if folder != "/":
            print("   0) ..")
        for i, e in enumerate(entries, 1):
            print("  %2d) %s%s" % (i, e["name"], "/" if e["dir"] else ""))
        text = ask("Number, or Return to cancel")
        if not text:
            return None
        if text == "0" and folder != "/":
            folder = folder.rstrip("/").rsplit("/", 1)[0] or "/"
            continue
        if not text.isdigit() or not 1 <= int(text) <= len(entries):
            print("  ? not in the list")
            continue
        e = entries[int(text) - 1]
        path = folder.rstrip("/") + "/" + e["name"]
        if e["dir"]:
            folder = path
        else:
            return vol, path


def show_after(seconds=0.5):
    """The media, shortly after a queued request."""
    time.sleep(seconds)
    show_media(call("GET", "/api/status"))


# ---- the menu's commands ----

def cmd_status():
    s = call("GET", "/api/status")
    print("  %s %s on %s, api_version %s" % (s.get("machine"), s.get("version"),
                                            s.get("model"), s.get("api_version")))
    print("  Network: %s  %s" % (s.get("net_text"), s.get("ip")))
    if s.get("profile"):
        print("  Profile: %s" % s["profile"]["name"])
    show_media(s)


def cmd_status_json():
    print(json.dumps(call("GET", "/api/status"), indent=2))


def cmd_volumes():
    for v in call("GET", "/api/volumes")["volumes"]:
        size = ("  %d MB free of %d MB" % (v["free_kb"] // 1024, v["total_kb"] // 1024)
                if "total_kb" in v else "")
        print("  %-5s %s%s" % (v["id"], v["kind"], size))


def cmd_disk_insert():
    picked = pick_file("Disk image")
    if picked:
        unit = ask_unit()
        call("POST", "/api/drive/attach", {"unit": unit, "vol": picked[0], "path": picked[1]})
        print("  Queued.")
        show_after()


def cmd_disk_eject():
    call("POST", "/api/drive/detach", {"unit": ask_unit()})
    print("  Queued.")
    show_after()


def cmd_drive_off():
    call("POST", "/api/drive/off", {"unit": ask_unit()})
    print("  Queued.")
    show_after()


def cmd_cart_remove():
    if ask("Remove the cartridge? The Atari restarts (y/n)", "n").lower() == "y":
        save = ask("Keep it out after a reboot (saves atari800.cfg)? (y/n)", "n").lower() == "y"
        call("POST", "/api/cart/detach", {"save": "1"} if save else None)
        print("  Queued.")
        show_after()


def cmd_tape_insert():
    picked = pick_file("Tape image")
    if picked:
        call("POST", "/api/tape/attach", {"vol": picked[0], "path": picked[1]})
        print("  Queued.")
        show_after()


def cmd_tape_eject():
    call("POST", "/api/tape/detach")
    print("  Queued.")
    show_after()


def cmd_hard_disk():
    print("  1) Off  2) ICD MIO  3) CSS Black Box")
    iface = {"1": "off", "2": "mio", "3": "bb"}.get(ask("Interface", "2"))
    if iface is None:
        raise ApiError("not 1, 2 or 3")
    params = {"interface": iface}
    if iface != "off" and ask("Choose a disk image? (y/n)", "y").lower() == "y":
        picked = pick_file("Hard disk image")
        if not picked:
            return
        params.update(vol=picked[0], path=picked[1])
    call("POST", "/api/hard-disk/set", params)
    print("  Queued. Used after a reboot.")
    show_after()


def list_profiles():
    """Prints the profiles, numbered; returns GET /api/profiles' reply."""
    data = call("GET", "/api/profiles")
    if data.get("message"):
        print("  ! %s" % data["message"])
    for i, p in enumerate(data["profiles"], 1):
        print("  %d) %s%s" % (i, p["name"], "  (running)" if p["id"] == data["running"] else ""))
    return data


def ask_profile(title):
    """Lists the profiles and asks for one; returns it."""
    print("  %s:" % title)
    profiles = list_profiles()["profiles"]
    text = ask("Profile")
    if not text.isdigit() or not 1 <= int(text) <= len(profiles):
        raise ApiError("not in the list: " + text)
    return profiles[int(text) - 1]


def cmd_profiles():
    data = list_profiles()
    for p in data["profiles"]:
        s = p["summary"]
        print("\n  %s (%s)" % (p["name"], p["id"]))
        print("    %s %dK, %s %s" % (s["machine"], s["ram_kb"], s["tv"], s["resolution"] or "auto"))
        for key in ("os", "basic", "cartridge", "hard_disk", "hard_disk_image",
                    "disk_set", "autostart", "ports", "keyboard", "picture"):
            if s.get(key):
                print("    %-16s %s" % (key + ":", s[key]))
        for i, disk in enumerate(s.get("disks") or [], 1):
            if disk:
                print("      D%d: %s" % (i, disk))
        print("    files: %s" % ", ".join(p["files"].values()))


def cmd_profiles_json():
    print(json.dumps(call("GET", "/api/profiles"), indent=2))


def cmd_profile_switch():
    p = ask_profile("Switch to")
    if ask("Switch to %s? BMA800XL reboots (y/n)" % p["name"], "n").lower() == "y":
        call("POST", "/api/profiles/switch", {"id": p["id"]})
        print("  Queued: rebooting into %s." % p["name"])


def cmd_profile_rename():
    p = ask_profile("Rename")
    name = ask("New name", p["name"])
    call("POST", "/api/profiles/rename", {"id": p["id"], "name": name})
    print("  Renamed.")


def cmd_profile_delete():
    p = ask_profile("Delete")
    if ask("Delete %s and its folder? (y/n)" % p["name"], "n").lower() == "y":
        call("POST", "/api/profiles/delete", {"id": p["id"]})
        print("  Deleted.")


def cmd_reboot():
    if ask("Reboot BMA800XL? (y/n)", "n").lower() == "y":
        call("POST", "/api/reboot")
        print("  Rebooting.")


def cmd_autostart():
    picked = pick_file("Start a file")
    if picked:
        params = {"vol": picked[0], "path": picked[1]}
        if ask("Keep it in after a reboot (saves atari800.cfg)? (y/n)", "n").lower() == "y":
            params["save"] = "1"
        call("POST", "/api/fs/autostart", params)
        print("  Queued.")
        show_after(1.0)


def cmd_reset():
    if ask("Cold start the Atari? (y/n)", "n").lower() == "y":
        call("POST", "/api/reset")
        print("  Queued.")


def cmd_capture():
    print("  Saved: %s" % call("POST", "/api/screen-capture", raw=True).strip())


COMMANDS = [
    ("Status and media", cmd_status),
    ("Status as JSON", cmd_status_json),
    ("Volumes", cmd_volumes),
    ("Insert a disk in a drive", cmd_disk_insert),
    ("Eject a disk", cmd_disk_eject),
    ("Switch a drive off", cmd_drive_off),
    ("Remove the cartridge", cmd_cart_remove),
    ("Insert a tape", cmd_tape_insert),
    ("Eject the tape", cmd_tape_eject),
    ("Set the hard disk", cmd_hard_disk),
    ("Start a file (autostart)", cmd_autostart),
    ("Cold start the Atari", cmd_reset),
    ("Take a screen capture", cmd_capture),
    ("Profiles", cmd_profiles),
    ("Profiles as JSON", cmd_profiles_json),
    ("Switch profile", cmd_profile_switch),
    ("Rename a profile", cmd_profile_rename),
    ("Delete a profile", cmd_profile_delete),
    ("Reboot BMA800XL", cmd_reboot),
]


def main():
    global ARGS
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("host", help="the device's address, with :port if not 80")
    parser.add_argument("--pin", default="", help="the web UI PIN, if one is set")
    ARGS = parser.parse_args()

    while True:
        print("\nBMA800XL web API at %s" % ARGS.host)
        for i, (name, _) in enumerate(COMMANDS, 1):
            print("  %2d) %s" % (i, name))
        print("   q) Quit")
        try:
            text = input("> ").strip().lower()
        except EOFError:
            return
        if text in ("q", "quit"):
            return
        if not text.isdigit() or not 1 <= int(text) <= len(COMMANDS):
            continue
        try:
            COMMANDS[int(text) - 1][1]()
        except ApiError as e:
            print("  Error: %s" % e)
        except (KeyboardInterrupt, EOFError):
            print()


if __name__ == "__main__":
    try:
        main()
    except KeyboardInterrupt:
        print()
        sys.exit(0)
