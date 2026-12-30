# Profiles

A profile is a complete, saved setup: the machine, ROMs, BASIC, cartridge,
hard disk, disk set, controllers, keyboard layout, video mode and picture.
Switching profile reboots into that setup. *Main* is the setup you have
without any profiles, and is always there.

## Using profiles

Choose **Profiles** in the BMA800XL menu (F1). The running profile's name is
shown next to it.

| Item | What it does |
|------|--------------|
| Select Profile | Lists Main and your profiles, the running one marked `(*)`. Choosing one shows what it sets up, with **Switch and Reboot** |
| New Profile from Current Settings | Asks for a name, saves everything as it is now (also settings not saved yet) as a new profile, and reboots into it |
| Rename Profile | Renames the running profile (not Main) |
| Delete Profile | Deletes a profile other than Main and the running one, after asking |

The web UI's **Profiles** page shows the same for every profile, and can
switch to, rename and delete them, and edit their files.

Every change you make while a profile runs is saved in that profile only.
Disk images, hard disk images, cartridges and disk sets aren't copied: a
profile refers to them where they are. Two profiles using the same hard
disk image share it, so changes made in one are seen in the other.

## XL Office Collection

BMA800XL comes with one profile, *XL Office Collection*, which starts the
[XL Office](https://xloffice.mycomuapp.com/) Collection by MyComuApp: a
word processor, spreadsheet, web browser, chat and more on one disk. Choose
it under *Select Profile*; the disk starts by itself.

XL Term, XL Browser and XL Chat need networking: turn on Ethernet or Wi-Fi
under *Network* in the menu and reboot. FujiNet N1: is already on in this
profile. XL Browser also needs a certificate file for `https://` addresses
(see [NETWORKING.md](NETWORKING.md#fujinet-n1-xl-term-xl-chat-and-xl-browser)).

The programs are on D1: and a data disk for your documents, with some
samples, is on D2:. Put `D2:` in front of a name to save there, e.g.
`D2:LETTER`; without it, documents go on the program disk. Browser bookmarks
and the XL Term and XL Chat address books are always on the program disk.

Both disks are in `disks/xloffice/`: `XLOffice-Collection-1.25.atr` and
`XLOffice-Data.atr`. Keep a backup of them. The manual is at
https://xloffice.mycomuapp.com/, and the README and licence are next to the
disks.

## Shared settings

These are the same in every profile, kept in `bma800xl-global.cfg`: the
network, web UI and its PIN, time zone, logging, `serial_monitor`, the
display driver (`video_driver`, `crt_gpu`, `crt_gpu_test`), the sound
output and the sound buffer. Everything else belongs to the profile.

`cmdline.txt` applies to every profile, for any setting a profile hasn't
saved itself. To keep a setting per profile, set it in the menu (or in the
profile's `bma800xl.cfg`) rather than in `cmdline.txt`.

## Video mode

Each profile keeps its own video mode (*Video*, *Mode*). Switching profile
writes it to `video.txt` for the next boot. A `video.txt` you edited
yourself is left as it is.

## Files on the SD card

| File | What it is |
|------|------------|
| `profiles/active.txt` | Which profile starts at power-on (`profile=<folder>`); without it, Main |
| `profiles/<folder>/profile.txt` | The profile's name |
| `profiles/<folder>/bma800xl.cfg` | The profile's BMA800XL settings |
| `profiles/<folder>/atari800.cfg` | The profile's atari800 settings |
| `profiles/<folder>/.atari800-quicksave.state` | The profile's quick save state |

Main uses `bma800xl.cfg` and `atari800.cfg` in the root of the card. All of
these files can be edited from the web UI. If the profile in `active.txt`
can't be read, Main starts and the log says why. Deleting `active.txt`
starts Main.
