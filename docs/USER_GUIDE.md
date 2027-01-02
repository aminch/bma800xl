# BMA800XL User Guide

- [BMA800XL User Guide](#bma800xl-user-guide)
  - [The SD card](#the-sd-card)
  - [USB sticks](#usb-sticks)
  - [The menu](#the-menu)
  - [Keyboard](#keyboard)
  - [Joysticks](#joysticks)
  - [PAL and NTSC](#pal-and-ntsc)
  - [Networking and the web UI](#networking-and-the-web-ui)
    - [Calling BBSes (R: device)](#calling-bbses-r-device)
    - [FujiNet networking (N1:)](#fujinet-networking-n1)
  - [Options](#options)
  - [ROMs](#roms)
  - [Hard disk](#hard-disk)
  - [Logging](#logging)
  - [Troubleshooting](#troubleshooting)

## The SD card

| File or folder   | What it is                                                 |
|------------------|------------------------------------------------------------|
| `kernel8-32.img`, `kernel7.img`, `kernel.img`, `kernel8-rpi4.img`, `kernel_2712.img` | The emulator for the Pi 3 and Zero 2 W, the Pi 2, the Pi Zero and Zero W, the Pi 4 and Pi 400, and the Pi 5, 500 and 500+ |
| `bootcode.bin`, `start.elf`, `fixup.dat`, `start4.elf`, `fixup4.dat`, `armstub8-rpi4.bin`, `*.dtb`, `overlays/` | Raspberry Pi firmware |
| `config.txt`     | Raspberry Pi settings                                      |
| `video.txt`      | The video mode, written by the menu's *Video*, *Mode*; `config.txt` includes it |
| `cmdline.txt`    | Emulator options (see below)                               |
| `bma800xl.cfg`   | BMA800XL's per profile settings, written by the BMA800XL menu |
| `bma800xl-global.cfg` | BMA800XL's global settings, written by the BMA800XL menu |
| `atari800.cfg`   | atari800's settings, written by *Save Configuration* in atari800's menu |
| `profiles/`      | Your profiles, if you make any (see [PROFILES.md](PROFILES.md)) |
| `ROM/`           | Optional real Atari ROM images                             |
| `disks/`, `programs/`, `carts/`, `tapes/`, `states/` | Suggested places for your files |

The card must be FAT32. BMA800XL writes to it when you save the
configuration, save state, or write to a disk image from the Atari. Open
files are flushed to the card every second, so it is safe to switch off at
any time, except in the second after something was written.

## USB sticks

Disks, programs, cartridges and tapes can also be loaded from USB sticks
(FAT32 or FAT16, up to three). While one is plugged in, the file browser
has a **[Drives]** entry at the top, for a page listing **[SD:]** and the
sticks, **[USB:]**, **[USB2:]** and **[USB3:]**; choose one to go to that
drive.
The first stick plugged in is USB:, the next USB2:, and so on. Pulling a stick out ejects any disk
or tape loaded from it. Wait a second after the Atari last wrote to a disk
on a stick before pulling it out.

## The menu

Press **F1** (or **L** by default on a gamepad, **Home**, or **Select+Start**
together) for the BMA800XL menu. It shows the machine and display, the network
status, and BMA800XL's own settings:

| Item | What it does |
|------|--------------|
| About BMA800XL, Licence | Version and credits; licence terms |
| Network | Ethernet or Wi-Fi, **Scan for Wi-Fi Networks**, the Wi-Fi network, password and country (written to `wpa_supplicant.conf`), the web UI and its PIN, the time zone |
| Profiles | Saved setups to switch between, with the running one's name (see [PROFILES.md](PROFILES.md)) |
| Emulator Menu (atari800) | atari800's own menu (see below) |
| Controllers | Which gamepad is which joystick, the keypad and arrow keys as joystick 1, GPIO joysticks, the keyboard layout, and a **Joystick Test** that shows live what the Atari sees on each joystick port |
| Video | The mode: PAL or NTSC, at 720p or 1080p (see PAL and NTSC); locking frames to the display, the border, the CRT shader and its curvature, smooth scaling |
| Sound | HDMI or headphones, the sound buffer |
| Hard Disk | An ICD MIO or CSS Black Box hard disk interface *(reboot)*, its ROM and disk image (see Hard disk) |
| Disk Set at Boot | A disk set whose disks go in the drives at power-on. Save the set first with *Save Disk Set* in *Emulator Menu → Disk Management* (Alt+D) |
| Logging | Where the log goes: Off, UART (serial port) or File (`bma800xl.log` and serial port); changes at once (see Logging) |
| Reboot, Shut Down | Shut Down also from a keyboard's power key: Fn+F10 on a Pi 400, which switches off; Fn+F10 starts it again |

Settings are saved as soon as you change them: global settings to
`bma800xl-global.cfg`, per profile settings to the running profile's
`bma800xl.cfg` (see [PROFILES.md](PROFILES.md)). Most take
effect at once; those marked *(reboot)*, and the network settings, need a
reboot, which the menu offers when you leave it.

**Emulator Menu** opens atari800's menu, which has everything about the
Atari: loading disks, programs, cartridges and tapes, choosing the machine
(System Settings), sound, display colours, save states and so on. The Alt
shortcuts (Alt+D for disks, Alt+R to run a program, and so on) go straight
to it. **Esc** goes back to the Atari. Settings changed there last until you
switch off; use *Save Configuration* to keep them in `atari800.cfg`.

In the file browser, use the arrow keys or D-pad, **Return**/**A** to choose,
**Esc**/**B** to go back. **[..]** (or **Backspace**) goes up a folder.
Typing a letter jumps to files starting with it.

## Keyboard

The keys follow atari800's usual layout:

| Key                    | Atari                                         |
|------------------------|-----------------------------------------------|
| F1                     | BMA800XL menu (atari800's is one item away)   |
| F2                     | Option                                        |
| F3                     | Select                                        |
| F4                     | Start                                         |
| F5                     | Reset (warm start)                            |
| Shift+F5               | Power off and on (cold start)                 |
| F6                     | Help                                          |
| F7, Pause/Break        | Break                                         |
| F10                    | Take a screen capture                         |
| F11                    | On-screen keyboard (pick a key with the arrows) |
| F12                    | Turbo (run as fast as possible) on/off        |
| Left Windows key  (all layouts)   | Atari key (inverse video) |
| ` (backtick) (US/UK) layout | Atari key (inverse video) |
| Caps Lock              | Caps                                          |
| Home                   | Clear                                         |
| Insert, Delete         | Insert/delete character (with Shift: line)    |
| Page Up / Page Down    | Shift+F1 / Shift+F2 (1200XL function keys)    |
| Arrow keys             | Cursor keys (the Atari's Ctrl+arrows)         |
| Alt+R                  | Run Atari program                             |
| Alt+D                  | Disk management                               |
| Alt+C                  | Cartridge management                          |
| Alt+T                  | Tape management                               |
| Alt+Y                  | System settings                               |
| Alt+O                  | Sound settings                                |
| Alt+S / Alt+L          | Save state / load state                       |
| Alt+J                  | Controller configuration                      |
| Alt+A                  | About                                         |

Press **F10** during emulation to save a PNG screen capture in `screencaptures/`
on the SD card. Names start with a shared sequence number, followed by the
mounted cartridge or D1 disk name, for example `000001-ballblazer.png`.
If neither is mounted, the label is `atari`. After a reboot, numbering
continues after the highest existing number in the new format. A brief
on-screen message shows the saved filename or reports a failure. The PNG
shows the Atari picture without the confirmation, scaling or CRT effects.

Characters are typed as they appear on the PC keyboard, so Shift+2 gives `@`
on a US keyboard. The layout is chosen in the menu's *Controllers*, or with
`keyboard=uk` (UK), `keyboard=de` (German) or `keyboard=no` (Norwegian) in
`cmdline.txt`. On a Norwegian keyboard AltGr (right Alt) types
`@ $ { [ ] } \`, and `^` types at once. On a German keyboard AltGr types
`@ { [ ] } \ |`, Y and Z are where they are printed, and `^` types at
once. Characters the Atari has no key for, such as `å ø æ ä ö ü ß £`, can
only be typed in the menus (Wi-Fi network names and passwords, file names).

To boot a game with BASIC switched off, hold **F2** (Option) while it starts,
or turn BASIC off in *System Settings*. Note: on the
Pi 2 and later the keyboard and gamepads work a few seconds after the
picture appears so you will need to use the system setting.

## Joysticks

Each of the Atari's joystick ports takes input from:

| Atari port | Inputs                                                     |
|------------|------------------------------------------------------------|
| 1          | The first gamepad used, GPIO joystick 1, numeric keypad, arrow keys if enabled |
| 2          | The second gamepad used, GPIO joystick 2                   |
| 3, 4       | The third and fourth gamepads used (for the 400/800, or MultiJoy) |

Gamepads get a joystick port the first time a button or direction is
pressed, in that order. Some USB devices also show up as a gamepad that
never sends anything (the 8BitDo Retro Keyboard's receiver does), and this
way they don't take a port. The log says which gamepad became which
joystick. To fix the assignment instead, choose a gamepad for each joystick
under *Controllers → Joystick 1–4 → Device*. Connected devices are listed
by name, with their USB slot number to distinguish identical devices.
Automatic also shows the assigned device's name. Fixed assignments still
refer to USB slots, not saved device identities. *Joystick Test* shows what
each port receives.

**USB mouse as a trackball**: open *Controller configuration* with Alt+J,
choose *Mouse device: Trak-ball*, and select the mouse port and speed
(1-9). The program must support native CX22 trackball input on that port;
a joystick-only program needs *Mouse device: Joystick* instead. The left
mouse button is fire.

*Missile Command* also needs **Ctrl+T** at its title screen to switch the
game itself from joystick to trackball control, before pressing Start.

*Save Configuration* keeps the mouse device, port and speed. While a mouse
device is on, a joystick in the same port may not work, even with no mouse
connected. Save it in a profile of its own (see [PROFILES.md](PROFILES.md))
to keep it out of your other games.

**Numeric keypad**: 8/2/4/6 and 7/9/1/3 for diagonals, 0 or 5 to fire. On by
default; `keypad_joystick=0` turns it off.

**Arrow keys**: with `arrow_joystick=1` the arrow keys are joystick 1 and
right Ctrl or right Alt fires (only right Ctrl with a German or Norwegian
layout, where right Alt is AltGr). Useful on keyboards without a numeric
keypad. The arrows then no longer move the Atari's cursor.

**Gamepads**: in a game, the D-pad or left stick is the joystick. The default
buttons are:

| Button          | Atari                     |
|-----------------|---------------------------|
| A               | Fire                      |
| B               | Space                     |
| Y               | Return                    |
| X               | Option                    |
| L               | Menu                      |
| R               | Second paddle's fire (paddle mode only) |
| Select          | Select                    |
| Start           | Start                     |
| Home, or Select+Start | Menu                |

In the menu, the D-pad moves, **A** chooses, and **B** or **Start** goes
back.

**F1 → Controllers → Joystick 1–4** also has these per-port settings:

| Setting | Choices |
|---------|---------|
| Type | Joystick (default) or Paddles |
| Direction Source | Automatic (default, axes + D-pad), Axes Only, D-pad / Hat Only |
| Axes | Automatic (device profile), 0 & 1, 1 & 2, 2 & 3, or 3 & 4 |
| Dead Zone | 0–95%, in 5% steps; default 50% of the travel from centre |
| Diagonal Zone | Original (default), None, Narrow or Wide |

Automatic direction input combines axes and D-pad/hat, preserving the original
input. Axis numbers start at 0; the M30's automatic pair is 3 & 4.
Unavailable axis pairs
are marked; they produce no axis input until a suitable controller is connected.
Some controllers, including the M30, report their D-pad as axes: use Automatic
or Axes Only for those devices.
Dead zone and diagonal shaping affect axes only, not D-pad/hat buttons.
Narrow and Wide use 30- and 45-degree diagonal sectors; None selects one
cardinal direction (horizontal at an exact tie). Menu navigation and
keyboard/GPIO joysticks are unaffected. 

**Paddles**: set *Type* to *Paddles* for paddle games (Super Breakout,
Kaboom!). The port's two paddles follow the first and second axis of
*Paddle Axes*, so a USB paddle adapter or a gamepad stick works; the axis's
full travel is the paddle's full turn. *Fire* is the first paddle's button
and *Second Paddle Fire* (under *Button Mapping*) the second's. In paddle
mode press a button to claim an automatic port. *Joystick Test* shows the
paddle positions (1–228). Paddles work on joysticks 1–2, and on 3–4 with
the Atari 400/800.

**Joy2B+ games (USB gamepads only)**: some games are written or patched for
Joy2B+, a joystick with a second and third fire button. A USB gamepad can
assign the extra fire buttons and then act as a Joy2B+.

**Note:** real Joy2B+ joysticks are **NOT SUPPORTED**.

Leave *Type* on *Joystick*, and under *Button Mapping* give two buttons the
actions *Joy2B+ Fire 2* and *Joy2B+ Fire 3*. For example, A = *Fire*,
B = *Joy2B+ Fire 2* and X = *Joy2B+ Fire 3*; B and X then no longer give
Space and Option. *Joystick Test* shows the two buttons as F2 and F3; if B is
one of them, leave the test with Esc or Start.

Neither action is mapped by default. Remove them for paddle games, as they
change the port's paddle positions. They don't work on the Atari 5200, or on
a port where a mouse is set up as paddles or a similar device.

To remap buttons, open **F1 → Controllers → Joystick 1–4 → Button
Mapping**, select *Select to Start Button Detection...*, then press and release
the actual button. Alternatively select its entry in the list. Choose
*Action*, *Atari Key*, *Keyboard Key* or *None*. Actions include fire,
reset, turbo, the on-screen keyboard, media menus and save/load state.
Esc or Home cancels gamepad-button capture. B and Start can be assigned.
*Keyboard Key* waits for a USB keyboard key. Esc, gamepad B or Start
cancels. *Escape Key* assigns Escape instead. Keyboard bindings use the
selected layout and keyboard-joystick settings. *Restore Defaults* clears
that port's overrides and uses the connected controller's default profile.

Mappings are saved immediately in `bma800xl.cfg`, not in individual game
profiles. They follow the Atari port when a different gamepad is assigned.
Without overrides, buttons use the device's profile or the common defaults
for an unrecognised controller.
Controller lists and button labels update automatically when gamepads are
connected or disconnected.
Menu navigation, Home and Select+Start stay fixed regardless of mappings.
L defaults to *Open Menu* and can be reassigned. B or Start goes back or
closes the menu.
Shoulders, triggers and stick clicks are independent where Circle exposes
them. Older saved L/R mappings initially apply to both the shoulder and
trigger, retaining their previous behaviour until changed.

Generic controllers without a button-label profile show USB button numbers;
use press-to-configure to identify the physical button.

Most USB gamepads work, including Xbox and PlayStation pads and 8BitDo
controllers. Pads Circle doesn't know report their buttons in their own
order; BMA800XL then assumes buttons 1-4 are the face buttons, 9 is Select
and 10 is Start, which suits most simple USB pads.

**Real Atari joysticks on the GPIO header**: set `gpio_joysticks=1` in
`cmdline.txt`. The wiring is the same as BMC64's GPIO Config 1, so existing
[BMC64 joystick adapters](https://github.com/aminch/bmc-joy-pcb) work. Each line is connected to ground when active.
In the menus, either joystick moves the cursor and fire selects an item.

| Joystick | Up     | Down   | Left   | Right  | Fire   |
|----------|--------|--------|--------|--------|--------|
| Port 1   | GPIO17 | GPIO18 | GPIO27 | GPIO22 | GPIO23 |
| Port 2   | GPIO5  | GPIO6  | GPIO12 | GPIO13 | GPIO19 |

Atari joystick connector (DB9): pin 1 up, 2 down, 3 left, 4 right, 6 fire,
8 ground.

**Warning:** DO NOT connect joysticks modified for Joy2B+ to the GPIO pins (usually via an adapter) that has
5 V on pin 7. The joystick passes the 5 V on to pins 5 and 9 through
resistors, and if the adapter connects those to the GPIO header it can **damage
the Pi**, whose GPIO pins are 3.3 V only. The extra buttons are NOT SUPPORTED on GPIO
 connected joysticks anyway, only standard joysticks are. 

## PAL and NTSC

BMA800XL emulates a PAL Atari unless told otherwise, with the display at
50 Hz to match. When the display's refresh rate is within 2% of the Atari's,
each Atari frame is shown on exactly one display refresh, which makes
scrolling perfectly smooth.

To change it, choose **Video**, then **Mode** in the BMA800XL menu and pick PAL (50 Hz)
or NTSC (60 Hz), at 720p or 1080p. The Atari restarts at once in the new
system, the choice is saved (`tv` in `bma800xl.cfg`), and the display's mode
is written to `video.txt`:

- **Pi 4, Pi 400, Pi 5**: the display switches at once, to the Atari's
  exact rate. On the Pi 4 a change between 720p and 1080p takes a reboot.
- **Pi Zero, 2 and 3**: the display changes at the next boot. The menu
  asks to reboot now; after *Later*, *Mode* shows the new mode marked
  *(reboot)* until then.

On the Pi Zero, 2, 3 and Pi 4 B, *Mode* also offers PAL
Composite and NTSC Composite, for composite video with HDMI unplugged, and they
take a reboot.

If the display and the Atari still don't match (a display without a 50 or
60 Hz mode, or the Pi 5 with `video_driver=hvs` or `firmware`, where the
display picks its own mode), the emulator runs at the right speed but frames
can't be locked to the display, so scrolling isn't as smooth.

A `config.txt` from an older release sets the mode itself, and *Mode*
shows *Legacy*. Choosing it warns first, then moves the mode to `video.txt`:
the old video lines in `config.txt` are commented out, `include video.txt`
is added, and the old file is kept as `config.txt.bak`. Once *Mode* has been used, its choice wins
over `tv` in `cmdline.txt`. (atari800's *System Settings* has no video system
item in BMA800XL.)

## Networking and the web UI

BMA800XL can join your network over Ethernet or Wi-Fi and serve a web page
for managing the SD card from any browser on the same network, so files can
be copied to and from the Pi without taking the card out. It is the web UI
from BMC64.

Turn it on in the menu's *Network*. For Ethernet, set *Network* to Ethernet
and reboot. For Wi-Fi, choose *Scan for Wi-Fi Networks*: the first time,
it offers to switch Wi-Fi on and reboot; after that it lists the networks
it can hear, strongest first. Pick yours: it fills in *Wi-Fi Network*, and
if the network needs a password, *Wi-Fi Password* is next. Then reboot.
Set *Wi-Fi Country* to your two letter country code too; it decides which
channels are allowed. A hidden network can be typed in under *Wi-Fi
Network* instead. Or, in `cmdline.txt` (on the same single line as the other options):

- Ethernet: `network=ethernet`
- Wi-Fi: `network=wifi`, and copy `wpa_supplicant.conf.example` to
  `wpa_supplicant.conf` in the root of the card with your network's name,
  password and country.

Wi-Fi needs the files in the `firmware` folder, which `build_sdcard.sh` puts
there.

Once the Pi has an address, it is shown at the bottom of the screen for a
few seconds (`WEB UI: HTTP://192.168.1.50/`) and written to the log.
Open that address in a browser.

The web UI has:

- **Dashboard**: the Pi's model, address, uptime, temperature, power and
  throttling warnings and free space on the card. Buttons to **Hard Reset**
  the Atari (power it off and on), **Reboot** BMA800XL, **Shut Down** (the
  Pi halts; switch it off, then on again to restart; a Pi 400 switches
  itself off, and its power key starts it again), and **Disable Web UI**
  until the next reboot. **Take Screen Capture** saves the Atari picture
  to the SD card and shows the filename when it is saved. **Media** shows
  what is in drives D1: to D8:, the cartridge slot, the cassette recorder
  and the hard disk: **Eject** takes a disk, cartridge or tape out (taking
  the cartridge out restarts the Atari; **Remove and save** keeps it out
  after a reboot), **Off** switches an empty drive
  off, and **Remove** turns the hard disk off after a reboot.
- **Files**: browse the SD card and USB sticks (a button for each drive,
  while a stick is plugged in; reload the page after plugging one in);
  upload (or drag and drop) files into a folder, download, rename, delete,
  and create folders. Clicking a disk
  image, program, cartridge or tape **starts it** on the Atari, the same as
  *Run Atari Program*. A cartridge asks first: **Restart**, or **Save and
  restart** to keep it in after a reboot (this saves `atari800.cfg`).
  **Actions** on a disk image also has **Insert in D1:** and **Insert in
  drive…**, and on a tape **Insert in C:**: these put it in without
  starting it. On a `.img` file, **Use as MIO hard disk** and **Use as
  Black Box hard disk** set it as the hard disk after a reboot (see Hard
  disk). `cmdline.txt`, `config.txt`, `video.txt`,
  `bma800xl.cfg`, `bma800xl-global.cfg`, `atari800.cfg`, `wpa_supplicant.conf`
  and the profiles' files in `profiles` can be **edited** in the browser; changes take
  effect after a reboot, and the previous version is kept as `.bak`.
- **Screen Captures**: use the list and grid icons to switch views. Your
  browser remembers the chosen view. In **List**, click **Name** or
  **Modified**; in **Gallery** or on a phone,
  use **Sort by**. Filenames sort Z–A by default. **Gallery** shows 10
  screen captures per page, with page controls below the images.
  Select a filename in **List** or a thumbnail in **Gallery** to open a
  full-size preview. Click outside it or choose **Close** to dismiss it.
  Use **Actions** in **List** or the buttons in
  **Gallery** to download or delete a screen capture.
  Captures made without a set clock may have no date; sorting by filename
  uses the capture sequence instead.
- **Profiles**: a card for Main and each profile, with what it sets up.
  **Switch to** reboots into a profile; ✎ edits its files; ⋯ renames or
  deletes it. New profiles are made in the BMA800XL menu (see
  [PROFILES.md](PROFILES.md)).
- **Update**: the installed version and the latest releases on GitHub.
  Drop a downloaded release zip on it to install it on the next boot; see
  [The BMA800XL Updater](UPDATER.md).

Uploads can't overwrite `cmdline.txt`, `config.txt`, `video.txt` or `wpa_supplicant.conf`
(edit them instead), or anything in `firmware`. Everything else, including
the kernels, can be replaced, so a new build of BMA800XL can be
uploaded and started with **Reboot**. A mistake in `cmdline.txt` or
`config.txt` can stop the Pi starting, and then needs the card in a computer
(the `.bak` copy makes that easy).

The web UI is open to anyone on your network. To protect it with a PIN, set
`webui_pin=1234` in `cmdline.txt`; the browser then asks for a user name
(anything) and the PIN. To network without the web UI, set `webui=0`.

Other programs can use the web UI's HTTP API too: see [API.md](API.md).

The network also sets the Pi's clock, so files saved on the card get the
right date and time. Set `timezone` to your offset from UTC in minutes, for
example `timezone=600` for UTC+10.

The Network menu shows the current local time in 24-hour format. Until
the clock is set it shows *Not set*, with the retry time after a failed
attempt. Choose *Sync Time Now* to try again without rebooting. If the time
is already set, it stays visible with *syncing...* beside it during the update.

### Calling BBSes (R: device)

With the network on, the Atari can call telnet BBSes through an emulated
850 interface and modem: see [Calling BBSes](NETWORKING.md).

### FujiNet networking (N1:)

Connect the Pi in *BMA800XL Menu → Network*. In *Emulator Menu → Emulator
Settings*, enable the SIO patch and the FujiNet N1: network device, then
choose *Save Configuration*. N1: is off by default and independent of the
850 modem and the web UI.

Boot the app's disk normally (BASIC off for XL Browser). In XL Chat,
choose an IRC server from the network list.
In XL Term choose an `N:TELNET://` phone-book entry; in XL Browser press
Ctrl+L and enter a web address. The Pi makes the connection itself; no PC,
FujiNet hardware or Atari handler disk is needed. See [Networking](NETWORKING.md)
for HTTPS setup. This emulates the network device through the OS SIO routine,
not FujiNet disk drives or a complete SIO peripheral.

## Options

`cmdline.txt` is a single line of `name=value` options separated by spaces.
The BMA800XL menu saves the options it changes, one `name=value` per line:
`network`, `webui`, `webui_pin`, `timezone`, `enable_logging`,
`serial_monitor`, `video_driver`, `crt_gpu`, `crt_gpu_test`, `audio_out`
and `audio_buffer_ms` to `bma800xl-global.cfg`, the rest to
`bma800xl.cfg`. Those win over `cmdline.txt`. All three files can be edited
from the web UI.

| Option              | Values                       | Default  | What it does |
|---------------------|------------------------------|----------|--------------|
| `machine`           | `800`, `1200xl`, `xl`, `130xe`, `320xe`, `xegs`, `5200` | from `atari800.cfg` | Machine to emulate (overrides the saved setting) |
| `tv`                | `pal`, `ntsc`                | from `atari800.cfg` | Video system (overrides atari800's saved setting); the Video menu's *Mode* saves it |
| `basic`             | `on`, `off`                  | from `atari800.cfg` | Built in BASIC (overrides the saved setting) |
| `autostart`         | path, e.g. `/disks/game.atr` | none     | Disk, program, cartridge or tape to start at boot |
| `border`            | `none`, `normal`, `full`     | `normal` | How much of the border to show |
| `aspect`            | number                       | `1.0`    | Multiplies the width of the picture |
| `scale`             | 0.1 to 1.0                   | `1.0`    | Height of the picture as a fraction of the screen |
| `smooth`            | `0`, `1`                     | `0`      | Bilinear filtering instead of sharp pixels |
| `crt_shader`        | `0`, `1`                     | `0`      | CRT look (scanlines) from BMC64 |
| `crt_curvature`     | `0`, `1`                     | `0`      | With `crt_shader`, a curved screen |
| `crt_gpu`           | `0`, `1`                     | `1`      | Pi 4 only: the 3D GPU draws the smooth and CRT pictures; `0` has the ARM draw them (see [PI4.md](PI4.md)) |
| `vsync`             | `auto`, `on`, `off`          | `auto`   | Lock frames to the display (see PAL and NTSC) |
| `resolution`        | `auto`, `1920x1080`, `1280x720`, `composite` | `auto` | The display's resolution, which the Video menu's *Mode* saves; switching profile puts it in `video.txt`. On the Pi 5 with `video_driver=kms` it sets the size, `auto` keeping the one the firmware chose (the Pi 5's firmware ignores `hdmi_mode`) |
| `video_driver`      | `kms`, `hvs`, `firmware`     | `kms`      | Pi 4 only: `kms` runs the display at the Atari's exact frame rate; `hvs` leaves the mode set in `video.txt`; `firmware` uses the firmware's framebuffer, if the others give trouble (see [PI4.md](PI4.md)) |
| `pbi`               | `mio`, `bb`                  | none     | Hard disk interface: ICD MIO or CSS Black Box (see Hard disk) |
| `disk_set`          | path, e.g. `/sets/game.set`  | none     | Disk set to mount at boot. The menu *Disk Set at Boot* saves it |
| `audio_out`         | `auto`, `hdmi`, `headphones` | `auto`   | Where the sound goes (`auto`: HDMI, or the headphone jack if the display takes no sound) |
| `volume`            | 0 to 100                     | `100`    | Sound volume |
| `audio_buffer_ms`   | 10 or more                   | `40`     | Sound buffer; raise it if the sound breaks up. At least 32 on the Pi 4 and 40 on the Pi 5: shorter ones play at that |
| `keyboard`          | `us`, `uk`, `de`, `no`       | `us`     | PC keyboard layout |
| `joy1_pad` ... `joy4_pad` | `0` automatic, `1`-`4` a gamepad, `-1` none | `0` | Gamepad for each Atari joystick port |
| `joy1_mode` ... `joy4_mode` | `joystick`, `paddles` | `joystick` | Joystick or a pair of paddles on each Atari joystick port |
| `joy1_input` ... `joy4_input` | `source,axis,deadzone,diagonals` | `1,-1,50,0` | Source: 1 auto (0 also combines both), 2 axes, 3 D-pad. Axis: zero-based first axis, -1 device default. Dead zone: 0–95%. Diagonals: 0 original, 1 none, 2 narrow, 3 wide. |
| `keypad_joystick`   | `0`, `1`                     | `1`      | Numeric keypad as joystick 1 |
| `arrow_joystick`    | `0`, `1`                     | `0`      | Arrow keys as joystick 1 |
| `gpio_joysticks`    | `0`, `1`                     | `0`      | Real joysticks on the GPIO header |
| `enable_logging`    | `off`, `uart`, `file`        | `off`    | Where the log goes (see Logging) |
| `serial_monitor`    | `0`, `1`                     | `0`      | Allow atari800's monitor over the serial port (GPIO14/15, 115200 baud); needs `enable_logging=uart` or `file` |
| `network`           | `off`, `ethernet`, `wifi`    | `off`    | Networking (see Networking and the web UI) |
| `webui`             | `0`, `1`                     | `1`      | Web UI when networking is on |
| `webui_pin`         | digits                       | none     | PIN for the web UI |
| `timezone`          | minutes east of UTC          | `0`      | Time zone for the network clock |
| `usbpowerdelay`     | milliseconds                 | Circle's | Circle: wait for USB devices to power up (by default 300 ms, 510 ms behind a hub) |
| `fast`              | `true`, `false`              | `true` in the supplied `cmdline.txt` | Circle: run the ARM at its full clock speed (the firmware still slows it down if the chip gets too hot); without it the ARM runs at its lowest clock. Only read from `cmdline.txt` |


## ROMs

atari800 includes Altirra OS and Altirra BASIC, free replacements for the
Atari's ROMs, so BMA800XL works without any ROM files. They are very
compatible, but a few programs need the original ROMs.

To use real ROMs, copy the images into the `ROM` folder (or the root of the
card) and start BMA800XL. atari800 recognises them by their contents, not
their names, and picks them up the first time it starts without an
`atari800.cfg`; if you already have one, delete it or use *System Settings*
in the menu to choose the ROMs, then *Save Configuration*.

## Hard disk

BMA800XL can emulate an ICD MIO or a CSS Black Box, which connect a SCSI
hard disk to the Atari, for SpartaDOS X. You need the interface's ROM and
a SpartaDOS X cartridge image; neither is included.

1. Copy the ROM to the `ROM` folder. For the disk, use an empty image file
   of the size you want (e.g. 16 MB), in `disks/`.
2. In *BMA800XL Menu → Hard Disk*, choose the *Interface*, then the ROM and
   the *Disk Image*, and choose *Reboot Now*. They are saved in
   `atari800.cfg`. The web UI can also do this: *Use as MIO hard disk* or
   *Use as Black Box hard disk* on the image in **Files**.
3. Insert the SpartaDOS X cartridge in atari800's menu and set up the
   drive in the interface's own menu:
   - **MIO**: hold **F3** (Select) and press **F5** (Reset). Set a drive
     to SCSI, ID,LUN 00, start 1, then save the setup.
   - **Black Box**: choose *Black Box Button* in the Hard Disk menu, then
     *Drive Configuration*. Press Return twice on a drive to make it a hard
     disk partition, set its length (at most 65534 sectors, so a 32 MB disk
     needs two partitions), and press **S** to save.
4. Format the drive with `FORMAT` in SpartaDOS X.

The setup is kept on the disk image. The SIO patch works with the hard
disk, and FujiNet N1: and the R: modem keep working. If the hard disk gives
trouble, turn the SIO patch off in *Emulator Menu → Emulator Settings*;
disk images then load at normal speed and N1: is not available.

## Logging

BMA800XL logs what it is doing, which helps when something doesn't work:
the version, the ARM's clock speed, the display and sound set up, gamepads coming and going,
network status, and when the Atari crashes, the crash with the registers
and the disks in use. Choose where it goes with *Logging* in the menu (it
changes at once), or `enable_logging` in `cmdline.txt`:

- **Off** (the default, also when `enable_logging` isn't set): no log.
- **UART**: the serial port, GPIO14 TX and GPIO15 RX at 115200 baud
  (all boards). Needs a USB serial adapter.
- **File**: the serial port, and `bma800xl.log` in the root of the SD
  card. The file starts with what was logged since boot, is written to the
  card every few seconds, and starts again at boot once it is over 1 MB.
  Download it from the web UI's file manager to send with a bug report.
  Writing it costs a little time on each frame, so switch it off once you
  have what you need.

## Troubleshooting

**No picture**: uncomment `hdmi_safe=1` in `config.txt`. If that works, your
display doesn't accept 720p at 50 Hz; try `hdmi_mode=4` (60 Hz) in
`video.txt` (both lines), or choose *NTSC 720p 60Hz* in *Video*, *Mode*.

**No sound over HDMI**: try `hdmi_drive=2` in `config.txt`, or
`audio_out=hdmi` in `cmdline.txt`.

**Sound breaks up**: raise `audio_buffer_ms` in `cmdline.txt`, e.g. to 60.

**Keyboard or gamepad not working**: unplug it and plug it in again; devices
can come and go while the emulator runs. Some keyboards need a longer
`usbpowerdelay`.

**8BitDo M30 2.4G shows up as a Switch Pro controller**: its receiver can
be left in Switch mode, and the buttons are then wrong. With the pad
connected, hold Home (the heart) and D-pad Down for 5 seconds until the
LEDs flash; it switches back to its own mode (*Controllers* then lists it
as 8BitDo M30 2.4G) and keeps it.

**A game crashes or doesn't load**: try the real Atari ROMs (see ROMs), turn
BASIC off (hold F2 while it boots), or choose a different machine in *System
Settings*.
