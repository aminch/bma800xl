/*
 * bma800xl.h - shared declarations for the BMA800XL atari800 port.
 *
 * BMA800XL - A bare metal Atari 800XL emulator for Raspberry Pi
 * Copyright (C) 2026 aminch <https://github.com/aminch>
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#ifndef BMA800XL_PORT_H_
#define BMA800XL_PORT_H_

#include "gamepad.h"

/* keyboard.c */
extern int BMA_keypad_joystick;
extern int BMA_arrow_joystick;
extern int BMA_joystick_test;
void BMA_KeyboardInit(void);
void BMA_InputSettingsChanged(void);
int BMA_JoystickState(int port);
void BMA_ReadMouse(void);
int BMA_CharToAkey(int c, int shiftctrl);
void BMA_KeyboardClear(void);
void BMA_KeyboardConsumeEscape(void);
int BMA_CapturePadKey(void);

/* platform.c */
void bma800xl_main(void);
const char *BMA_SdRoot(void);
/* Pushes what atari800 wrote out to the SD card. */
void BMA_SyncFiles(void);
double BMA_RefreshRate(void);
int BMA_DisplayMatchesAtari(void);
void BMA_VideoSettingsChanged(void);
void BMA_DisplayModeChanged(void);

/* file_selector.c: atari800's file selector
   (src/patches/atari800_ui_basic_drives.diff): the drive page ("[SD:]",
   "[USB:]", "[USB2:]", "[USB3:]"), the folder above a folder, and the
   title. */
const char *BMA_FileDrivesPage(void);
int BMA_FileIsDrives(const char *dir);
const char *BMA_FileDrive(int i);
const char *BMA_FileDriveDir(const char *name);
int BMA_FileParent(const char *dir, char *parent, char *name);
const char *BMA_FileTitle(const char *dir);
/* The USB sticks: read at start-up, then checked after each frame, which
   ejects disks and tapes on a stick that was pulled out. */
void BMA_ReadUsbSticks(void);
void BMA_CheckUsbSticks(void);

/* screen_capture.c: saves the screen in the SD card's screencaptures
   folder and puts the file's name in NAME (BMA_CAPTURE_FILENAME_MAX). */
int BMA_SaveScreenCapture(char *name);

/* webui_requests.c (the web UI's side is in media_request.h and
   screen_capture_request.h) */
void bma_request_power(int power_off);
void bma_request_autostart(const char *path, int save);
/* Does what was asked for, after each frame. */
void BMA_HandleRequests(void);
/* While a menu is open: TRUE when the menus must close for a request. */
int BMA_MenuRequests(void);
int BMA_WebCaptureStart(void);
void BMA_WebCaptureDone(int saved, const char *name);
/* The hard disk was changed in the menu: shown as waiting for a reboot. */
void BMA_HardDiskChanged(void);

/* menu.c: returns TRUE to go on to atari800's menu. */
int BMA_Menu(void);
int BMA_ClockMenuChanged(void);

#endif /* BMA800XL_PORT_H_ */
