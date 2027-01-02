# Third-Party Software

BMA800XL incorporates software and other materials from third-party projects. Third-party components remain subject to their respective copyright and license terms.

The original copyright, license, and attribution notices supplied with these components are retained with their source where applicable. The notices and licences for code BMA800XL adapts from other projects are in [`sdcard/licenses/`](../sdcard/licenses/), which becomes the `licenses` folder of the SD card.

## atari800

BMA800XL incorporates the [atari800 project](https://github.com/atari800/atari800), version 7.3.3.

See [`third_party/atari800/`](https://github.com/atari800/atari800/tree/ATARI800_7_3_3) for the version used by BMA800XL and its accompanying copyright and license information. Its notice is in [`sdcard/licenses/atari800.txt`](../sdcard/licenses/atari800.txt), under the GNU General Public License version 2 or later ([`sdcard/licenses/GPL-2.0.txt`](../sdcard/licenses/GPL-2.0.txt)).

## Altirra OS and Altirra BASIC

BMA800XL incorporates the Altirra OS and Altirra BASIC ROM replacements by Avery Lee, as included with atari800.

See [`src/roms/`](https://github.com/atari800/atari800/tree/ATARI800_7_3_3/src/roms) in atari800 for the files and their accompanying copyright and license information. Their notices are in [`sdcard/licenses/Altirra.txt`](../sdcard/licenses/Altirra.txt).

## circle-stdlib

BMA800XL uses the [circle-stdlib project](https://github.com/smuehlst/circle-stdlib), v21, which includes [Circle](https://github.com/rsta2/circle) by Rene Stange and the newlib C library.

See [`third_party/circle-stdlib/`](https://github.com/smuehlst/circle-stdlib/tree/v21) for the version used by BMA800XL and its accompanying copyright and license information. newlib's notices are in [`sdcard/licenses/newlib.txt`](../sdcard/licenses/newlib.txt) and [`sdcard/licenses/libgloss.txt`](../sdcard/licenses/libgloss.txt).

The Raspberry Pi 4 and Pi 5 HDMI sound ([`src/av/hdmisound.cpp`](../src/av/hdmisound.cpp)) is adapted from Circle's HDMI sound driver, under Circle's GNU General Public License version 3 or later.

FujiNet HTTPS uses the [Mbed TLS](https://github.com/Mbed-TLS/mbedtls) library supplied with circle-stdlib. Mbed TLS is licensed under Apache-2.0 or GPL-2.0-or-later; both licence texts are in the SD card's `licenses` folder.

## FujiNet

The [FujiNet project](https://fujinet.online/) developed the Atari network-device protocol. BMA800XL's `N1:` device independently implements the commands used by XL Term and XL Browser, using the [FujiNet firmware](https://github.com/FujiNetWIFI/fujinet-firmware) as the reference for SIO commands, data transfers and status codes.

## XL Office Collection

The SD card includes the XL Office Collection 1.28 by MyComuApp, from [https://xloffice.mycomuapp.com/](https://xloffice.mycomuapp.com/). It is a separate program that runs on the emulated Atari, not part of BMA800XL's code, and isn't under the GNU General Public License.

It is freeware, copyright MyComuApp: free to use and to share complete and unchanged, but not to sell or modify. The disk image (renamed `XLOffice-Collection.atr`), README and licence are included unchanged, with MyComuApp's sample data disk, [`XLOffice-Data.atr`](https://xloffice.mycomuapp.com/download/XLOffice-Data.atr). Its [licence](../sdcard/disks/xloffice/LICENSE.txt) and [README](../sdcard/disks/xloffice/README.txt) are with it in [`sdcard/disks/xloffice/`](../sdcard/disks/xloffice/) and on the SD card. The disk also contains MyDOS 4.53/4 by Wordmark Systems (Charles Marslett and Robert Puff), freeware.

## GCC Runtime

BMA800XL links runtime code from the [Arm GNU Toolchain](https://developer.arm.com/downloads/-/arm-gnu-toolchain-downloads) 15.2.rel1 (GCC), under the GNU General Public License version 3 with the GCC Runtime Library Exception 3.1. The toolchain's GCC licence section is in [`sdcard/licenses/GCC-Runtime.txt`](../sdcard/licenses/GCC-Runtime.txt).

## BMC64

BMA800XL incorporates source code from the [BMC64 project](https://github.com/randyrossi/bmc64) by Randy Rossi and contributors.

See [BMC64](https://github.com/randyrossi/bmc64) for its source and its accompanying copyright and license information.

BMC64-derived files retain their original license and attribution notices: the Apache License 2.0 (see [the included license](../sdcard/licenses/Apache-2.0.txt)) or BMC64's GNU General Public License version 3. Modifications are identified in their headers.

## zlib

BMA800XL bundles the compression and decompression code of [zlib](https://github.com/madler/zlib), version 1.3.2, unchanged. Screen captures use compression and the BMA800XL Updater uses decompression.

See [`third_party/zlib/`](../third_party/zlib/) for the files used and their copyright and license information. Its notice is in [`sdcard/licenses/zlib.txt`](../sdcard/licenses/zlib.txt), under the zlib license.

## libpng

BMA800XL uses [libpng 1.6.59](https://github.com/pnggroup/libpng/tree/v1.6.59) to write PNG screen captures. The [PNG Reference Library License version 2](https://github.com/pnggroup/libpng/blob/v1.6.59/LICENSE) and copyright notices are included on the SD card as `licenses/libpng.txt`.

## Raspberry Pi Firmware

BMA800XL includes the Raspberry Pi boot firmware (`bootcode.bin`, `start.elf`, `fixup.dat`, and for the Raspberry Pi 4 `start4.elf` and `fixup4.dat`) and the Raspberry Pi 4 and Pi 5 device trees from the [Raspberry Pi firmware repository](https://github.com/raspberrypi/firmware).

Their licences are next to them, in [`sdcard/firmware/`](../sdcard/firmware/) and on the SD card: `LICENCE.broadcom` for the firmware and `COPYING.linux` for the device trees. See the [Raspberry Pi firmware repository](https://github.com/raspberrypi/firmware/tree/master/boot) for more.

The Raspberry Pi 0 to 3 firmware is from firmware release 1.20260907. The
Raspberry Pi 4 and 5 firmware, device trees and overlay are the ones Circle
51.1.1 uses (see its `boot/Makefile`). The device trees and overlay are
unmodified builds of the device tree sources in the
[Raspberry Pi kernel](https://github.com/raspberrypi/linux) (Linux 6.12).

## crt-pi

BMA800XL uses the crt-pi CRT shader by davej, as included in BMC64, under the GNU General Public License version 2 or later: on the ARM, and compiled for the Raspberry Pi 4 and Pi 5's 3D GPU from [`tools/v3dshader/crt.frag`](../tools/v3dshader/crt.frag). See [`sdcard/licenses/crt-pi.txt`](../sdcard/licenses/crt-pi.txt) and [`sdcard/licenses/GPL-2.0.txt`](../sdcard/licenses/GPL-2.0.txt).

## Mesa

BMA800XL uses the [Mesa 3D graphics library](https://mesa3d.org/)'s Broadcom V3D drivers in three ways. The adapted files, with their copyright notices, and Mesa's MIT licence are in [`sdcard/licenses/Mesa-MIT.txt`](../sdcard/licenses/Mesa-MIT.txt).

- **Adapted into the Raspberry Pi 4 and Pi 5 kernels** ([`src/v3d/`](../src/v3d/)): control list packet layouts and packing rules, the rendering job, texture and tile layouts, and the GPU's device facts. The V3D 4.2 (Pi 4) material is from Mesa 26.2.4, the V3D 7.1 (Pi 5) material from Mesa 25.2.8.
- **Adapted into the shader compiler tool** ([`tools/v3dshader/`](../tools/v3dshader/)): the shader preparation that Mesa's drivers do before compiling. The tool is built on a PC against Mesa 25.2.8 and is not part of the SD card.
- **As the shader compiler:** the compiled shaders in `src/v3d/` (`shader_*.h`, `shader71_*.h`) are output of Mesa 25.2.8's V3D compiler. Compiling with Mesa doesn't make them Mesa code: the crt-pi shaders are under crt-pi's licence (above), the others are BMA800XL's.

## Linux

For the 3D GPU of the Raspberry Pi 4 and Pi 5, BMA800XL adapts parts of the Linux kernel's V3D driver and BCM2835 power domain driver ([`src/v3d/`](../src/v3d/)), from the [Raspberry Pi kernel](https://github.com/raspberrypi/linux/tree/rpi-6.18.y) (`rpi-6.18.y`), under the GNU General Public License version 2 or later. See [`sdcard/licenses/Linux-V3D.txt`](../sdcard/licenses/Linux-V3D.txt) and [`sdcard/licenses/GPL-2.0.txt`](../sdcard/licenses/GPL-2.0.txt).

The Raspberry Pi 4 and Pi 5 display implementation ([`src/kms/pi4/`](../src/kms/pi4/), [`src/kms/pi5/`](../src/kms/pi5/) and the HDMI sound in [`src/av/`](../src/av/)) was independently written using hardware information documented in the Linux vc4 driver (`rpi-6.18.y`). No code from that driver was copied or incorporated.

## Circle ARM stub

For the Raspberry Pi 4, BMA800XL includes `armstub8-rpi4.bin`, built from [Circle's `boot/armstub`](https://github.com/rsta2/circle/tree/master/boot/armstub) source, under Circle's [GNU General Public License version 3](https://github.com/rsta2/circle/blob/master/COPYING).

## Wi-Fi Firmware

BMA800XL includes the Wi-Fi firmware for the Raspberry Pi's wireless chip from the [RPi-Distro firmware-nonfree repository](https://github.com/RPi-Distro/firmware-nonfree), downloaded when BMA800XL is built.

See the `firmware/` folder on the SD card for the Broadcom, Cypress and Synaptics licenses that accompany it.

The Pi 5's files (`brcmfmac43455-sdio.raspberrypi,5-model-b.*`) are copies of the `brcmfmac43455-sdio.*` files under the name Circle looks for on the Pi 5, under the same Cypress license.

## Other Third-Party Components

Additional third-party components and supporting materials may be present in the BMA800XL source tree. Where such material is accompanied by its own copyright, license, or attribution notices, those notices and terms continue to apply.
