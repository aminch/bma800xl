# BMA800XL Patches

## Circle

The following patches are applied by `make_all.sh`, in this order, while
preparing the Circle dependency. They carry changes that are not part of the
checked-out upstream revision. `make_all.sh --skip-patches` (and
`build_sdcard.sh --skip-patches`) leave Circle as it is.

Patches are applied to the submodule revisions pinned by circle-stdlib v21
(Circle 51.1.1, tag `Step51.1.1`), the same revisions BMC64 uses.

| Patch | Description |
| --- | --- |
| `circle_bolt_keyboard_patch.diff` | Adds Logitech Bolt keyboard receiver support (from BMC64). |
| `circle_linux_bug_patch.diff` | Turns off `BUG_ON`. Circle's Linux emulation, which VCHIQ uses for the display and sound, asserts with `BUG_ON` that it only runs on core 0; BMA800XL calls it from core 1, where the emulator runs (as BMC64 does with VICE). Without it the Pi halts with `mutex.cpp(9): assertion failed`. From BMC64's `circle_patch.diff`. |
| `circle_sdcard_init_patch.diff` | Asks a starting SD card whether it is ready every 10 ms instead of every 500 ms, for a faster boot. |
| `circle_sysconfig_patch.diff` | Enables multi-core support and the USB FIQ in `sysconfig.h`. From BMC64's `circle_patch.diff`. Also saves the floating point registers on interrupts on the Pi Zero, as Circle already does on the Pi 2 and later with GCC 12 or newer; on its one core, interrupts would otherwise clobber the emulator's (BMC64's Pi Zero build does the same). Turns off `CALIBRATE_DELAY`, which times a delay loop at boot (0.3 s on a Pi 3) that BMA800XL doesn't use. |
| `circle_tcp_receive_window_patch.diff` | Adds `CTCPConnection::SetReceiveWindow()`, which sets the TCP receive window, in segments, for connections opened after it (1 to 44; Circle's default is 10). BMA800XL uses 10 on Ethernet and 44 (64,240 bytes, the largest that fits without window scaling) on Wi-Fi, for faster web UI uploads. From BMC64. |

## atari800

atari800 is changed only when there is no other way. Its patches are plain
diffs against the pinned tag, described in the table below.
`tools/apply_atari800_patches.sh` resets the
`third_party/atari800` submodule and applies them in it, like the Circle
patches; `make_all.sh` and `tools/hostsim/run_tests.sh` run it, and with
`--skip-patches` leave the submodule as it is, so changes made there by hand
are kept. `git -C third_party/atari800 diff` shows what is patched.

| Patch | Description |
| --- | --- |
| `atari800_cfg_write_to.diff` | Adds `CFG_WriteConfigTo(filename)`, which writes the configuration to another file; `CFG_WriteConfig()` calls it with the file the configuration was loaded from. A new profile's `atari800.cfg` is written with it. |
| `atari800_cycle_map_overshoot.diff` | Makes room in ANTIC's cycle maps for the CPU running up to 14 cycles past the end of a scan line: a POKEY timer IRQ taken on the line's last CPU cycle (7) and then one more instruction (up to 8). The maps had room for 8, so the cycle count went wrong and later indexed outside the tables. Bosconian (130XE) crashed the Pi 3 with a data abort in `ANTIC_Frame`. |
| `atari800_fujinet.diff` | Routes patched SIOV requests for `$71`, unit 1, to the port's FujiNet network device. Adds the Emulator Settings checkbox and closes the session on reset or exit. |
| `atari800_sio_framing_error.diff` | A reply from an emulated drive that POKEY receives at a speed the drive doesn't use arrives garbled with a framing error, as on a real Atari. atari800 only checked the speed of command frames, so a loader probing for a faster drive always found one: MyPicoDos 4.05 took the drive for a 1050 Turbo, read the wrong sectors and crashed (CIM at `$174D`). Now its probe fails and it uses XF551 high speed. |
| `atari800_paddles.diff` | Declares `Atari_POT()` for BMA800XL, as for the SDL2 and Dreamcast ports, so USB paddles (gamepad axes) reach the POKEY POT inputs; it was fixed at 228. |
| `atari800_trakball_motion.diff` | CX22 movement retains fractional pulses between frames and clocks each axis evenly across the scanlines. ST and Amiga mouse emulation is unchanged. Based on atari800's `src/input.c`. |
| `atari800_ui_basic_drives.diff` | The file browser's folders have a `[..]` entry (FatFs lists no `..`), and the title names the drive (`SD:/games`). While a USB stick is in, a `[Drives]` entry at the top, and `[..]` at a drive's root, open a page listing `[SD:]`, `[USB:]`, `[USB2:]` and `[USB3:]`. The browsing is in `BMA_File*()` in `src/port/file_selector.c`. `Util_splitpath()` treats a volume root such as `USB:/` as a root, as it does `C:\`. |
| `atari800_ui_basic_utf8.diff` | The menus show UTF-8 text, so Wi-Fi network and file names like "café" no longer come out as "cafC)". Adds a Latin-1 font (U+00A0-U+00FF) in the Atari style, with the accented letters of AltirraOS's international character set; other characters show as `?`, and bytes that aren't valid UTF-8 are taken as Latin-1. Widths, list columns and the line editor count characters, not bytes. |
| `atari800_ui_basic_utf8_typing.diff` | Characters with no Atari key (å, ø, æ on a Norwegian keyboard) can be typed in the menus: `PLATFORM_Keyboard()` returns `UI_BASIC_KEY_CHAR(c)` for them and the line editor inserts them as UTF-8. Needs the patch above. |
| `atari800_ui_video_system.diff` | Hides *Video system* in atari800's *System Settings*: PAL/NTSC is set in the BMA800XL menu's *Video*, *Mode*, which also sets the display's refresh rate. |
