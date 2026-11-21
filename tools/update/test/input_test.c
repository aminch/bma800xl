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

#include "../../../src/host.h"
#include "../../../src/usb_hid_keys.h"
#include "../../../src/update/update_host.h"

static double now;
static int event_ready, event_usage, event_pressed;
static int pad, joystick;

double host_time(void) { return now; }
int host_pad_state(int index) { return index == 0 ? pad : -1; }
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
