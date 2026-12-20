//
// options.h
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
// Reads key=value options from cmdline.txt on the SD card, and the settings
// the BMA800XL menu saves: the global ones in bma800xl-global.cfg, the rest
// in bma800xl.cfg (options_keys.h). A saved setting wins over the same
// option in cmdline.txt.
//

#ifndef BMA800XL_OPTIONS_H_
#define BMA800XL_OPTIONS_H_

#include <circle/bcmpropertytags.h>

#define OPTIONS_MAX 32
#define SETTINGS_MAX 48
#define SETTING_NAME_MAX 24
#define SETTING_VALUE_MAX 72

class Options {
public:
  Options(void);

  // Value of option NAME, or DEFAULT_VALUE if it was not given.
  const char *Get(const char *name, const char *default_value = 0) const;
  int GetInt(const char *name, int default_value) const;
  double GetDouble(const char *name, double default_value) const;
  bool GetBool(const char *name, bool default_value) const;
  // Value of option NAME in cmdline.txt only, or 0.
  const char *GetCmdline(const char *name) const;

  // Reads the global settings file and the settings file (key=value lines,
  // # comments). Call once the SD card is mounted.
  void LoadSettings(const char *global_path, const char *settings_path);
  // Changes a setting (in memory; SaveSettings writes the files that
  // changed).
  bool Set(const char *name, const char *value);
  bool SaveSettings(void);
  // Writes the settings that aren't global to PATH (a new profile's
  // settings file).
  bool SaveSettingsTo(const char *path);

  static Options *Get(void);

private:
  struct SettingsFile {
    char Path[64];
    bool Global;
    bool Changed;
    int Count;
    char Name[SETTINGS_MAX][SETTING_NAME_MAX];
    char Value[SETTINGS_MAX][SETTING_VALUE_MAX];
  };

  static int Find(const SettingsFile &file, const char *name);
  static bool Put(SettingsFile &file, const char *name, const char *value);
  static void Load(SettingsFile &file, const char *path);
  static bool Save(const SettingsFile &file, const char *path);
  SettingsFile &FileFor(const char *name);
  const SettingsFile &FileFor(const char *name) const;

  SettingsFile m_Global;
  SettingsFile m_Settings;

  TPropertyTagCommandLine m_TagCommandLine;
  int m_nCount;
  const char *m_pName[OPTIONS_MAX];
  const char *m_pValue[OPTIONS_MAX];

  static Options *s_pThis;
};

#endif
