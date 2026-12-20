# BMA800XL Web API

The web UI (see *Networking and the web UI* in the
[User Guide](USER_GUIDE.md#networking-and-the-web-ui)) is built on a small
HTTP API that other programs can use too, for example to copy games onto the
card and start them from a PC. This page is the contract for that API.
Anything not described here, such as the static page files, can change at
any time.

The API is only available when networking and the web UI are on. See the
User Guide for how to turn them on and set a PIN.

## Versioning

`GET /api/status` returns `"api_version"`, a whole number. **The current
version is 1.** It is separate from the BMA800XL release number
(`"version"`).

- **Compatible changes keep the version number.** These are new endpoints,
  new optional query parameters, new fields in a JSON response, and new
  values in a list. Clients must ignore fields they don't recognise.
- **Breaking changes increase the version number.** These are removing or
  renaming an endpoint, parameter or field, changing a field's type, and
  changing what an existing call does.

Check `api_version` when you connect, and refuse to run (or warn the user)
if it is higher than the version you were written for. A device too old to
report `api_version` (BMA800XL 1.8.0 and earlier) speaks version 1 without
the additions marked *since* a later release below.

## Connecting

- **Address.** The device answers at the address shown at the bottom of the
  screen once the Pi has one (`WEB UI: HTTP://192.168.1.50/`), on port 80,
  or on 8080 if port 80 can't be used. The address is also in the log.
- **One request at a time.** The server handles one request at a time, in
  the order they arrive. Don't open many connections in parallel, and leave
  some time between status polls (once every second or two is plenty).
- **PIN.** When a PIN is set (`webui_pin` in `cmdline.txt`), every request
  needs HTTP Basic Auth with the PIN as the password. The username is
  ignored. A wrong or missing PIN gets `401`, and a wrong PIN also waits half
  a second before answering.
- **The `X-BMA800XL-Web` header.** Calls marked *header* below are refused
  with `403` unless the request carries `X-BMA800XL-Web: 1`. A web page on
  another site can't send that header, so this stops other sites from using
  a browser's saved PIN to change the device. Sending it on every request is
  fine.
- **No CORS.** The server never answers CORS preflights, so a web page served
  from anywhere else can't call the API from a browser. Desktop and mobile
  apps are not affected.
- **Errors.** Anything other than `2xx` has a short plain-text body saying
  what went wrong (for example `no such file`). The wording is for people and
  may change; use the status code in your program.
- **Text.** JSON is UTF-8. File names on the card are read in code page 850
  and sent as UTF-8.

### Paths and volumes

Files are named with two query parameters:

| Parameter | Meaning |
| --- | --- |
| `vol` | The volume: the SD card's id as `GET /api/volumes` reports it (`SD`), or `USB`, `USB2` or `USB3` for a USB stick. Leave it out for the SD card. |
| `path` | An absolute path inside that volume, starting with `/`, such as `/games/star_raiders.atr`. Use `/` as the separator. |

URL-encode both values. A path containing `..` is refused with `400`, and a
USB stick that isn't plugged in with `404`.

### Requests that are queued

Some calls ask the emulator to do something: autostart, reset, reboot, shut
down, insert or eject media, switch profile. These answer `202 Accepted` as soon as the
request is queued, before the emulator acts on it. Whether it worked isn't
part of the reply. If the BMA800XL menu is open, it is closed so the request
can run, except for inserting and ejecting media, which happen with the menu
open.

## Endpoints

| Method and path | Header | Does |
| --- | --- | --- |
| `GET /api/status` | | Machine and network status |
| `GET /api/volumes` | | The SD card and USB sticks, with their size |
| `GET /api/fs/list` | | List a folder |
| `GET /api/fs/download` | | Download a file |
| `POST /api/fs/upload` | | Upload a file |
| `POST /api/fs/save` | header | Replace a config file |
| `POST /api/fs/delete` | with `recursive=1` | Delete a file or folder |
| `POST /api/fs/mkdir` | header | Create a folder |
| `POST /api/fs/rename` | header | Rename a file or folder |
| `POST /api/fs/autostart` | | Start a file on the Atari |
| `POST /api/reset` | | Cold start the Atari |
| `POST /api/screen-capture` | header | Save a PNG screen capture *(since 1.6.0)* |
| `POST /api/drive/attach` | header | Insert a disk image in a drive *(since 1.9.0)* |
| `POST /api/drive/detach` | header | Eject a drive's disk *(since 1.9.0)* |
| `POST /api/drive/off` | header | Switch a drive off *(since 1.9.0)* |
| `POST /api/cart/detach` | header | Remove the cartridge *(since 1.9.0)* |
| `POST /api/tape/attach` | header | Insert a tape image in the cassette recorder *(since 1.9.0)* |
| `POST /api/tape/detach` | header | Eject the tape *(since 1.9.0)* |
| `POST /api/hard-disk/set` | header | Set the hard disk, used after a reboot *(since 1.9.0)* |
| `GET /api/profiles` | | The profiles, with a summary of each *(since 2.0.0)* |
| `POST /api/profiles/switch` | header | Reboot into a profile *(since 2.0.0)* |
| `POST /api/profiles/rename` | header | Rename a profile *(since 2.0.0)* |
| `POST /api/profiles/delete` | header | Delete a profile *(since 2.0.0)* |
| `POST /api/reboot` | header | Restart BMA800XL |
| `POST /api/shutdown` | header | Power off |
| `POST /api/webui/disable` | | Stop the web UI until the next boot |

### GET /api/status

```json
{
  "api_version": 1,
  "hostname": "bma800xl",
  "version": "1.8.1",
  "git": "668df5d",
  "machine": "Atari 800XL",
  "model": "Raspberry Pi 4 Model B",
  "ip": "192.168.1.50",
  "net_status": 13,
  "net_text": "connected (Wi-Fi)",
  "uptime_secs": 8123,
  "soc_temp_c": 48.6,
  "throttled": 0,
  "caps": {
    "settings": "/atari800.cfg",
    "run": ["atr", "atx", "xfd", "dcm", "pro", "xex", "com", "exe", "obx",
            "bas", "lst", "car", "rom", "bin", "a52", "cas"],
    "basic": ""
  },
  "profile": {"id": "main", "name": "Main"},
  "drives": [
    {"unit": 1, "state": "inserted", "vol": "SD", "path": "/games/star_raiders.atr"},
    {"unit": 2, "state": "empty", "vol": "", "path": ""},
    {"unit": 3, "state": "off", "vol": "", "path": ""}
  ],
  "cart": {"type": 1, "name": "Standard 8 KB cartridge", "vol": "SD", "path": "/carts/basic.car"},
  "cassette": {"vol": "", "path": ""},
  "hard_disk": {"interface": "mio", "running": "mio", "vol": "SD", "path": "/hdd/mio.img",
                "rom": {"vol": "SD", "path": "/roms/mio.rom"}, "reboot_needed": false}
}
```

(`drives` lists D1: to D8:; the example is shortened.)

| Field | Meaning |
| --- | --- |
| `api_version` | This API's version (see [Versioning](#versioning)). *Since 1.8.1.* |
| `version` | The BMA800XL release |
| `git` | The source revision the kernel was built from |
| `machine` | `Atari 800XL` |
| `model` | The Raspberry Pi model |
| `ip` | The device's address, or `""` before it has one |
| `net_status`, `net_text` | Network state as a number and as text |
| `uptime_secs` | Seconds since the Pi started |
| `soc_temp_c` | Chip temperature in °C, or `null` if not known |
| `throttled` | The Pi firmware's under-voltage and throttling bits, or `null` |
| `caps.settings` | The running profile's emulator settings file on the card: `/atari800.cfg`, or `/profiles/<id>/atari800.cfg` *(since 2.0.0)* |
| `caps.run` | File extensions `POST /api/fs/autostart` accepts |
| `caps.basic` | Always `""` on BMA800XL |
| `profile` | The running profile: its `id` (its folder in `/profiles`, or `main`) and `name`. *Since 2.0.0.* |
| `drives` | Drives D1: to D8:, in order. `state` is `off` (switched off in the menu or with `POST /api/drive/off`), `empty` or `inserted`. `vol` and `path` name the disk image as you'd pass them to the file calls, or are both `""` when the drive has none. An image opened from somewhere other than the SD card or a USB stick is shown as atari800 has it. *Since 1.9.0.* |
| `cart` | The cartridge: atari800's cartridge `type` number and its `name`, with `vol` and `path` as for a drive. `type` is `0` and the rest `""` when there is none. *Since 1.9.0.* |
| `cassette` | The tape in the cassette recorder, with `vol` and `path` as for a drive. *Since 1.9.0.* |
| `hard_disk` | The hard disk. `interface` is the one set: `off`, `mio` (ICD MIO) or `bb` (CSS Black Box); `running` the one running since boot, `off` if it couldn't start (the log says why). `vol` and `path` are the set interface's disk image and `rom` its ROM, as for a drive, `""` when off or not set. `reboot_needed` is `true` after a change in the web UI or the menu, until a reboot. *Since 1.9.0.* |

`drives`, `cart`, `cassette` and `hard_disk` are read from the emulator when you ask, so
status takes up to a frame longer to answer. If the emulator is busy for
more than a quarter of a second, the last values read are sent instead.

While BMA800XL is restarting, status fails or the connection is refused
until it is back.

### GET /api/volumes

```json
{"volumes": [
  {"id": "SD", "kind": "sdcard", "total_kb": 30535680, "free_kb": 29000000},
  {"id": "USB", "kind": "usb", "total_kb": 7812500, "free_kb": 7000000}
]}
```

Only USB sticks that are plugged in are listed. A stick's `total_kb` and
`free_kb` are left out if its size can't be read.

### GET /api/fs/list?vol=&path=

```json
{"vol": "SD", "path": "/games", "entries": [
  {"name": "star_raiders.atr", "size": 92176, "dir": false, "mtime": "2026-03-01T12:00:00"},
  {"name": "demos", "size": 0, "dir": true, "mtime": "2026-03-01T12:00:00"}
], "truncated": false}
```

`mtime` is the time stored on the card, with no time zone, or `""` if there
is none. `"edit": true` marks a file `POST /api/fs/save` will replace.
`"protected": true` marks an entry that upload, delete and rename refuse. At
most 6000 entries are listed; `truncated` is `true` if there were more.
Errors: `404` if the folder doesn't exist.

### GET /api/fs/download?vol=&path=

The file's bytes, as `application/octet-stream`. Errors: `404` if the file
doesn't exist.

### POST /api/fs/upload?vol=&path=

The request body is the file. A `Content-Length` header is required (`411`
without one).

| Parameter | Meaning |
| --- | --- |
| `overwrite=1` | Replace a file that is already there. Without it the answer is `409`. |
| `mtime=YYYY-MM-DDTHH:MM:SS` | The file's modified time, in local time. Without it the file gets the device's current time. |

The file is written as `<name>.part` and renamed when complete, so a failed
upload doesn't leave a half-written file under the real name. Answers `200`
with `{"ok":true,"size":<bytes>}`. Create missing folders with
`POST /api/fs/mkdir` first. Errors: `403` for `cmdline.txt`, `config.txt`,
`video.txt` and `wpa_supplicant.conf` in any folder on the SD card and for
anything under its `/firmware`, `409` if the path is a folder, `400` if the
body was shorter than `Content-Length`, `507` if the volume is full.

### POST /api/fs/save?vol=&path= *(header)*

Replaces one of BMA800XL's config files in the SD card's top folder with the
request body: `cmdline.txt`, `config.txt`, `video.txt`,
`wpa_supplicant.conf`, `atari800.cfg`, `bma800xl.cfg` or
`bma800xl-global.cfg` *(since 2.0.0)*; or a profile's file *(since 2.0.0)*:
`/profiles/active.txt`, and `profile.txt`, `bma800xl.cfg` or
`atari800.cfg` in `/profiles/<id>/`. `GET /api/fs/list`
marks these with `"edit": true`. Text only, up to 256 KB. The old version is
kept as `<name>.bak`. Answers `200` with `{"ok":true,"size":<bytes>}`.
Errors: `403` for any other file, `413` if too large, `400` if not text.

### POST /api/fs/delete?vol=&path=

Deletes a file or an empty folder. With `recursive=1` (needs the header) a
folder is deleted together with everything in it. Errors: `404` if not
found, `403` if protected, `409` if a folder isn't empty or something in it
can't be deleted.

### POST /api/fs/mkdir?vol=&path= *(header)*

Creates the folder `path`. Its parent must exist (`404` otherwise). The new
name must be plain ASCII without `/ \ : * ? " < > |` and must not start with
a space or end with a space or dot (`400`). Errors: `409` if something of
that name exists, `403` if protected.

### POST /api/fs/rename?vol=&path=&to= *(header)*

Renames `path` to `to`, a bare name in the same folder, with the same name
rules as mkdir. Changing only the case of a name is allowed. Errors: `404` if
not found, `409` if `to` is taken, `403` if either name is protected.

### POST /api/fs/autostart?vol=&path=&save=

Starts the file on the Atari, as *Run Atari Program* in the menu does: a
disk image is put in D1: and booted, a program or BASIC file is loaded and
run, a cartridge is inserted and the Atari restarted, a tape is loaded. The
accepted extensions are in `caps.run` (`400` for others). With `save=1`
*(since 1.9.0)* atari800.cfg is saved afterwards, as *Save Configuration*
in the menu, so a cartridge is still in after a reboot. Queued: `202`; a
file atari800 can't use is only reported in the log. Errors: `404` if not
found.

### POST /api/reset

Cold starts the Atari, as switching it off and on; BMA800XL itself keeps
running. Queued: `202`.

### POST /api/screen-capture *(header, since 1.6.0)*

Saves the Atari's picture as a PNG in `/screencaptures/` on the SD card, as
**F10** does. Unlike the queued calls, this one waits for the file (up to 5
seconds) and answers `200` with its name as plain text, for example
`000001-atari.png`. Errors: `409` while another screen capture is being
taken, `500` if it could not be saved (the log says why), `504` if the
emulator didn't take it in time.

### POST /api/drive/attach?unit=&vol=&path= *(header, since 1.9.0)*

Inserts the disk image in drive `unit` (1 to 8), without a reset or
autostart, as atari800's Disk menu does. Use it to change disks while a
program is running. A disk already in that drive is ejected first, and a
drive that is off is switched on. The emulator decides whether it can use
the file: check `drives` in `GET /api/status` afterwards; on failure the
drive has no disk and the log says why. Queued: `202`. Errors: `400` for a
bad `unit`, `404` if the file doesn't exist, `503` if four media requests are
already waiting (wait and try again).

### POST /api/drive/detach?unit= *(header, since 1.9.0)*

Ejects the disk in drive `unit` (1 to 8). The drive stays on, now
`empty`. Does nothing if the drive is empty or off. Queued: `202`. Errors:
`400` for a bad `unit`, `503` as for attach.

### POST /api/drive/off?unit= *(header, since 1.9.0)*

Switches drive `unit` (1 to 8) off, as atari800's Disk menu does: the Atari
no longer gets an answer from it, as if it were unplugged. A disk in it is
ejected. Inserting a disk switches the drive on again. Queued: `202`.
Errors: `400` for a bad `unit`, `503` as for attach.

Media requests run in the order they were sent, so an eject followed by an
insert is safe to send back to back.

### POST /api/cart/detach?save= *(header, since 1.9.0)*

Removes the cartridge, as atari800's Cartridge menu does. That restarts the
Atari unless `CARTRIDGE_AUTOREBOOT` is off in `atari800.cfg`. With `save=1`
atari800.cfg is saved afterwards, so the cartridge stays out after a
reboot. To insert a
cartridge, use `POST /api/fs/autostart`. Queued: `202`. Errors: `503` as for
attach.

### POST /api/tape/attach?vol=&path= *(header, since 1.9.0)*

Inserts the tape image in the cassette recorder, without loading it, as
atari800's Tape menu does. `POST /api/fs/autostart` loads and runs one
instead. Check `cassette` in `GET /api/status` afterwards. Queued: `202`.
Errors: `404` if the file doesn't exist, `503` as for attach.

### POST /api/tape/detach *(header, since 1.9.0)*

Ejects the tape. Queued: `202`. Errors: `503` as for attach.

### POST /api/hard-disk/set?interface=&vol=&path= *(header, since 1.9.0)*

Sets the hard disk, as the menu's Hard Disk page does: `interface` is `off`,
`mio` or `bb`, and `vol` and `path` the disk image for it. Leave the path
out to keep the interface's own image. It is saved and used after a reboot
(`POST /api/reboot`); `hard_disk` in `GET /api/status` shows it with
`reboot_needed`. Queued: `202`. Errors: `400` for another `interface`,
`404` if the file doesn't exist, `503` as for attach.

### GET /api/profiles *(since 2.0.0)*

```json
{
  "running": "ntsc",
  "message": "",
  "profiles": [
    {"id": "main", "name": "Main",
     "files": {"settings": "/bma800xl.cfg", "atari800": "/atari800.cfg"},
     "summary": {"ram_kb": 64, "machine": "800XL", "tv": "PAL", "resolution": "1920x1080",
                 "os": "Automatic", "basic": "Off", "cartridge": "",
                 "hard_disk": "ICD MIO", "hard_disk_image": "mio.img", "disk_set": "games.set",
                 "disks": ["dos25.atr", "games1.atr", "", "", "", "", "", ""],
                 "autostart": "", "ports": "", "keyboard": "UK", "picture": "CRT"}},
    {"id": "ntsc", "name": "NTSC Games",
     "files": {"profile": "/profiles/ntsc/profile.txt", "settings": "/profiles/ntsc/bma800xl.cfg",
               "atari800": "/profiles/ntsc/atari800.cfg"},
     "summary": {"...": "as above"}}
  ]
}
```

`running` is the running profile's `id`. `message` is `""`, or a problem
found at boot with `/profiles/active.txt` (as the menu shows it). Main
comes first. `files` are the profile's files on the SD card, for
`/api/fs/download` and `/api/fs/save`; Main has no `profile`. `summary` is
what the menu's summary page shows, as text: `""` when there is nothing to
show. `disks` are the disk set's images for D1: to D8:. `resolution` is the size the profile's video mode was saved with, or
`""` if it has none.

### POST /api/profiles/switch?id= *(header, since 2.0.0)*

Makes the profile the one that starts, and reboots into it. Queued: `202`.
Errors: `400` without `id`, `404` for an unknown profile, `409` if it is
already running.

### POST /api/profiles/rename?id=&name= *(header, since 2.0.0)*

Renames a profile; its folder stays the same. `name` is up to 32 characters
of plain ASCII. Answers `200`. Errors: `400` without `id`, or for a missing,
too long or non-ASCII name; `403` for Main; `404` for an unknown profile.

### POST /api/profiles/delete?id= *(header, since 2.0.0)*

Deletes a profile's folder and everything in it. Answers `200`. Errors:
`400` without `id`, `403` for Main, `404` for an unknown profile, `409` for
the running profile, `500` if it couldn't be deleted.

### POST /api/reboot, POST /api/shutdown *(header)*

Writes out any changed disk images, then restarts BMA800XL or powers off the
Pi. Queued: `202`. After a shutdown the device stops answering.

### POST /api/webui/disable

Stops the web UI until BMA800XL next boots. Answers `200`, then the device
stops listening.

## For BMA800XL developers

- `WEBUI_API_VERSION` in [src/webui/webui.cpp](../src/webui/webui.cpp) is the
  number status reports. Raise it only for a breaking change (see
  [Versioning](#versioning)), and list the change in the CHANGELOG.
- Update this page in the same change as any endpoint, parameter or field,
  and mark additions with the release they arrive in.
- [src/webui/assets/js/api.js](../src/webui/assets/js/api.js) is the
  reference client and `tools/webui_dev_server.py` mocks every endpoint.
  Keep both in step with this page.
- `tools/webui_api.py <address>` is a menu for trying the API from a PC:
  status, media, autostart, reset and screen capture.
