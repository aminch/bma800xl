//
// options_upgrade.c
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

#include "options_upgrade.h"

#include "options_keys.h"
#include "sdcard/sd_fs.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define GLOBAL_PATH "/" OPTIONS_GLOBAL_FILE
#define SETTINGS_PATH "/" OPTIONS_SETTINGS_FILE

// Larger than either file can be (Options keeps 48 settings of at most
// 24 + 72 characters).
#define FILE_MAX 8192
#define LINES_MAX 128

typedef struct {
  int count;
  int version;
  char *name[LINES_MAX];
  char *value[LINES_MAX];
} Settings;

static char s_settings_text[FILE_MAX], s_global_text[FILE_MAX];
static char s_out[FILE_MAX];

static char *trim(char *s) {
  while (*s == ' ' || *s == '\t') {
    s++;
  }
  char *end = s + strlen(s);
  while (end > s && (end[-1] == ' ' || end[-1] == '\t' || end[-1] == '\r' ||
                     end[-1] == '\n')) {
    *--end = '\0';
  }
  return s;
}

// Splits TEXT in place into name=value settings, as Options::LoadSettings
// reads them: # comments, blank lines and lines without '=' are skipped.
static int parse(char *text, Settings *s) {
  s->count = 0;
  s->version = 0;
  char *line = text;
  while (line != NULL && *line != '\0') {
    char *next = strchr(line, '\n');
    if (next != NULL) {
      *next++ = '\0';
    }
    char *name = trim(line);
    char *value = strchr(name, '=');
    line = next;
    if (*name == '#' || value == NULL) {
      continue;
    }
    *value++ = '\0';
    name = trim(name);
    value = trim(value);
    if (strcmp(name, OPTIONS_VERSION_KEY) == 0) {
      s->version = atoi(value);
      continue;
    }
    if (s->count == LINES_MAX) {
      return -1;
    }
    s->name[s->count] = name;
    s->value[s->count] = value;
    s->count++;
  }
  return 0;
}

static int find(const Settings *s, const char *name) {
  for (int i = 0; i < s->count; i++) {
    if (strcmp(s->name[i], name) == 0) {
      return i;
    }
  }
  return -1;
}

// Reads PATH into BUF and parses it. Returns 1 if it was read, 0 if there is
// no such file, -1 on an error.
static int read_settings(const char *path, char *buf, Settings *s) {
  int rc = sd_read_file(path, buf, FILE_MAX);
  if (rc == SD_NOT_FOUND) {
    return 0;
  }
  if (rc < 0 || parse(buf, s) != 0) {
    return -1;
  }
  return 1;
}

// Appends text to s_out; *len is its length so far, or -1 once it is full.
static void out(int *len, const char *format, const char *a, const char *b) {
  if (*len < 0) {
    return;
  }
  int n = snprintf(s_out + *len, FILE_MAX - *len, format, a, b);
  *len = (n < 0 || n >= FILE_MAX - *len) ? -1 : *len + n;
}

static void out_start(int *len, const char *header) {
  char version[16];
  snprintf(version, sizeof version, "%d", OPTIONS_CONFIG_VERSION);
  *len = 0;
  out(len, "%s%s", header, "");
  out(len, "%s=%s\r\n", OPTIONS_VERSION_KEY, version);
}

// Replaces PATH with the first LEN bytes of s_out: writes PATH.new, removes
// PATH and renames (FatFs's rename doesn't replace a file).
static int replace(const char *path, int len) {
  char temp[64];
  snprintf(temp, sizeof temp, "%s.new", path);
  if (len < 0 || sd_write_file(temp, s_out, len) != SD_OK) {
    sd_unlink(temp);
    return -1;
  }
  int rc = sd_unlink(path);
  if (rc != SD_OK && rc != SD_NOT_FOUND) {
    return -1;
  }
  return sd_rename(temp, path) == SD_OK ? 0 : -1;
}

// After a power cut in replace(): a PATH.new with no PATH was complete (the
// old file was already removed), so it is renamed; with PATH still there it
// may not be, so it is removed.
static void recover(const char *path) {
  char temp[64];
  snprintf(temp, sizeof temp, "%s.new", path);
  if (sd_stat(temp, NULL, NULL) != SD_OK) {
    return;
  }
  if (sd_stat(path, NULL, NULL) == SD_NOT_FOUND) {
    sd_rename(temp, path);
  } else {
    sd_unlink(temp);
  }
}

static int upgrade_0_to_1(Settings *settings, char *log, int log_size) {
  Settings global;
  int global_read = read_settings(GLOBAL_PATH, s_global_text, &global);
  if (global_read < 0) {
    snprintf(log, log_size, "Settings: cannot read " OPTIONS_GLOBAL_FILE);
    return -1;
  }
  if (global_read == 0) {
    global.count = 0;
    global.version = 0;
  }

  // bma800xl-global.cfg: what it had, then the global settings it lacks.
  char moved[160] = "";
  int moved_count = 0;
  int len;
  out_start(&len, OPTIONS_GLOBAL_HEADER);
  for (int i = 0; i < global.count; i++) {
    out(&len, "%s=%s\r\n", global.name[i], global.value[i]);
  }
  for (int i = 0; i < settings->count; i++) {
    const char *name = settings->name[i];
    if (!options_key_is_global(name) || find(&global, name) >= 0) {
      continue;
    }
    out(&len, "%s=%s\r\n", name, settings->value[i]);
    size_t used = strlen(moved);
    snprintf(moved + used, sizeof moved - used, "%s%s",
             moved_count++ ? ", " : "", name);
  }
  if ((global_read == 0 || moved_count > 0) && replace(GLOBAL_PATH, len) != 0) {
    snprintf(log, log_size, "Settings: cannot write " OPTIONS_GLOBAL_FILE);
    return -1;
  }

  // bma800xl.cfg: the other settings, in their order.
  out_start(&len, OPTIONS_SETTINGS_HEADER);
  for (int i = 0; i < settings->count; i++) {
    if (!options_key_is_global(settings->name[i])) {
      out(&len, "%s=%s\r\n", settings->name[i], settings->value[i]);
    }
  }
  if (replace(SETTINGS_PATH, len) != 0) {
    snprintf(log, log_size, "Settings: cannot write " OPTIONS_SETTINGS_FILE);
    return -1;
  }

  if (moved_count > 0) {
    snprintf(log, log_size, "Settings: moved %s to " OPTIONS_GLOBAL_FILE, moved);
  } else {
    snprintf(log, log_size, "Settings: " OPTIONS_SETTINGS_FILE " upgraded");
  }
  return 1;
}

int options_upgrade(char *log, int log_size) {
  log[0] = '\0';
  recover(GLOBAL_PATH);
  recover(SETTINGS_PATH);

  Settings settings;
  int rc = read_settings(SETTINGS_PATH, s_settings_text, &settings);
  if (rc < 0) {
    snprintf(log, log_size, "Settings: cannot read " OPTIONS_SETTINGS_FILE);
    return -1;
  }
  if (rc == 0 || settings.version >= OPTIONS_CONFIG_VERSION) {
    return 0;
  }
  return upgrade_0_to_1(&settings, log, log_size);
}
