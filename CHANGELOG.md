## 2.2.0

- Halve the boot time: Down to around 5 seconds.
  - Faster SD card start.
  - The Atari's power-on memory test runs at full speed.
  - USB starts after Atari emulator starts to boot.
- Update the emulator core to [Atari800 7.3.3](https://github.com/atari800/atari800/releases/tag/ATARI800_7_3_3).
- Fix the display's refresh rate sometimes being measured slightly wrong.
- Fix **Shut Down** on the Pi 400 not switching it off fully, so the power key couldn't start it again.
- Update the [XL Office](https://xloffice.mycomuapp.com/) Collection to 1.28.
- Rename `XLOffice-Collection.atr` without version number.

## 2.1.0

- Include the [XL Office](https://xloffice.mycomuapp.com/) Collection 1.25 disk by MyComuApp in `disks/xloffice`.
- Include **XL Office Collection** profile that starts it with FujiNet N1: on (see [PROFILES.md](docs/PROFILES.md#xl-office-collection)).
- Include **XL Office Data** sample disk
- **Save Configuration** now also saves the mouse device, port and speed.
- Fix the A button on the 8BitDo M30 not working in the BMA800XL Updater.
  
## 2.0.2

- Add **Joy2B+ Fire 2** and **Joy2B+ Fire 3** USB gamepad button actions, for games that support Joy2B+. #9

## 2.0.1

- Fix the left Windows key not working as the Atari (inverse video) key, so German and Norwegian keyboards have an Atari key. #8

## 2.0.0

- Add **Profiles**: complete, saved setups (machine, ROMs, cartridge, hard disk, controllers and more) that you can switch between.
- Add a **Profiles** page to the Web UI, to display, switch to, rename and delete profiles.
- Split `bma800xl.cfg` into global settings (`bma800xl-global.cfg`) and per profile settings (`bma800xl.cfg`).
- Reverting to a version pre v2.0.0 build will lose the settings moved to `bma800xl-global.cfg` (network, Web UI, time zone and other shared settings), and profiles.
- Add de/German keyboard layout #6

## 1.9.0

- Add **Mode** to the **Video** menu to switch between PAL and NTSC at 720p or 1080p, and PAL or NTSC composite (Pi Zero, 2, 3 and 4 B only).
- The video mode is now kept in `video.txt`, which `config.txt` includes. (see the [User Guide](docs/USER_GUIDE.md#pal-and-ntsc)).
- Remove **Video system** from the emulator's **System Settings**: use **Video**, **Mode** instead.
- Fix the CRT shader not working at 1080p on the Raspberry Pi Zero, 2 and 3 (more GPU memory in `config.txt`).
- Show **Legacy** in video **Mode** if using an old `config.txt`, and add ability to move setting to the `video.txt` file.
- New BMA800XL logo and badge in the web UI.
- Web UI upload progress is now shown in a card in the sidebar.
- Document the web UI's HTTP API in [API.md](docs/API.md).
- Web API `/api/status` now includes `api_version`.
- Add **Disk Set at Boot** to the main OSD menu, to put a saved disk set in the drives at power-on. #5
- Add a **Media** card to the Web UI's dashboard, showing drives, the cartridge slot, the cassette recorder and the hard disk.
- Update action menu in Web UI to allow attaching of disks, carts, hard drives, cassettes without restarting.
- Add optional **Save and restart** after attaching a cart, to retain it after a reboot.
- Add optional **Remove and save** when removing a cart, to keep it out after a reboot.
- Web API: media and hard disk endpoints, and `drives`, `cart`, `cassette` and `hard_disk` in `/api/status` (see [API.md](docs/API.md)).
- All Web UI pop-ups now share one look.

## 1.8.0

- Add hard disk support for SpartaDOS X through an emulated ICD MIO or CSS Black Box. #4
- Add **"Hard disk"** to main OSD menu for easy selection of select hard disk options. 
- Hard disks work alongside the fast disk patch, FujiNet N1 and the R: modem.
- Fix a crash when SpartaDOS X reads the hard disk with the OS ROM switched off (e.g. `DIR D8:`).
- Fix saving the MIO setup and formatting the hard disk with the MIO 1.4.2 firmware.

## 1.7.2

- Fix a crash in Bosconian (130XE) on the Raspberry Pi 3, when a game's timer interrupt fell at the end of a screen line. #3

## 1.7.1

- Update the emulator core to [Atari800 7.3.1](https://github.com/atari800/atari800/releases/tag/ATARI800_7_3_1).

## 1.7.0

- Update the emulator core to [Atari800 7.3.0](https://github.com/atari800/atari800/releases/tag/ATARI800_7_3_0) release

## 1.6.0

- Add support to take screen captures by pressing **F10**.
- Display an on-screen message showing the saved filename when saving a screen capture.
- Add **Screen Captures** section to the WebUI to browse and download screen captures..
- Add **List** and **Gallery** views to the screen capture browser.
- Add a floating full-size preview in List and Gallery for screen captures.
- Fix audio glitches with display lock enabled on the Raspberry Pi Zero and Zero W.

## 1.5.0

- Add FujiNet N1: networking for [XL Office](https://xloffice.mycomuapp.com/en/) apps over the Pi's own connection, with no PC or FujiNet hardware needed:
  - **XL Term:** call bulletin boards over Telnet
  - **XL Browser:** browse HTTP and HTTPS sites
  - **XL Chat:** join IRC rooms and send private messages over TCP
  - See the [networking guide](docs/NETWORKING.md) to enable N1: and set up HTTPS
- Network menu: show the current time set (24-hour), sync status and a **Sync Time Now** option
- Add directional repeat to BMA800XL Updater menu

## 1.4.7

- Fix the web UI failing in Safari: idle connections stay open until a request arrives
- Fix Pi 4/5 sound breaking up when using a 20ms sound buffer by forcing at least 40 ms on the Pi 5 and 32 ms on the Pi 4

## 1.4.6

- Fix web UI uploads stopping with "upload truncated", from BMC64
- Support for up to 3 USB sticks
- Add `[Drives]` switcher and `[..]` parent folder to every folder in OSD menu file browser for easy navigation
- Web UI: Add support for USB stick in the sidebar

## 1.4.5

- Speed up web UI uploads 5x
- BMA800XL Updater, from BMC64: install a release from `bma800xl-update.zip` at boot. See `docs/UPDATER.md`
  - zlib 1.3.2 decompression added for the updater
  - `build_test_update.sh` makes a test update from `build/sdcard`
- `tools/webui_dev_server.py` runs the web UI on a PC with a mock API
- Sort the web UI's file view by name, size or date, from BMC64
- Fix Pi 5 HDMI sound pitch when the display mode the firmware set is kept

## 1.4.4

- Move the Pi5 Power button onto src/pi45/board.cpp
- Add PWM fan control for Pi 5

## 1.4.3

- Add support for USB paddles
- Add `fast=true` to `cmdline.txt` to ensure the Pi is running at normal speed

## 1.4.2

- R: device (850 interface and modem) to call telnet BBSes over Ethernet or Wi-Fi. See `docs/NETWORKING.md`
- Enable menu navigation from GPIO connected joysticks
- Per-port gamepad button remapping, with press-to-detect and saved action and keyboard bindings
- Named gamepad devices and controller profiles
- Device lists update when controllers are connected or disconnected
- Per-port joystick direction source, axis pair, dead zone and diagonal zone settings
- L opens the menu by default on gamepads and can be reassigned
- Document how to put the 8BitDo M30 2.4G receiver in 6-button mode if it is detected as a Switch Pro controller

## 1.4.1 – 2026-10-17

- Implement USB mouse as an Atari CX22 Trak-ball or a joystick (Alt+J, *Mouse device*)
- Smoother Trak-ball movement and more accurate pulse timing
- `build_sdcard.sh` builds several boards at once, e.g. `./build_sdcard.sh pi4 pi5`

## 1.4.0 – 2026-10-14

- Raspberry Pi Zero and Zero W support (`kernel.img`)

## 1.3.0 – 2026-10-14

- Raspberry Pi 5, Pi 500 and Pi 500+ support
  - Own display driver, with the display run at the Atari's exact refresh rate (PAL and NTSC) on either HDMI port
  - Resolution in the Video menu: Auto, 1920x1080 or 1280x720 (the Pi 5's firmware ignores `hdmi_mode`)
  - The 3D GPU draws the CRT shader and smooth scaling
  - Sound on the HDMI port with the display
  - The power button (Pi 5) and power key (Pi 500) shut down
  - Ethernet and Wi-Fi with the WebUI
- Wi-Fi left off, rather than hanging, if its firmware is missing from the SD card
- Logging is off unless `enable_logging` is set; File logs to the serial port too
- The Pi 5's serial port is on GPIO14/15, as on the other boards
- The log file is complete after a crash, a hang or switching off

## 1.2.0 – 2026-10-13

- Raspberry Pi 4 B and Pi 400: the 3D GPU draws the CRT shader and smooth scaling (`crt_gpu=0` in `cmdline.txt` for the ARM)
  - CRT shader with curvature and smooth scaling at the full 1080 lines
- CRT Curvature in the Video menu
- `config.txt`: 1080p recommended for the CRT shader
- Fix Pi 2/3 starting in 1080p instead of 720p 50 Hz

## 1.1.0 – 2026-10-12

- Raspberry Pi 4 B and Pi 400 support
  - Own display driver, with the display run at the Atari's exact refresh rate (PAL and NTSC) on either HDMI port
  - CRT shader and smooth scaling
  - Sound on either HDMI port or the headphone jack
  - Pi 400 Shut Down switches it off, Fn+F10 shuts down and starts it again
- Fix smooth setting bug for Pi2/3 (stuck on)

## 1.0.1 – 2026-10-11

- Raspberry Pi 2 support

## 1.0.0 – 2026-10-11

- Inital release: atari800 bare metal on the Raspberry Pi 3 and Zero 2 W
- Boots into BASIC, no ROM files needed
- Frames locked to the display refresh
- USB keyboards and gamepads, GPIO joysticks
- BMA800XL menu
- Ethernet / Wi-Fi with the WebUI
- CRT shaders
- Keyboard layouts (US, UK, Norwegian)
- Logging to UART or file
