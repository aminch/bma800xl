/*
 * input_test.c - updater keyboard and joystick input tests.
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
 *
 * Exercises the updater's input through src/update/update_host.h.
 */

#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "../../../src/host.h"
#include "../../../src/usb_hid_keys.h"
#include "../../../src/update/update_host.h"

static double now;
static int event_ready, event_usage, event_pressed;
static int pad, joystick;
static uint32_t pad_buttons;
static const char *pad_usb_id = "";
static int pad_known;

double host_time(void) { return now; }
int host_pad_state(int index) { return index == 0 ? pad : -1; }
uint32_t host_pad_buttons(int index) { return index == 0 ? pad_buttons : 0; }
int host_pad_info(int index, struct host_pad_info *info) {
  if (index != 0) return 0;
  memset(info, 0, sizeof(*info));
  snprintf(info->usb_id, sizeof(info->usb_id), "%s", pad_usb_id);
  info->known = pad_known;
  return 1;
}
int host_gpio_joystick(int port) { return port == 0 ? joystick : 0; }
double host_option_double(const char *name, double fallback) {
  (void)name;
  return fallback;
}
void host_video_set_view(int x, int y, int w, int h, double aspect) {
  (void)x; (void)y; (void)w; (void)h; (void)aspect;
}
void MEMORY_GetCharset(unsigned char *charset) { (void)charset; }
int host_key_event(int *usage, int *pressed) {
  if (!event_ready) return 0;
  *usage = event_usage;
  *pressed = event_pressed;
  event_ready = 0;
  return 1;
}

static void keyboard(int usage, int pressed) {
  assert(!event_ready);
  event_usage = usage;
  event_pressed = pressed;
  event_ready = 1;
}

static void expect(int expected_key, int expected_pressed) {
  int key, pressed;
  assert(uh_read_key(&key, &pressed));
  assert(key == expected_key && pressed == expected_pressed);
}

static void expect_none(void) {
  int key, pressed;
  assert(!uh_read_key(&key, &pressed));
}

// Presses the pad's button NUMBER (0 is the first) and lets it go.
static void expect_confirm(int number, int confirms) {
  pad_buttons = UINT32_C(1) << number;
  pad = number == 0 ? HOST_PAD_A : number == 2 ? HOST_PAD_X : HOST_PAD_Y;
  if (confirms) expect(UH_KEY_SELECT, 1);
  expect_none();
  pad_buttons = 0;
  pad = 0;
  if (confirms) expect(UH_KEY_SELECT, 0);
  expect_none();
}

int main(void) {
  uh_take_screen(1);
  keyboard(K_DOWN, 1);
  expect(UH_KEY_DOWN, 1);
  now = 0.399;
  expect_none();
  now = 0.401;
  expect(UH_KEY_DOWN, 1);
  expect_none();
  now = 0.460;
  expect_none();
  now = 0.462;
  expect(UH_KEY_DOWN, 1);
  now = 0.8;
  expect(UH_KEY_DOWN, 1);
  expect_none();
  keyboard(K_DOWN, 0);
  expect(UH_KEY_DOWN, 0);
  now = 1.0;
  expect_none();

  keyboard(K_UP, 1);
  expect(UH_KEY_UP, 1);
  now = 1.401;
  expect(UH_KEY_UP, 1);
  now = 1.5;
  keyboard(K_UP, 0);
  expect(UH_KEY_UP, 0);
  expect_none();

  pad = HOST_PAD_UP;
  expect(UH_KEY_UP, 1);
  now = 1.901;
  expect(UH_KEY_UP, 1);
  pad = 0;
  expect(UH_KEY_UP, 0);
  now = 2.0;
  expect_none();

  joystick = HOST_JOY_DOWN;
  expect(UH_KEY_DOWN, 1);
  keyboard(K_DOWN, 1);
  expect(UH_KEY_DOWN, 1);
  joystick = 0;
  expect(UH_KEY_DOWN, 0);
  now = 2.401;
  expect(UH_KEY_DOWN, 1);
  keyboard(K_DOWN, 0);
  expect(UH_KEY_DOWN, 0);
  now = 3.0;
  expect_none();

  keyboard(K_RETURN, 1);
  expect(UH_KEY_SELECT, 1);
  keyboard(K_LEFT, 1);
  expect(UH_KEY_LEFT, 1);
  now = 4.0;
  expect_none();
  keyboard(K_RETURN, 0);
  expect(UH_KEY_SELECT, 0);
  keyboard(K_LEFT, 0);
  expect(UH_KEY_LEFT, 0);

  // The first button (A) confirms, on known and generic pads.
  for (pad_known = 0; pad_known < 2; pad_known++) {
    expect_confirm(0, 1);
    expect_confirm(2, 0);
    expect_confirm(3, 0);
  }
  // The 8BitDo M30's first button is Y; A is its third.
  pad_known = 0;
  pad_usb_id = "venca3-24";
  expect_confirm(0, 0);
  expect_confirm(2, 1);
  expect_confirm(3, 0);
  pad_usb_id = "";

  pad = HOST_PAD_DOWN;
  uh_take_screen(1);
  now = 5.0;
  expect_none();
  pad = 0;
  expect(UH_KEY_DOWN, 0);
  pad = HOST_PAD_DOWN;
  expect(UH_KEY_DOWN, 1);
  uh_take_screen(0);
  now = 6.0;
  expect_none();

  puts("updater input tests passed");
  return 0;
}
