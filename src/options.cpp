//
// options.cpp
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

#include "options.h"
#include "options_keys.h"

#include <circle/logger.h>
#include <fatfs/ff.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

Options *Options::s_pThis = 0;

static const char FromOptions[] = "options";

Options::Options(void) : m_nCount(0) {
  m_Global.Path[0] = '\0';
  m_Global.Global = true;
  m_Global.Changed = false;
  m_Global.Count = 0;
  m_Settings.Path[0] = '\0';
  m_Settings.Global = false;
  m_Settings.Changed = false;
  m_Settings.Count = 0;
  s_pThis = this;

  CBcmPropertyTags Tags;
  if (!Tags.GetTag(PROPTAG_GET_COMMAND_LINE, &m_TagCommandLine,
                   sizeof m_TagCommandLine)) {
    return;
  }
  if (m_TagCommandLine.Tag.nValueLength >= sizeof m_TagCommandLine.String) {
    return;
  }
  m_TagCommandLine.String[m_TagCommandLine.Tag.nValueLength] = '\0';

  // Split "a=1 b=2 c" in place into name/value pairs. The firmware adds its
  // own options (some without values), which are kept too and are harmless.
  char *p = (char *)m_TagCommandLine.String;
  while (*p != '\0' && m_nCount < OPTIONS_MAX) {
    while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') {
      p++;
    }
    if (*p == '\0') {
      break;
    }
    char *name = p;
    while (*p != '\0' && *p != ' ' && *p != '\t' && *p != '\n' && *p != '\r') {
      p++;
    }
    if (*p != '\0') {
      *p++ = '\0';
    }
    char *value = strchr(name, '=');
    if (value != 0) {
      *value++ = '\0';
    } else {
      value = name + strlen(name);
    }
    m_pName[m_nCount] = name;
    m_pValue[m_nCount] = value;
    m_nCount++;
  }
}

const char *Options::Get(const char *name, const char *default_value) const {
  const SettingsFile &file = FileFor(name);
  int i = Find(file, name);
  if (i >= 0) {
    return file.Value[i];
  }
  const char *value = GetCmdline(name);
  return value ? value : default_value;
}

const char *Options::GetCmdline(const char *name) const {
  // Later options win, so a user's value overrides an earlier default.
  for (int i = m_nCount - 1; i >= 0; i--) {
    if (strcmp(m_pName[i], name) == 0) {
      return m_pValue[i];
    }
  }
  return 0;
}

int Options::GetInt(const char *name, int default_value) const {
  const char *value = Get(name);
  return value && *value ? atoi(value) : default_value;
}

double Options::GetDouble(const char *name, double default_value) const {
  const char *value = Get(name);
  return value && *value ? strtod(value, 0) : default_value;
}

bool Options::GetBool(const char *name, bool default_value) const {
  const char *value = Get(name);
  if (value == 0 || *value == '\0') {
    return default_value;
  }
  return strcmp(value, "1") == 0 || strcmp(value, "yes") == 0 ||
         strcmp(value, "true") == 0 || strcmp(value, "on") == 0;
}

int Options::Find(const SettingsFile &file, const char *name) {
  for (int i = 0; i < file.Count; i++) {
    if (strcmp(file.Name[i], name) == 0) {
      return i;
    }
  }
  return -1;
}

Options::SettingsFile &Options::FileFor(const char *name) {
  return options_key_is_global(name) ? m_Global : m_Settings;
}

const Options::SettingsFile &Options::FileFor(const char *name) const {
  return options_key_is_global(name) ? m_Global : m_Settings;
}

static char *Trim(char *s) {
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

void Options::LoadSettings(const char *global_path,
                           const char *settings_path) {
  Load(m_Global, global_path);
  Load(m_Settings, settings_path);
}

// A setting in the other file than its own (options_keys.h) is left out.
void Options::Load(SettingsFile &file, const char *path) {
  strncpy(file.Path, path, sizeof file.Path - 1);
  file.Path[sizeof file.Path - 1] = '\0';

  FIL fil;
  if (f_open(&fil, path, FA_READ) != FR_OK) {
    return;
  }
  char line[SETTING_NAME_MAX + SETTING_VALUE_MAX + 8];
  while (f_gets(line, sizeof line, &fil) != 0) {
    char *name = Trim(line);
    if (*name == '#' || *name == '\0') {
      continue;
    }
    char *value = strchr(name, '=');
    if (value == 0) {
      continue;
    }
    *value++ = '\0';
    name = Trim(name);
    value = Trim(value);
    if (strcmp(name, OPTIONS_VERSION_KEY) == 0) {
      if (atoi(value) > OPTIONS_CONFIG_VERSION) {
        CLogger::Get()->Write(FromOptions, LogWarning,
                              "%s is from a newer release (version %s)", path,
                              value);
      }
      continue;
    }
    if ((options_key_is_global(name) != 0) != file.Global) {
      CLogger::Get()->Write(FromOptions, LogWarning,
                            "%s: %s belongs in %s; ignored", path, name,
                            file.Global ? OPTIONS_SETTINGS_FILE
                                        : OPTIONS_GLOBAL_FILE);
      continue;
    }
    Put(file, name, value);
  }
  f_close(&fil);
  file.Changed = false;
}

bool Options::Put(SettingsFile &file, const char *name, const char *value) {
  if (strlen(name) >= SETTING_NAME_MAX || strlen(value) >= SETTING_VALUE_MAX) {
    return false;
  }
  int i = Find(file, name);
  if (i < 0) {
    if (file.Count >= SETTINGS_MAX) {
      return false;
    }
    i = file.Count++;
    strcpy(file.Name[i], name);
  } else if (strcmp(file.Value[i], value) == 0) {
    return true;
  }
  strcpy(file.Value[i], value);
  file.Changed = true;
  return true;
}

bool Options::Set(const char *name, const char *value) {
  return Put(FileFor(name), name, value);
}

bool Options::SaveSettings(void) {
  if (m_Settings.Path[0] == '\0') {
    return false;
  }
  bool ok = true;
  SettingsFile *files[] = {&m_Global, &m_Settings};
  for (SettingsFile *file : files) {
    if (file->Changed) {
      if (Save(*file, file->Path)) {
        file->Changed = false;
      } else {
        ok = false;
      }
    }
  }
  return ok;
}

bool Options::SaveSettingsTo(const char *path) {
  return Save(m_Settings, path);
}

bool Options::Save(const SettingsFile &file, const char *path) {
  FIL fil;
  if (f_open(&fil, path, FA_WRITE | FA_CREATE_ALWAYS) != FR_OK) {
    return false;
  }
  f_puts(file.Global ? OPTIONS_GLOBAL_HEADER : OPTIONS_SETTINGS_HEADER, &fil);
  f_printf(&fil, "%s=%d\r\n", OPTIONS_VERSION_KEY, OPTIONS_CONFIG_VERSION);
  for (int i = 0; i < file.Count; i++) {
    f_printf(&fil, "%s=%s\r\n", file.Name[i], file.Value[i]);
  }
  return f_close(&fil) == FR_OK;
}

Options *Options::Get(void) { return s_pThis; }
