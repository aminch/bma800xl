//
// webui_media.cpp - the web UI's media endpoints: what is in the Atari's
// drives, cartridge slot and cassette recorder, and inserting and ejecting;
// the hard disk, and setting it.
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
// Adapted from BMC64's src/webui/webui_fs.cpp (WebUiFsDriveUnit,
// WebUiFsDriveAttach, AppendTo, AppendImageFields, WebUiFsDrivesJson,
// WebUiFsCartJson): drives D1: to D8: instead of 8 to 11, with their
// state, and switching one off; the cartridge's type; the cassette; the
// hard disk; the record comes from the emulator through
// src/port/media_request.h.
// docs/API.md describes the endpoints.
//

#include "webui_media.h"
#include "webui.h"

#if BMC64_WEBUI

#include "webui_fs.h"
#include "webui_http.h"

#include <circle/sched/scheduler.h>
#include <circle/timer.h>
#include <circle/types.h>

#include <stdio.h>
#include <string.h>

#include "../port/media_request.h"

// Implemented in src/network.cpp.
extern "C" const char *circle_get_disk_volume(void);

namespace {

// How long GET /api/status waits for the emulator's record: it answers at
// the end of its frame. After that the last record is used.
const unsigned WEBUI_MEDIA_WAIT_MS = 250;

// Large: kept off the task's stack. One request is handled at a time.
struct bma_media s_media;

const char *const kDriveState[] = {"off", "empty", "inserted"};
// BMA_HDD_*, as "pbi" in bma800xl.cfg.
const char *const kHardDisk[] = {"off", "mio", "bb"};

// Appends text to out[*used..size). FALSE if it doesn't fit.
boolean AppendTo(const char *text, char *out, unsigned size, unsigned *used) {
  int n = snprintf(out + *used, size - *used, "%s", text);
  if (n < 0 || (unsigned) n >= size - *used) return FALSE;
  *used += (unsigned) n;
  return TRUE;
}

// Appends "vol":"SD","path":"/games/x.atr" for a path as the emulator holds
// it ("SD:/games/x.atr"; one with no volume is on the card), or empty
// strings for "".
boolean AppendImageFields(const char *name, char *out, unsigned size,
                          unsigned *used) {
  char vol[24] = "";
  const char *path = name;
  const char *colon = strchr(name, ':');
  const char *slash = strchr(name, '/');
  if (colon != 0 && (slash == 0 || colon < slash) &&
      (unsigned) (colon - name) < sizeof(vol)) {
    memcpy(vol, name, (unsigned) (colon - name));
    vol[colon - name] = '\0';
    path = colon + 1;
  } else if (name[0] != '\0') {
    strncpy(vol, circle_get_disk_volume(), sizeof(vol) - 1);
    vol[sizeof(vol) - 1] = '\0';
  }
  return AppendTo("\"vol\":", out, size, used) &&
         WebUiFsJsonString(vol, out, size, used) &&
         AppendTo(",\"path\":", out, size, used) &&
         WebUiFsJsonString(path, out, size, used);
}

// The unit=1..8 query parameter, or -1 if missing or out of range.
int DriveUnit(const char *query) {
  char text[4];
  if (!webhttp::QueryParam(query, "unit", text, sizeof(text))) return -1;
  int unit = 0;
  for (const char *p = text; *p != '\0'; p++) {
    if (*p < '0' || *p > '9') return -1;
    unit = unit * 10 + (*p - '0');
  }
  return (text[0] != '\0' && unit >= 1 && unit <= BMA_MEDIA_DRIVES) ? unit
                                                                     : -1;
}

// Answers a request the emulator was given: 202, or 503 if its queue was
// full.
void SendQueued(CSocket *socket, int queued) {
  if (!queued) {
    webhttp::SendText(socket, 503, "Service Unavailable",
                      "too many media requests waiting\n");
    return;
  }
  const char *ok = "{\"ok\":true}";
  webhttp::SendResponse(socket, 202, "Accepted", "application/json", ok,
                        (unsigned) strlen(ok));
}

}  // namespace

int WebUiMediaJson(char *out, unsigned size) {
  unsigned ticket = bma_request_media();
  const u64 start = CTimer::GetClockTicks64();
  while (!bma_media_get(ticket, &s_media) &&
         CTimer::GetClockTicks64() - start < WEBUI_MEDIA_WAIT_MS * (CLOCKHZ / 1000)) {
    CScheduler::Get()->MsSleep(2);
  }

  unsigned used = 0;
  if (!AppendTo("\"drives\":[", out, size, &used)) return -1;
  for (int i = 0; i < BMA_MEDIA_DRIVES; i++) {
    char start_text[48];
    snprintf(start_text, sizeof(start_text), "%s{\"unit\":%d,\"state\":\"%s\",",
             i == 0 ? "" : ",", i + 1, kDriveState[s_media.drive_state[i]]);
    if (!AppendTo(start_text, out, size, &used) ||
        !AppendImageFields(s_media.drive[i], out, size, &used) ||
        !AppendTo("}", out, size, &used)) {
      return -1;
    }
  }
  char type_text[32];
  snprintf(type_text, sizeof(type_text), "],\"cart\":{\"type\":%d,\"name\":",
           s_media.cart_type);
  if (!AppendTo(type_text, out, size, &used) ||
      !WebUiFsJsonString(s_media.cart_description, out, size, &used) ||
      !AppendTo(",", out, size, &used) ||
      !AppendImageFields(s_media.cart, out, size, &used) ||
      !AppendTo("},\"cassette\":{", out, size, &used) ||
      !AppendImageFields(s_media.cassette, out, size, &used) ||
      !AppendTo("}", out, size, &used)) {
    return -1;
  }
  char hdd_text[64];
  snprintf(hdd_text, sizeof(hdd_text),
           ",\"hard_disk\":{\"interface\":\"%s\",\"running\":\"%s\",",
           kHardDisk[s_media.hdd_interface], kHardDisk[s_media.hdd_running]);
  if (!AppendTo(hdd_text, out, size, &used) ||
      !AppendImageFields(s_media.hdd_disk, out, size, &used) ||
      !AppendTo(",\"rom\":{", out, size, &used) ||
      !AppendImageFields(s_media.hdd_rom, out, size, &used) ||
      !AppendTo(s_media.hdd_reboot ? "},\"reboot_needed\":true}"
                                   : "},\"reboot_needed\":false}",
                out, size, &used)) {
    return -1;
  }
  return (int) used;
}

void WebUiMediaDriveAttach(CSocket *socket, const char *query) {
  int unit = DriveUnit(query);
  if (unit < 0) {
    webhttp::SendText(socket, 400, "Bad Request", "unit must be 1 to 8\n");
    return;
  }
  char volume_path[600];
  if (!WebUiFsResolveFile(socket, query, volume_path, sizeof(volume_path))) {
    return;
  }
  // The emulator decides whether it is a disk image it can use; "drives" in
  // /api/status shows whether it went in.
  SendQueued(socket, bma_request_disk_insert(unit, volume_path));
}

void WebUiMediaDriveDetach(CSocket *socket, const char *query) {
  int unit = DriveUnit(query);
  if (unit < 0) {
    webhttp::SendText(socket, 400, "Bad Request", "unit must be 1 to 8\n");
    return;
  }
  SendQueued(socket, bma_request_disk_eject(unit));
}

void WebUiMediaDriveOff(CSocket *socket, const char *query) {
  int unit = DriveUnit(query);
  if (unit < 0) {
    webhttp::SendText(socket, 400, "Bad Request", "unit must be 1 to 8\n");
    return;
  }
  SendQueued(socket, bma_request_disk_off(unit));
}

void WebUiMediaCartDetach(CSocket *socket, const char *query) {
  // save=1 keeps it out after a reboot.
  char save[4] = "";
  webhttp::QueryParam(query, "save", save, sizeof(save));
  SendQueued(socket, bma_request_cart_eject(strcmp(save, "1") == 0));
}

void WebUiMediaTapeAttach(CSocket *socket, const char *query) {
  char volume_path[600];
  if (!WebUiFsResolveFile(socket, query, volume_path, sizeof(volume_path))) {
    return;
  }
  SendQueued(socket, bma_request_tape_insert(volume_path));
}

void WebUiMediaTapeDetach(CSocket *socket) {
  SendQueued(socket, bma_request_tape_eject());
}

void WebUiMediaHardDiskSet(CSocket *socket, const char *query) {
  char text[8] = "";
  webhttp::QueryParam(query, "interface", text, sizeof(text));
  int interface = -1;
  for (int i = BMA_HDD_OFF; i <= BMA_HDD_BB; i++) {
    if (strcmp(text, kHardDisk[i]) == 0) interface = i;
  }
  if (interface < 0) {
    webhttp::SendText(socket, 400, "Bad Request",
                      "interface must be off, mio or bb\n");
    return;
  }
  // The disk image is optional: without one the interface keeps its own.
  char volume_path[600] = "";
  char path[600];
  if (interface != BMA_HDD_OFF &&
      webhttp::QueryParam(query, "path", path, sizeof(path)) && path[0] != '\0' &&
      !WebUiFsResolveFile(socket, query, volume_path, sizeof(volume_path))) {
    return;
  }
  SendQueued(socket, bma_request_hard_disk(interface, volume_path));
}

#endif  // BMC64_WEBUI
