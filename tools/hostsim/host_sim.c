/*
 * host_sim.c - runs the BMA800XL emulator port on a PC for testing.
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
 * Implements src/host.h with a simulated display, sound output and input,
 * so atari800 and the port in src/port/ can be tested without a Raspberry
 * Pi. Time is virtual: each display refresh advances the clock by one frame
 * of a 50 Hz (or REFRESH Hz) display, so tests run as fast as the PC allows.
 *
 * A script on standard input drives the test, one command per line:
 *
 *   <frame> key <usage> <0|1>     press or release a key (USB HID usage)
 *   <frame> type <text>            type text (US layout, one key per frame)
 *   <frame> pad <n> <bits>         set gamepad n to HOST_PAD_* bits
 *   <frame> padraw <n> <bits>      independent gameplay button bits
 *   <frame> padname <n> <name>     generic USB controller product name
 *   <frame> padaxis <n> <axis> <value> <min> <max>   set one raw axis
 *   <frame> padhat <n> <bits>     HOST_JOY_* directions, -1 for no D-pad
 *   <frame> gpio <n> <bits>        set GPIO joystick n to HOST_JOY_* bits
 *   <frame> usb <1-3> <0|1>        pull out or plug in USB stick 1-3 (usb/,
 *                                  usb2/, usb3/)
 *   <frame> shot <file.ppm>        save the visible screen
 *   <frame> audio                  print audio statistics
 *   <frame> webui <reboot|coldstart|capture>  a request from the web UI
 *   <frame> webui disk <1-8> <file>, webui diskeject <1-8>, webui diskoff <1-8>,
 *           webui carteject [save], webui tape <file>, webui tapeeject,
 *           webui hdd <off|mio|bb> [file], webui start <file> [save]
 *                                  a media request from it
 *   <frame> media                  ask for what the web UI sees in the Atari,
 *                                  printed once the emulator has answered
 *   <frame> quit                   end the test
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "../../src/host.h"
#include "../../src/gamepad_profiles.h"
#include "../../src/options_keys.h"
#include "../../src/profiles/profiles.h"

/* From src/port/webui_requests.c, called by the web UI on the Pi. */
#include "../../src/port/media_request.h"
#include "../../src/port/screen_capture_request.h"
void bma_request_power(int power_off);
void bma_request_coldstart(void);
void bma_request_autostart(const char *path, int save);

/* ---- Options ---------------------------------------------------------------- */

static const char *option(const char *name)
{
	static char buf[1024];
	const char *cmdline = getenv("BMA_CMDLINE");
	char *p, *save = NULL;
	size_t n = strlen(name);
	if (cmdline == NULL)
		return NULL;
	strncpy(buf, cmdline, sizeof(buf) - 1);
	for (p = strtok_r(buf, " ", &save); p; p = strtok_r(NULL, " ", &save)) {
		if (strncmp(p, name, n) == 0 && p[n] == '=')
			return p + n + 1;
	}
	return NULL;
}

/* Settings changed by the menu, which win over BMA_CMDLINE, as on the Pi.
   Saved as the Pi saves them: the global ones (options_keys.h) to
   ./bma800xl-global.cfg, the rest to the running profile's bma800xl.cfg
   (./bma800xl.cfg for Main). */
static char set_name[48][24], set_value[48][72];
static int n_set;

int host_option_set(const char *name, const char *value)
{
	int i;
	for (i = 0; i < n_set; i++)
		if (strcmp(set_name[i], name) == 0)
			break;
	if (i == n_set) {
		if (n_set == 48)
			return 0;
		snprintf(set_name[n_set++], sizeof(set_name[0]), "%s", name);
	}
	snprintf(set_value[i], sizeof(set_value[0]), "%s", value);
	return 1;
}

static int save_settings(const char *path, int global)
{
	FILE *f = fopen(path, "w");
	int i;
	if (f == NULL)
		return 0;
	fprintf(f, "%s=%d\n", OPTIONS_VERSION_KEY, OPTIONS_CONFIG_VERSION);
	for (i = 0; i < n_set; i++)
		if (options_key_is_global(set_name[i]) == global)
			fprintf(f, "%s=%s\n", set_name[i], set_value[i]);
	return fclose(f) == 0;
}

const char *host_option_cmdline(const char *name)
{
	return option(name);
}

int host_options_save(void)
{
	char path[PROFILES_MAX_PATH_LEN + 1];
	profiles_path(profiles_running()->id, OPTIONS_SETTINGS_FILE, path + 1,
	              sizeof path - 1);
	path[0] = '.';
	return save_settings(OPTIONS_GLOBAL_FILE, 1) & save_settings(path, 0);
}

int host_options_save_profile_to(const char *path)
{
	char full[PROFILES_MAX_PATH_LEN + 1];
	snprintf(full, sizeof full, ".%s", path);
	return save_settings(full, 0);
}

const char *host_option(const char *name, const char *default_value)
{
	const char *v = option(name);
	int i;
	for (i = 0; i < n_set; i++)
		if (strcmp(set_name[i], name) == 0)
			v = set_value[i];
	static char ret[8][256];
	static int slot;
	if (v == NULL)
		return default_value;
	slot = (slot + 1) % 8;
	strncpy(ret[slot], v, 255);
	return ret[slot];
}

int host_option_int(const char *name, int default_value)
{
	const char *v = host_option(name, NULL);
	return v ? atoi(v) : default_value;
}

double host_option_double(const char *name, double default_value)
{
	const char *v = option(name);
	return v ? atof(v) : default_value;
}

/* ---- Time ----------------------------------------------------------------- */

static double now = 0.0;
static double refresh = 50.0;
static double refresh_later = 0.0;  /* refresh rate after start up */
static long frame = 0;
static long presents = 0;

static void tick(void);

double host_time(void) { return now; }
void host_sleep_us(unsigned us) { now += us / 1e6; tick(); }
void host_yield(void) { now += 1e-7; }

/* ---- Sound ---------------------------------------------------------------- */

#define HW_RATE 44100
static int snd_open = 0;
static int snd_channels = 1;
static unsigned snd_capacity = 0;
static double snd_buffered = 0;   /* frames queued at the "VideoCore" */
static double snd_last = 0.0;
static long snd_written = 0, snd_underruns = 0, snd_writes = 0;
static double snd_min_fill = 1e9, snd_max_fill = 0;

static void sound_advance(void)
{
	double played;
	if (!snd_open)
		return;
	played = (now - snd_last) * HW_RATE;
	snd_last = now;
	if (played > snd_buffered) {
		if (snd_written > HW_RATE) { /* ignore start up */
			snd_underruns++;
			fprintf(stderr, "[sim] frame %ld: audio underrun (%.0f frames short)\n",
			        frame, played - snd_buffered);
		}
		snd_buffered = 0;
	} else {
		snd_buffered -= played;
	}
}

unsigned host_sound_open(unsigned freq, int channels, unsigned latency_frames)
{
	(void) freq;
	snd_open = 1;
	snd_channels = channels;
	snd_capacity = latency_frames;
	snd_last = now;
	fprintf(stderr, "[sim] sound open: %d channel(s), %u frames\n", channels, latency_frames);
	return HW_RATE;
}

void host_sound_close(void) {}

unsigned host_sound_free_frames(void)
{
	sound_advance();
	/* BMA_SOUND_HALF=1 offers only half the buffer, which keeps atari800's
	   own sound buffer fuller, as the VideoCore's late reports do on a Pi. */
	double cap = getenv("BMA_SOUND_HALF") ? snd_capacity / 2.0 : snd_capacity;
	return snd_buffered >= cap ? 0 : (unsigned) (cap - snd_buffered);
}

/* BMA_SOUND_MIN_MS sets the board's shortest buffer (none by default). */
unsigned host_sound_min_buffer_ms(void)
{
	const char *ms = getenv("BMA_SOUND_MIN_MS");
	return ms ? (unsigned) atoi(ms) : 0;
}

void host_sound_write(const int16_t *samples, unsigned frames)
{
	(void) samples;
	sound_advance();
	if (snd_written > HW_RATE * 2) {
		if (snd_buffered < snd_min_fill) snd_min_fill = snd_buffered;
	}
	snd_buffered += frames;
	snd_written += frames;
	snd_writes++;
	if (snd_written > HW_RATE * 2) {
		if (snd_buffered > snd_max_fill) snd_max_fill = snd_buffered;
	}
}

/* ---- Video ---------------------------------------------------------------- */

static uint8_t *fb;
static int fb_w, fb_h;
static uint32_t palette[256];
static int view_x, view_y, view_w, view_h;

int host_video_init(int width, int height, uint8_t **pixels, int *pitch)
{
	fb_w = width;
	fb_h = height;
	fb = calloc(width, height);
	*pixels = fb;
	*pitch = width;
	return 0;
}

void host_video_set_view(int x, int y, int w, int h, double aspect)
{
	view_x = x; view_y = y; view_w = w; view_h = h;
	fprintf(stderr, "[sim] view %dx%d at %d,%d aspect %.3f\n", w, h, x, y, aspect);
}

void host_video_set_palette(int index, uint32_t rgb) { palette[index] = rgb; }
void host_video_update_palette(void) {}

static void screenshot(const char *name)
{
	FILE *f = fopen(name, "wb");
	int x, y;
	if (!f)
		return;
	fprintf(f, "P6\n%d %d\n255\n", view_w, view_h);
	for (y = view_y; y < view_y + view_h; y++)
		for (x = view_x; x < view_x + view_w; x++) {
			uint32_t c = palette[fb[y * fb_w + x]];
			fputc((c >> 16) & 0xff, f);
			fputc((c >> 8) & 0xff, f);
			fputc(c & 0xff, f);
		}
	fclose(f);
	fprintf(stderr, "[sim] frame %ld: saved %s\n", frame, name);
}

/* ---- Input ---------------------------------------------------------------- */

#define QSIZE 1024
static int q_usage[QSIZE], q_pressed[QSIZE];
static int q_head, q_tail;
static unsigned char key_state[256];
static int pads[HOST_PADS] = {-1, -1, -1, -1};
static uint32_t pad_buttons[HOST_PADS];
static char pad_names[HOST_PADS][64];
static unsigned pad_generation[HOST_PADS];
static struct host_pad_input pad_inputs[HOST_PADS];
static int gpio_joysticks[2] = {0, 0};
/* The mouse moves this much every time it is read, until the script
   changes it. */
static int mouse_dx, mouse_dy;
static unsigned mouse_buttons;

static void push_key(int usage, int pressed)
{
	q_usage[q_head] = usage;
	q_pressed[q_head] = pressed;
	q_head = (q_head + 1) % QSIZE;
}

int host_key_event(int *usage, int *pressed)
{
	tick();
	if (q_tail == q_head)
		return 0;
	*usage = q_usage[q_tail];
	*pressed = q_pressed[q_tail];
	key_state[*usage] = (unsigned char) *pressed;
	q_tail = (q_tail + 1) % QSIZE;
	return 1;
}

int host_key_down(int usage) { return key_state[usage & 0xff]; }

unsigned host_key_modifiers(void)
{
	unsigned m = 0;
	int i;
	for (i = 0; i < 8; i++)
		if (key_state[0xe0 + i])
			m |= 1u << i;
	return m;
}

int host_pad_state(int pad) { return pad >= 0 && pad < HOST_PADS ? pads[pad] : -1; }
uint32_t host_pad_buttons(int pad)
{
	return pad >= 0 && pad < HOST_PADS && pads[pad] >= 0 ? pad_buttons[pad] : 0;
}

int host_pad_input(int pad, struct host_pad_input *input)
{
	if (host_pad_state(pad) < 0)
		return 0;
	*input = pad_inputs[pad];
	input->dpad |= (pads[pad] >> 12) & 0x0f;
	return 1;
}

int host_pad_info(int pad, struct host_pad_info *info)
{
	if (pad < 0 || pad >= HOST_PADS || pads[pad] < 0)
		return 0;
	memset(info, 0, sizeof(*info));
	if (pad_names[pad][0])
		snprintf(info->name, sizeof(info->name), "%s", pad_names[pad]);
	else
		snprintf(info->name, sizeof(info->name), "Gamepad %d", pad + 1);
	info->known = !pad_names[pad][0];
	if (strcmp(pad_names[pad], "8BitDo M30 2.4G") == 0)
		strcpy(info->usb_id, "venca3-24");
	info->button_mask = (info->known ? 0xfff : host_pad_generic_buttons(0xffff))
	                  | pad_buttons[pad];
	info->generation = pad_generation[pad];
	info->axis_mask = pad_inputs[pad].axis_mask;
	info->has_dpad = pad_inputs[pad].has_dpad;
	return 1;
}
int host_gpio_joystick(int port)
{
	return port >= 0 && port < 2 && host_option_int("gpio_joysticks", 0)
	     ? gpio_joysticks[port] : 0;
}

unsigned host_mouse(int *dx, int *dy)
{
	*dx = mouse_dx;
	*dy = mouse_dy;
	return mouse_buttons;
}

/* The USB sticks are the folders usb/, usb2/ and usb3/ in the test's
   directory. BMA_USB=N has the first N plugged in from the start; the
   script's "usb" command plugs one in or pulls it out. */
static unsigned usb_stick[HOST_USB_STICKS];
static unsigned usb_sticks;
static int usb_started;

static void usb_start(void)
{
	const char *env = getenv("BMA_USB");
	int n, count = env ? atoi(env) : 0;
	if (usb_started)
		return;
	usb_started = 1;
	for (n = 0; n < count && n < HOST_USB_STICKS; n++)
		usb_stick[n] = ++usb_sticks;
}

unsigned host_usb_stick(int n)
{
	usb_start();
	return n >= 0 && n < HOST_USB_STICKS ? usb_stick[n] : 0;
}

const char *host_usb_root(int n)
{
	static const char *const root[HOST_USB_STICKS] = {"usb/", "usb2/", "usb3/"};
	return n >= 0 && n < HOST_USB_STICKS ? root[n] : NULL;
}

/* US layout: character to (usage, shift). */
static int char_usage(int c, int *shift)
{
	static const char *row = "1234567890";
	static const char *shifted_row = "!@#$%^&*()";
	static const struct { char c, s; int u; } sym[] = {
		{'-', '_', 0x2d}, {'=', '+', 0x2e}, {'[', '{', 0x2f}, {']', '}', 0x30},
		{'\\', '|', 0x31}, {';', ':', 0x33}, {'\'', '"', 0x34}, {',', '<', 0x36},
		{'.', '>', 0x37}, {'/', '?', 0x38}, {0, 0, 0}
	};
	const char *p;
	int i;
	*shift = 0;
	if (c >= 'a' && c <= 'z') return 0x04 + c - 'a';
	if (c >= 'A' && c <= 'Z') { *shift = 1; return 0x04 + c - 'A'; }
	if (c == ' ') return 0x2c;
	if (c == '\n') return 0x28;
	if ((p = strchr(row, c)) != NULL) return 0x1e + (int) (p - row);
	if ((p = strchr(shifted_row, c)) != NULL) { *shift = 1; return 0x1e + (int) (p - shifted_row); }
	for (i = 0; sym[i].c; i++) {
		if (sym[i].c == c) return sym[i].u;
		if (sym[i].s == c) { *shift = 1; return sym[i].u; }
	}
	return 0;
}

/* Pending typed text: one key down per frame, released the frame after. */
static char typing[1024];
static int typing_pos = -1, typing_up = 0;

static void type_step(void)
{
	int shift, u;
	if (typing_pos < 0)
		return;
	if (typing_up) {
		u = char_usage(typing[typing_pos], &shift);
		push_key(u, 0);
		if (shift) push_key(0xe1, 0);
		typing_up = 0;
		if (typing[++typing_pos] == '\0')
			typing_pos = -1;
		return;
	}
	u = char_usage(typing[typing_pos], &shift);
	if (shift) push_key(0xe1, 1);
	push_key(u, 1);
	typing_up = 1;
}

/* ---- Script ----------------------------------------------------------------- */

static char line[1100];
static int have_line = 0;
static long line_frame = -1;

static void media_result(const char *what, int queued)
{
	fprintf(stderr, "[sim] media request %s: %s\n", what, queued ? "queued" : "busy");
}

/* The ticket of a "media" command waiting for its answer, and the frame
   it was asked in. */
static unsigned media_ticket;
static long media_asked = -1;

/* Prints the record once the emulator has brought it up to date. */
static void print_media(void)
{
	static struct bma_media media;
	static const char *const state[] = {"off", "empty", "in"};
	static const char *const hdd[] = {"off", "mio", "bb"};
	int i;
	if (media_asked < 0 || !bma_media_get(media_ticket, &media))
		return;
	fprintf(stderr, "[sim] media answered %ld frame(s) after it was asked\n", frame - media_asked);
	media_asked = -1;
	for (i = 0; i < BMA_MEDIA_DRIVES; i++)
		fprintf(stderr, "[sim] media D%d: %s %s\n", i + 1, state[media.drive_state[i]], media.drive[i]);
	fprintf(stderr, "[sim] media cart: %d %s|%s\n", media.cart_type, media.cart_description, media.cart);
	fprintf(stderr, "[sim] media cassette: %s\n", media.cassette);
	fprintf(stderr, "[sim] media hdd: %s running %s reboot %d disk %s\n", hdd[media.hdd_interface],
	        hdd[media.hdd_running], media.hdd_reboot, media.hdd_disk);
}

static void run_script(void)
{
	print_media();
	for (;;) {
		char cmd[32];
		int n;
		if (!have_line) {
			if (!fgets(line, sizeof(line), stdin)) {
				line_frame = -1;
				return;
			}
			line[strcspn(line, "\r\n")] = '\0';
			if (line[0] == '#' || line[0] == '\0')
				continue;
			have_line = 1;
			line_frame = atol(line);
		}
		if (frame < line_frame)
			return;
		have_line = 0;
		if (sscanf(line, "%*ld %31s%n", cmd, &n) != 1)
			continue;
		if (strcmp(cmd, "key") == 0) {
			int usage, pressed;
			sscanf(line + n, "%i %d", &usage, &pressed);
			push_key(usage, pressed);
		} else if (strcmp(cmd, "type") == 0) {
			strncpy(typing, line + n + 1, sizeof(typing) - 2);
			/* "\n" in the script means Return */
			{
				char *p;
				while ((p = strstr(typing, "\\n")) != NULL) {
					*p = '\n';
					memmove(p + 1, p + 2, strlen(p + 2) + 1);
				}
			}
			typing_pos = 0;
			typing_up = 0;
		} else if (strcmp(cmd, "pad") == 0) {
			int pad, bits;
			sscanf(line + n, "%d %i", &pad, &bits);
			if (pads[pad] < 0 && bits >= 0) {
				memset(&pad_inputs[pad], 0, sizeof(pad_inputs[pad]));
				pad_generation[pad]++;
			}
			pads[pad] = bits;
			pad_buttons[pad] = bits >= 0 ? bits & 0xff : 0;
		} else if (strcmp(cmd, "padraw") == 0) {
			int pad;
			unsigned bits;
			if (sscanf(line + n, "%d %x", &pad, &bits) != 2 || pad < 0 || pad >= HOST_PADS) {
				fprintf(stderr, "[sim] invalid padraw command: %s\n", line);
				exit(1);
			}
			if (pads[pad] < 0) {
				memset(&pad_inputs[pad], 0, sizeof(pad_inputs[pad]));
				pad_generation[pad]++;
			}
			pad_buttons[pad] = bits & ~(UINT32_C(1) << 12);
			pads[pad] = (pads[pad] > 0 ? pads[pad] & 0xf100 : 0) | (bits & 0xff);
			if (bits & (1u << 8)) pads[pad] |= HOST_PAD_L;
			if (bits & (1u << 9)) pads[pad] |= HOST_PAD_R;
		} else if (strcmp(cmd, "padaxis") == 0) {
			int pad, axis, value, min, max;
			if (sscanf(line + n, "%d %d %d %d %d", &pad, &axis, &value, &min, &max) != 5
			    || pad < 0 || pad >= HOST_PADS || axis < 0 || axis >= HOST_PAD_AXES || min >= max) {
				fprintf(stderr, "[sim] invalid padaxis command: %s\n", line);
				exit(1);
			}
			if (pads[pad] < 0) {
				memset(&pad_inputs[pad], 0, sizeof(pad_inputs[pad]));
				pads[pad] = 0;
				pad_generation[pad]++;
			}
			pad_inputs[pad].axes[axis].value = value;
			pad_inputs[pad].axes[axis].minimum = min;
			pad_inputs[pad].axes[axis].maximum = max;
			pad_inputs[pad].axis_mask |= 1u << axis;
		} else if (strcmp(cmd, "padhat") == 0) {
			int pad, bits;
			if (sscanf(line + n, "%d %i", &pad, &bits) != 2
			    || pad < 0 || pad >= HOST_PADS || bits < -1 || bits > 15) {
				fprintf(stderr, "[sim] invalid padhat command: %s\n", line);
				exit(1);
			}
			if (pads[pad] < 0) {
				memset(&pad_inputs[pad], 0, sizeof(pad_inputs[pad]));
				pads[pad] = 0;
				pad_generation[pad]++;
			}
			pad_inputs[pad].has_dpad = bits >= 0;
			pad_inputs[pad].dpad = bits >= 0 ? bits : 0;
		} else if (strcmp(cmd, "padname") == 0) {
			int pad, offset;
			if (sscanf(line + n, "%d %n", &pad, &offset) != 1 || pad < 0 || pad >= HOST_PADS) {
				fprintf(stderr, "[sim] invalid padname command: %s\n", line);
				exit(1);
			}
			snprintf(pad_names[pad], sizeof(pad_names[pad]), "%s", line + n + offset);
			pad_generation[pad]++;
		} else if (strcmp(cmd, "gpio") == 0) {
			int port, bits;
			if (sscanf(line + n, "%d %i", &port, &bits) != 2 || port < 0 || port >= 2) {
				fprintf(stderr, "[sim] invalid GPIO joystick command: %s\n", line);
				exit(1);
			}
			gpio_joysticks[port] = bits;
		} else if (strcmp(cmd, "mouse") == 0) {
			sscanf(line + n, "%d %d %u", &mouse_dx, &mouse_dy, &mouse_buttons);
		} else if (strcmp(cmd, "usb") == 0) {
			int stick, in;
			if (sscanf(line + n, "%d %d", &stick, &in) != 2 || stick < 1 || stick > HOST_USB_STICKS) {
				fprintf(stderr, "[sim] invalid usb command: %s\n", line);
				exit(1);
			}
			usb_start();
			usb_stick[stick - 1] = in ? ++usb_sticks : 0;
		} else if (strcmp(cmd, "shot") == 0) {
			screenshot(line + n + 1);
		} else if (strcmp(cmd, "webui") == 0) {
			char what[16] = "", path[256] = "";
			int drive = 0;
			sscanf(line + n, "%15s", what);
			if (strcmp(what, "disk") == 0 && sscanf(line + n, "%*s %d %255s", &drive, path) == 2)
				media_result(what, bma_request_disk_insert(drive, path));
			else if (strcmp(what, "diskeject") == 0 && sscanf(line + n, "%*s %d", &drive) == 1)
				media_result(what, bma_request_disk_eject(drive));
			else if (strcmp(what, "diskoff") == 0 && sscanf(line + n, "%*s %d", &drive) == 1)
				media_result(what, bma_request_disk_off(drive));
			else if (strcmp(what, "carteject") == 0)
				media_result(what, bma_request_cart_eject(strstr(line + n, " save") != NULL));
			else if (strcmp(what, "tape") == 0 && sscanf(line + n, "%*s %255s", path) == 1)
				media_result(what, bma_request_tape_insert(path));
			else if (strcmp(what, "tapeeject") == 0)
				media_result(what, bma_request_tape_eject());
			else if (strcmp(what, "start") == 0 && sscanf(line + n, "%*s %255s", path) == 1)
				bma_request_autostart(path, strstr(line + n, " save") != NULL);
			else if (strcmp(what, "hdd") == 0 && sscanf(line + n, "%*s %15s %255s", what, path) >= 1)
				media_result("hdd", bma_request_hard_disk(strcmp(what, "mio") == 0 ? BMA_HDD_MIO
				                                          : strcmp(what, "bb") == 0 ? BMA_HDD_BB
				                                          : BMA_HDD_OFF, path));
			else if (strstr(line + n, "reboot"))
				bma_request_power(0);
			else if (strstr(line + n, "coldstart"))
				bma_request_coldstart();
			else if (strstr(line + n, "capture")) {
				fprintf(stderr, "[sim] screen capture request: %s\n",
				        bma_request_screen_capture() ? "queued" : "busy");
			}
		} else if (strcmp(cmd, "media") == 0) {
			media_ticket = bma_request_media();
			media_asked = frame;
		} else if (strcmp(cmd, "capture-result") == 0) {
			char name[BMA_CAPTURE_FILENAME_MAX];
			enum bma_capture_result result = bma_screen_capture_result(name, strstr(line + n, "timeout") != NULL);
			fprintf(stderr, "[sim] screen capture result: %s\n",
			        result == BMA_CAPTURE_SAVED ? name : result == BMA_CAPTURE_FAILED ? "failed" :
			        result == BMA_CAPTURE_TIMED_OUT ? "timed out" : "pending");
		} else if (strcmp(cmd, "audio") == 0) {
			fprintf(stderr, "[sim] frame %ld: audio written %ld frames in %ld writes, "
			        "queue before write min %.0f, after write max %.0f, underruns %ld\n",
			        frame, snd_written, snd_writes, snd_min_fill, snd_max_fill, snd_underruns);
			fprintf(stderr, "[sim] frame %ld: %ld frames presented\n", frame, presents);
		} else if (strcmp(cmd, "quit") == 0) {
			fprintf(stderr, "[sim] quit at frame %ld (%.2f s)\n", frame, now);
			exit(0);
		}
	}
}

/* The script runs on display frames counted from the virtual clock, so it
   keeps going while the emulator sleeps (in its menus, for example). */
static void tick(void)
{
	long f = (long) (now * refresh + 1e-6);
	while (frame < f) {
		frame++;
		type_step();
		run_script();
	}
	if (frame > 2000000)
		exit(1);
}

void host_video_present(int wait_vsync)
{
	presents++;
	if (refresh_later > 0 && frame == 30)
		refresh = refresh_later;
	if (wait_vsync) {
		/* Wait for the next vertical blank of the virtual display. */
		double period = 1.0 / refresh;
		now = ((long) (now / period + 1e-6) + 1) * period;
	} else {
		now += 1e-4;
	}
	tick();
}

/* ---- System ----------------------------------------------------------------- */

void host_reboot(void)
{
	fprintf(stderr, "[sim] reboot requested at frame %ld\n", frame);
	exit(0);
}

void host_power_off(void)
{
	fprintf(stderr, "[sim] power off requested at frame %ld\n", frame);
	exit(0);
}

int host_network_address(char *address, unsigned size)
{
	const char *ip = getenv("BMA_IP");
	if (ip == NULL || frame < 100)
		return 0;
	snprintf(address, size, "%s", ip);
	return 1;
}

void host_network_status(char *text, unsigned size)
{
	char ip[32];
	if (host_network_address(ip, sizeof(ip)))
		snprintf(text, size, "Wi-Fi %s", ip);
	else
		snprintf(text, size, "Off");
}

/* Simulate a failed first sync and a successful manual retry. */
static double clock_requested = -1;
static double clock_set = -1;

enum host_clock_state host_clock_status(int *minute, unsigned *retry)
{
	*minute = -1;
	*retry = 0;
	if (getenv("BMA_IP") == NULL)
		return HOST_CLOCK_OFF;
	if (clock_requested >= 0 && now >= clock_requested + 1 && clock_set < 0)
		clock_set = clock_requested + 1;
	if (clock_set >= 0)
		*minute = (21 * 60 + 42 + (unsigned)(now - clock_set) / 60) % 1440;
	if (clock_requested < 0)
		*retry = 300;
	else if (now < clock_requested + 1)
		return HOST_CLOCK_SYNCING;
	return HOST_CLOCK_IDLE;
}

void host_clock_sync(void)
{
	clock_requested = now;
	fprintf(stderr, "[sim] manual clock sync\n");
}

/* BMA_FUJINET_REPLY supplies a page or a BBS greeting without a network. */
static const char *fuji_reply;
static long fuji_ready;
static int fuji_stream;

int host_fujinet_open(const char *url)
{
	fuji_reply = getenv("BMA_FUJINET_REPLY");
	fprintf(stderr, "[sim] FujiNet open %s\n", url);
	fuji_ready = frame + 1;
	fuji_stream = strncasecmp(url, "telnet://", 9) == 0 || strncasecmp(url, "tcp://", 6) == 0;
	return fuji_reply != NULL;
}

int host_fujinet_status(unsigned *available)
{
	*available = 0;
	if (fuji_reply == NULL)
		return HOST_FUJINET_CLOSED;
	if (frame < fuji_ready)
		return HOST_FUJINET_CONNECTING;
	*available = (unsigned) strlen(fuji_reply);
	return *available || fuji_stream ? HOST_FUJINET_CONNECTED : HOST_FUJINET_EOF;
}

unsigned host_fujinet_read(uint8_t *data, unsigned size)
{
	unsigned available;
	host_fujinet_status(&available);
	if (size > available)
		size = available;
	if (size) {
		memcpy(data, fuji_reply, size);
		fuji_reply += size;
		fprintf(stderr, "[sim] FujiNet read %u bytes\n", size);
	}
	return size;
}

unsigned host_fujinet_write(const uint8_t *data, unsigned size)
{
	if (!fuji_stream || fuji_reply == NULL || frame < fuji_ready)
		return 0;
	fprintf(stderr, "[sim] FujiNet sent %.*s\n", (int) size, (const char *)data);
	return size;
}

void host_fujinet_close(void)
{
	fuji_reply = NULL;
}

/* No network: every call fails. */
int host_modem_dial(const char *host, unsigned port)
{
	(void) host;
	(void) port;
	return 0;
}

void host_modem_hang_up(void) {}
int host_modem_state(void) { return HOST_MODEM_IDLE; }

unsigned host_modem_send(const uint8_t *data, unsigned length)
{
	(void) data;
	(void) length;
	return 0;
}

unsigned host_modem_receive(uint8_t *data, unsigned size)
{
	(void) data;
	(void) size;
	return 0;
}

/* BMA_WIFI=1 pretends Wi-Fi is running, with a few networks around. */
int host_wifi_scan(struct host_wifi_ap *aps, int max)
{
	static const struct host_wifi_ap found[] = {
		{"CoffeeShop", -71, 0},
		{"StdWiFiPoint", -48, 1},
		{"A very long network name, 32 ch", -80, 1},
		{"KåfféØst", -60, 0},
	};
	int i, n = (int) (sizeof(found) / sizeof(found[0]));
	if (getenv("BMA_WIFI") == NULL)
		return -1;
	for (i = 0; i < n && i < max; i++)
		aps[i] = found[i];
	return i;
}

const char *host_model_name(void)
{
	return "Host simulator";
}

void host_display_size(int *width, int *height)
{
	*width = 1280;
	*height = 720;
}

int host_display_match_rate(double fps)
{
	(void) fps;
	return 0;
}

/* As the Pi 0 to 3 unless BMA_DISPLAY_CAPS gives HOST_DISPLAY_* bits. */
int host_display_caps(void)
{
	const char *caps = getenv("BMA_DISPLAY_CAPS");
	return caps != NULL ? atoi(caps) : HOST_DISPLAY_CONFIG | HOST_DISPLAY_COMPOSITE;
}

void host_first_picture(void) {}

void host_log(const char *message)
{
	fprintf(stderr, "[log] %s\n", message);
}

static int log_destination = HOST_LOG_OFF;

int host_log_destination(void)
{
	return log_destination;
}

int host_set_log_destination(int destination)
{
	static const char *const names[] = {"off", "uart", "file"};
	fprintf(stderr, "[sim] logging: %s\n", names[destination]);
	log_destination = destination;
	return 1;
}

extern void bma800xl_main(void);

static const char *const profile_files[] = {OPTIONS_SETTINGS_FILE, "atari800.cfg", 0};
static const ProfilesConfig profiles_config = {profile_files};

int main(void)
{
	profiles_boot_init(&profiles_config);
	fprintf(stderr, "[sim] Profile: %s\n", profiles_running()->name);
	if (*profiles_boot_message())
		fprintf(stderr, "[sim] %s\n", profiles_boot_message());

	const char *r = getenv("BMA_REFRESH");
	if (r)
		refresh = atof(r);
	r = getenv("BMA_REFRESH_LATER");
	if (r)
		refresh_later = atof(r);
	bma800xl_main();
	return 0;
}
