//
// webui_media.h - the web UI's media endpoints: what is in the Atari's
// drives, cartridge slot and cassette recorder, and inserting and ejecting.
//
// BMA800XL - A bare metal Atari 800XL emulator for Raspberry Pi
// Copyright (C) 2026 aminch <https://github.com/aminch>
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with this program.  If not, see <https://www.gnu.org/licenses/>.
//
// Sources: BMC64's src/webui/webui_fs.h (WebUiFsDriveAttach,
// WebUiFsDrivesJson, WebUiFsCartJson). docs/API.md describes the endpoints.
//

#ifndef _webui_media_h
#define _webui_media_h

class CSocket;

// Writes the "drives", "cart", "cassette" and "hard_disk" fields for GET /api/status
// (without the surrounding braces). Asks the emulator for an up-to-date
// record and waits for it briefly. Returns the length, or -1 if it doesn't
// fit.
int WebUiMediaJson(char *out, unsigned size);

// POST /api/drive/attach?unit=1..8&vol=SD&path=/dir/file.atr
void WebUiMediaDriveAttach(CSocket *socket, const char *query);
// POST /api/drive/detach?unit=1..8
void WebUiMediaDriveDetach(CSocket *socket, const char *query);
// POST /api/drive/off?unit=1..8
void WebUiMediaDriveOff(CSocket *socket, const char *query);
// POST /api/cart/detach[?save=1]
void WebUiMediaCartDetach(CSocket *socket, const char *query);
// POST /api/tape/attach?vol=SD&path=/dir/file.cas
void WebUiMediaTapeAttach(CSocket *socket, const char *query);
// POST /api/tape/detach
void WebUiMediaTapeDetach(CSocket *socket);
// POST /api/hard-disk/set?interface=off|mio|bb[&vol=SD&path=/dir/file.img]
void WebUiMediaHardDiskSet(CSocket *socket, const char *query);

#endif
