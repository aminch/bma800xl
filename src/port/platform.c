/*
 * platform.c - atari800 platform layer for BMA800XL.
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
 * Implements the PLATFORM_* interface (see atari800's platform.h) on top of
 * the Circle kernel services in src/host.h, and runs the emulator's main
 * loop. Keyboard and joystick input are in keyboard.c.
 *
 * Timing: when the display refreshes at (close to) the emulated machine's
 * frame rate, every emulated frame is shown on its own display refresh and
 * the emulator waits for vertical blank instead of a timer. Scrolling is
 * then perfectly smooth. The sound is generated at a rate scaled by the
 * small difference between the two frame rates so the audio buffer neither
 * fills up nor runs dry. Otherwise atari800's own timer based pacing is used.
 */

#include "config.h"

#include <dirent.h>
#include <errno.h>
#include <math.h>
#include <png.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

#include "afile.h"
#include "akey.h"
#include "atari.h"
#include "cartridge.h"
#include "cassette.h"
#include "colours.h"
#include "cpu.h"
#include "input.h"
#include "log.h"
#include "memory.h"
#include "monitor.h"
#include "pbi_bb.h"
#include "pbi_mio.h"
#include "platform.h"
#include "screen.h"
#include "sio.h"
#include "sound.h"
#include "ui.h"
#include "ui_basic.h"
#include "util.h"

#include "../host.h"
#include "../update/update.h"
#include "bma800xl.h"
#include "fujinet.h"
#include "media_request.h"
#include "screen_capture_request.h"

/* On-screen message (see below). */
static int message_frames;
static void draw_message(void);
static char capture_message[BMA_CAPTURE_LABEL_MAX + 24];
static double capture_message_until;
static void present_capture_message(int wait);

/* ---- Display --------------------------------------------------------------- */

/* How much of the Atari's 384x240 screen is shown. */
enum {
	VIEW_PLAYFIELD = 0,   /* 320x192, no border */
	VIEW_NORMAL = 1,      /* 336x240, atari800's default */
	VIEW_FULL = 2         /* 384x240, everything */
};
enum { PLAYFIELD_WIDTH = 320, PLAYFIELD_TOP = 24, PLAYFIELD_HEIGHT = 192 };

static int view_mode = VIEW_NORMAL;
static uint8_t *fb_pixels = NULL;
static int fb_pitch = 0;
static int draw_direct = FALSE;     /* atari800 draws straight into fb_pixels */

static double refresh_rate = 0.0;   /* measured display refresh, Hz */
static int vsync_lock = FALSE;      /* pace emulation by the display */
static int vsync_tv_mode = -1;      /* TV mode vsync_lock was decided for */

static void apply_view(void)
{
	int x, y, w, h;
	/* Pixel aspect ratio: atari800's 336x240 view fills a 4:3 screen. */
	double par = (4.0 / 3.0) / (336.0 / 240.0);
	double aspect;

	switch (view_mode) {
	case VIEW_PLAYFIELD:
		x = (Screen_WIDTH - PLAYFIELD_WIDTH) / 2;
		y = PLAYFIELD_TOP; w = PLAYFIELD_WIDTH; h = PLAYFIELD_HEIGHT;
		break;
	case VIEW_FULL:
		x = 0; y = 0; w = Screen_WIDTH; h = Screen_HEIGHT;
		break;
	case VIEW_NORMAL:
	default:
		x = 24; y = 0; w = 336; h = Screen_HEIGHT;
		break;
	}
	aspect = w * par / h * host_option_double("aspect", 1.0);
	host_video_set_view(x, y, w, h, aspect);
}

/* border=normal|none|full */
static void read_border_setting(void)
{
	const char *border = host_option("border", "normal");
	if (strcmp(border, "none") == 0)
		view_mode = VIEW_PLAYFIELD;
	else if (strcmp(border, "full") == 0)
		view_mode = VIEW_FULL;
	else
		view_mode = VIEW_NORMAL;
}

static double atari_fps(void)
{
	return Atari800_tv_mode == Atari800_TV_PAL ? Atari800_FPS_PAL : Atari800_FPS_NTSC;
}

/* atari800's crash menu ("The Atari computer has crashed") is only on the
   screen. The CPU opens it through UI_Run, which calls the UI driver's fInit
   first: that is where the crash is written to the log, with the registers,
   the code around it and the disks in use. */
static UI_tDriver crash_logging_driver;

static void crash_logging_init(void)
{
	if (UI_crash_code >= 0) {
		char msg[96];
		int len, i;
		snprintf(msg, sizeof(msg), "Atari crashed: code $%02X (CIM) at $%04X",
		         UI_crash_code, UI_crash_address);
		host_log(msg);
		snprintf(msg, sizeof(msg), "  A=%02X X=%02X Y=%02X S=%02X P=%02X",
		         CPU_regA, CPU_regX, CPU_regY, CPU_regS, CPU_regP);
		host_log(msg);
		len = snprintf(msg, sizeof(msg), "  $%04X:", (UWORD) (UI_crash_address - 8));
		for (i = -8; i < 8; i++)
			len += snprintf(msg + len, sizeof(msg) - len, " %02X",
			                MEMORY_SafeGetByte((UWORD) (UI_crash_address + i)));
		host_log(msg);
		for (i = 0; i < SIO_MAX_DRIVES; i++) {
			if (SIO_drive_status[i] == SIO_OFF || SIO_drive_status[i] == SIO_NO_DISK)
				continue;
			snprintf(msg, sizeof(msg), "  D%d: %.80s", i + 1, SIO_filename[i]);
			host_log(msg);
		}
	}
	UI_BASIC_driver.fInit();
}

/* Times a few vertical blanks to find the display's refresh rate. */
static void measure_refresh_rate(void)
{
	enum { SKIP = 3, COUNT = 12 };
	double start = 0.0;
	int i;
	for (i = 0; i < SKIP + COUNT; i++) {
		host_video_present(TRUE);
		if (i == SKIP - 1)
			start = host_time();
	}
	refresh_rate = COUNT / (host_time() - start);
	{
		char msg[64];
		snprintf(msg, sizeof(msg), "Display refresh rate: %.3f Hz", refresh_rate);
		host_log(msg);
	}
}

static int refresh_refined = FALSE;

#if !defined(RASPPI) || RASPPI != 1
static double vbl_window_start = 0.0;
static double vbl_last = 0.0;
static long vbl_count = 0;

static void track_refresh_rate(void)
{
	double t = host_time();
	double period = 1.0 / refresh_rate;

	if (vbl_count == 0 || t - vbl_last > 1.5 * period || t - vbl_last < 0.5 * period) {
		/* A missed or doubled vertical blank: start a new window. */
		vbl_window_start = t;
		vbl_count = 0;
	}
	vbl_last = t;
	vbl_count++;
}
#endif

static void reset_refresh_tracking(void)
{
	refresh_refined = FALSE;
#if !defined(RASPPI) || RASPPI != 1
	vbl_count = 0;
#endif
}

/* Returns TRUE when a better refresh rate is known and the sound rate should
   be recalculated. */
static int refine_refresh_rate(void)
{
	double measured;
#if defined(RASPPI) && RASPPI == 1
	if (refresh_refined)
		return FALSE;
	measured = host_display_vblank_rate(refresh_rate);
	if (measured <= 0.0)
		return FALSE;
#else
	if (vbl_count < 200)
		return FALSE;
	measured = (vbl_count - 1) / (vbl_last - vbl_window_start);
	/* First refinement after about four seconds; later ones only when the
	   sound is paused anyway (in the menus) and the figure has moved. */
	if (refresh_refined && !(UI_is_active && fabs(measured / refresh_rate - 1.0) > 2e-5))
		return FALSE;
	if (refresh_refined && vbl_count < 1000)
		return FALSE;
#endif
	Log_print("BMA800XL: display refresh rate %.4f Hz", measured);
	refresh_rate = measured;
	refresh_refined = TRUE;
	return TRUE;
}

/* A 50 Hz display for PAL or 60 Hz for NTSC; anything else would run the
   machine noticeably too fast or slow if frames were locked to it. */
int BMA_DisplayMatchesAtari(void)
{
	double ratio = refresh_rate / atari_fps();
	return ratio > 0.98 && ratio < 1.02;
}

static void update_sync_mode(void)
{
	const char *mode = host_option("vsync", "auto");

	if (strcmp(mode, "off") == 0 || strcmp(mode, "0") == 0)
		vsync_lock = FALSE;
	else if (strcmp(mode, "on") == 0 || strcmp(mode, "1") == 0)
		vsync_lock = TRUE;
	else
		vsync_lock = BMA_DisplayMatchesAtari();
	vsync_tv_mode = Atari800_tv_mode;

#if defined(RASPPI) && RASPPI == 1
	if (!vsync_lock)
		host_display_vblank_rate(0.0);
#endif
	Log_print("%s: display %.2f Hz, Atari %.2f Hz, %s",
	          "BMA800XL", refresh_rate, atari_fps(),
	          vsync_lock ? "synchronised to display" : "timer paced");
}

void PLATFORM_PaletteUpdate(void)
{
	int i;
	for (i = 0; i < 256; i++)
		host_video_set_palette(i, (uint32_t) Colours_table[i] & 0xffffff);
	host_video_update_palette();
}

/* ---- Sound ------------------------------------------------------------------ */

static int sound_paused = TRUE;
static int sound_channels = 1;
static unsigned sound_hw_rate = 0;
static const int16_t silence[2048 * 2];

static void feed_silence(void);

int PLATFORM_SoundSetup(Sound_setup_t *setup)
{
	unsigned buffer_ms = setup->buffer_ms ? setup->buffer_ms
	                     : (unsigned) host_option_int("audio_buffer_ms", 40);
	unsigned frames;

	unsigned min_ms = host_sound_min_buffer_ms();

	if (buffer_ms < 10)
		buffer_ms = 10;
	if (buffer_ms < min_ms) {
		static unsigned logged;
		if (logged != buffer_ms) {
			char msg[80];
			snprintf(msg, sizeof(msg), "Sound buffer %u ms is too short on this Pi; using %u ms",
			         buffer_ms, min_ms);
			host_log(msg);
			logged = buffer_ms;
		}
		buffer_ms = min_ms;
	}
	if (setup->channels < 1)
		setup->channels = 1;
	if (setup->channels > 2)
		setup->channels = 2;
	setup->sample_size = 2;

	frames = 44100 * buffer_ms / 1000;
	sound_hw_rate = host_sound_open(44100, setup->channels, frames);
	if (sound_hw_rate == 0)
		return FALSE;
	sound_channels = setup->channels;

	/* When the frame rate follows the display, generate audio at the rate
	   that keeps up with the display (see the top of this file). */
	setup->freq = sound_hw_rate;
	if (vsync_lock)
		setup->freq = (unsigned) (sound_hw_rate * atari_fps() / refresh_rate + 0.5);
	setup->buffer_frames = setup->freq * buffer_ms / 1000;
	sound_paused = TRUE;
	return TRUE;
}

void PLATFORM_SoundExit(void)
{
	host_sound_close();
}

void PLATFORM_SoundPause(void)
{
	sound_paused = TRUE;
	feed_silence();
}

void PLATFORM_SoundContinue(void)
{
	sound_paused = FALSE;
}

unsigned int PLATFORM_SoundAvailable(void)
{
	/* Let the VideoCore tell us how much it has played. */
	host_yield();
	return host_sound_free_frames() * sound_channels * 2;
}

void PLATFORM_SoundWrite(UBYTE const *buffer, unsigned int size)
{
	host_sound_write((const int16_t *) buffer, size / (sound_channels * 2));
}

/* Keeps the audio output fed with silence while emulation is paused, so it
   restarts cleanly. */
static void feed_silence(void)
{
	unsigned frames;
	if (sound_hw_rate == 0)
		return;
	frames = host_sound_free_frames();
	if (frames > 2048)
		frames = 2048;
	if (frames > 0)
		host_sound_write(silence, frames);
}

/* ---- Time ------------------------------------------------------------------- */

/* atari800's clock: real time plus the sleeps it asked for that were
   skipped. Atari800_Sync() moves its target on by one Atari frame (which
   its sound speed adjustment can stretch by 5%) every frame, and only
   catches up when it falls behind, never when it gets ahead. With the
   display doing the pacing its sleeps are skipped, so against real time it
   would drift ahead, by a minute or more in a long session, and the first
   sleep in a menu would then wait for all of it. Counting the skipped
   sleeps keeps the two together. */
static double skipped_sleep = 0.0;
#define MAX_SLEEP 0.25

double PLATFORM_Time(void)
{
	return host_time() + skipped_sleep;
}

void PLATFORM_Sleep(double s)
{
	/* With the emulation locked to the display, the wait for vertical blank
	   does the pacing; atari800's timer would only make frames late. */
	if (s <= 0.0 || (vsync_lock && !UI_is_active && !Atari800_turbo)) {
		if (s > 0.0)
			skipped_sleep += s;
		host_yield();
		return;
	}
	/* No wait atari800 asks for is ever this long (a frame is 20 ms). If it
	   does, its clock has got ahead of real time somehow: move it on rather
	   than leave the menus deaf until real time catches up. */
	if (s > MAX_SLEEP) {
		char msg[64];
		snprintf(msg, sizeof(msg), "atari800's clock was %.2f s ahead; moved on", s);
		host_log(msg);
		skipped_sleep += s - MAX_SLEEP;
		s = MAX_SLEEP;
	}
	host_sleep_us((unsigned) (s * 1000000.0));
	/* Menus wait here between key presses without drawing frames. */
	if (sound_paused)
		feed_silence();
}

/* ---- Screen ----------------------------------------------------------------- */

/* Reopens the sound output after the sound rate has changed. */
static void restart_sound(void)
{
	if (Sound_enabled) {
		Sound_Setup();
		if (!UI_is_active)
			Sound_Continue();
	}
}

void PLATFORM_DisplayScreen(void)
{
	int wait;

	if (Atari800_tv_mode != vsync_tv_mode) {
		/* PAL/NTSC changed: the frame rate and the sound rate follow, and
		   the display too where the host can change its mode. */
		if (host_display_match_rate(atari_fps())) {
			measure_refresh_rate();
			reset_refresh_tracking();
		}
		update_sync_mode();
		restart_sound();
	} else if (vsync_lock && refine_refresh_rate()) {
		restart_sound();
	}

	int show_capture = !UI_is_active && capture_message_until > 0 &&
	                   host_time() < capture_message_until;
	if (!show_capture && message_frames > 0 && !UI_is_active) {
		message_frames--;
		draw_message();
	}

	if (!draw_direct) {
		const UBYTE *src = (const UBYTE *) Screen_atari;
		uint8_t *dst = fb_pixels;
		int y;
		for (y = 0; y < Screen_HEIGHT; y++) {
			memcpy(dst, src, Screen_WIDTH);
			src += Screen_WIDTH;
			dst += fb_pitch;
		}
	}

	if (sound_paused)
		feed_silence();

	wait = !Atari800_turbo && (vsync_lock || UI_is_active);
	if (show_capture)
		present_capture_message(wait);
	else
		host_video_present(wait);
#if !defined(RASPPI) || RASPPI != 1
	if (wait)
		track_refresh_rate();
#endif
}

/* ---- Files ------------------------------------------------------------------ */

/* atari800 writes to disk images without flushing them, and the SD card's
   file system caches what it can. Since the Pi can be switched off at any
   time, push everything out to the card once a second. Files that have not
   been written to cost almost nothing. */
static void sync_files(void)
{
	int fd;
	fflush(NULL);
	for (fd = 3; fd < 20; fd++)
		fsync(fd);
}

/* ---- USB sticks ------------------------------------------------------------- */

static const char *sd_root(void);

/* The sticks the media were loaded from, as host_usb_stick() numbers them. */
static unsigned usb_stick[HOST_USB_STICKS];

/* The file selector's names for the drives. */
static const char *const usb_drive_name[HOST_USB_STICKS] = {"[USB:]", "[USB2:]", "[USB3:]"};

static int on_usb_stick(int n, const char *path)
{
	const char *root = host_usb_root(n);
	return strncasecmp(path, root, strlen(root)) == 0;
}

static void read_usb_sticks(void)
{
	int n;
	for (n = 0; n < HOST_USB_STICKS; n++)
		usb_stick[n] = host_usb_stick(n);
}

/* Disk and cassette images are read from their files while they are in;
   when the stick they are on is pulled out or swapped, they are ejected.
   Cartridges are loaded into memory and stay. */
static void check_usb_sticks(void)
{
	int n, i;

	for (n = 0; n < HOST_USB_STICKS; n++) {
		unsigned stick = host_usb_stick(n);
		if (stick == usb_stick[n])
			continue;
		if (usb_stick[n] != 0) {
			for (i = 0; i < SIO_MAX_DRIVES; i++) {
				if ((SIO_drive_status[i] == SIO_READ_ONLY || SIO_drive_status[i] == SIO_READ_WRITE)
				    && on_usb_stick(n, SIO_filename[i])) {
					Log_print("USB stick %s removed: D%d: ejected", host_usb_root(n), i + 1);
					SIO_Dismount(i + 1);
				}
			}
			if (CASSETTE_status != CASSETTE_STATUS_NONE && on_usb_stick(n, CASSETTE_filename)) {
				Log_print("USB stick %s removed: cassette ejected", host_usb_root(n));
				CASSETTE_Remove();
			}
		}
		usb_stick[n] = stick;
	}
}

/* ---- File selector ---------------------------------------------------------- */

/* atari800's file selector (src/patches/atari800_ui_basic_drives.diff):
   folders have a "[..]" entry and, while a stick is plugged in, a
   "[Drives]" entry for a page listing the drives, which is also the page
   above a drive's root. */

/* The drive page's directory name, which no file system path can be. */
#define DRIVES_PAGE "<drives>"

/* The same directory, ignoring case and trailing slashes. */
static int same_dir(const char *a, const char *b)
{
	size_t la = strlen(a), lb = strlen(b);
	while (la > 1 && a[la - 1] == '/')
		la--;
	while (lb > 1 && b[lb - 1] == '/')
		lb--;
	return la == lb && strncasecmp(a, b, la) == 0;
}

/* The drive page's entry for DIR when it is a drive's root, or NULL. */
static const char *root_drive(const char *dir)
{
	char cwd[FILENAME_MAX];
	int n;

	if (same_dir(dir, sd_root()) || same_dir(dir, "/") || same_dir(dir, "SD:/")
	    || (getcwd(cwd, sizeof(cwd)) != NULL && same_dir(dir, cwd)))
		return "[SD:]";
	for (n = 0; n < HOST_USB_STICKS; n++)
		if (same_dir(dir, host_usb_root(n)))
			return usb_drive_name[n];
	return NULL;
}

static int any_usb_stick(void)
{
	int n;
	for (n = 0; n < HOST_USB_STICKS; n++)
		if (host_usb_stick(n) != 0)
			return TRUE;
	return FALSE;
}

const char *BMA_FileDrivesPage(void)
{
	return DRIVES_PAGE;
}

int BMA_FileIsDrives(const char *dir)
{
	return strcmp(dir, DRIVES_PAGE) == 0;
}

/* [SD:], then the sticks plugged in. */
const char *BMA_FileDrive(int i)
{
	int n;

	if (i == 0)
		return "[SD:]";
	for (n = 0; n < HOST_USB_STICKS; n++)
		if (host_usb_stick(n) != 0 && --i == 0)
			return usb_drive_name[n];
	return NULL;
}

const char *BMA_FileDriveDir(const char *name)
{
	int n;

	if (strcmp(name, "[SD:]") == 0)
		return sd_root();
	for (n = 0; n < HOST_USB_STICKS; n++)
		if (strcmp(name, usb_drive_name[n]) == 0)
			return host_usb_root(n);
	return NULL;
}

/* The folder above DIR in PARENT, and DIR's name in it in NAME (both
   FILENAME_MAX). A drive's root has the drive page above it while a stick
   is plugged in. Returns FALSE if there is nothing above. */
int BMA_FileParent(const char *dir, char *parent, char *name)
{
	const char *drive;
	size_t len;

	if (BMA_FileIsDrives(dir))
		return FALSE;
	drive = root_drive(dir);
	if (drive != NULL) {
		if (!any_usb_stick())
			return FALSE;
		/* "[USB:]" without its brackets */
		len = strlen(drive) - 2;
		memcpy(name, drive + 1, len);
		name[len] = '\0';
		strcpy(parent, DRIVES_PAGE);
		return TRUE;
	}
	Util_splitpath(dir, parent, name);
	return parent[0] != '\0';
}

/* The title: the folder with its drive ("SD:/games"), or "Drives". */
const char *BMA_FileTitle(const char *dir)
{
	static char title[FILENAME_MAX];

	if (BMA_FileIsDrives(dir))
		return "Drives";
	if (root_drive(dir) != NULL && strcmp(root_drive(dir), "[SD:]") == 0)
		return "SD:/";
	if (dir[0] == '/' && strcmp(sd_root(), "/") == 0) {
		snprintf(title, sizeof(title), "SD:%s", dir);
		return title;
	}
	return dir;
}

/* ---- Configuration ---------------------------------------------------------- */

void PLATFORM_ConfigInit(void)
{
	view_mode = VIEW_NORMAL;
	FujiNet_enabled = FALSE;
	/* Start in BASIC, like a real 800XL. Hold Option (F2) while booting a
	   game that needs BASIC off, or turn it off in System Settings. */
	Atari800_disable_basic = FALSE;
}

int PLATFORM_Configure(char *option, char *parameters)
{
	if (strcmp(option, "FUJINET_N1") == 0) {
		FujiNet_enabled = Util_sscanbool(parameters) == 1;
		return TRUE;
	}
	/* Older versions kept these in atari800.cfg. They are BMA800XL
	   settings now, in bma800xl.cfg; skip them quietly. */
	return strcmp(option, "BMA800XL_BORDER") == 0
	    || strcmp(option, "BMA800XL_KEYPAD_JOYSTICK") == 0
	    || strcmp(option, "BMA800XL_ARROW_JOYSTICK") == 0;
}

void PLATFORM_ConfigSave(FILE *fp)
{
	fprintf(fp, "FUJINET_N1=%d\n", FujiNet_enabled);
}

/* ---- Requests from the web UI ----------------------------------------------- */

/* The web UI's server runs as a Circle task, which only runs when the
   emulator yields, so these are only ever set between emulation steps. They
   are acted on after the current frame, or, while a menu is open, by
   BMA_MenuRequests(). */
static volatile int request_power = -1;   /* 0 reboot, 1 power off */
static volatile int request_coldstart = FALSE;
static volatile int request_autostart = FALSE;
static char autostart_path[FILENAME_MAX];

enum {
	CAPTURE_IDLE, CAPTURE_QUEUED, CAPTURE_SAVING, CAPTURE_SAVED,
	CAPTURE_FAILED, CAPTURE_ABANDONED
};
static int web_capture_state;
static char web_capture_name[BMA_CAPTURE_FILENAME_MAX];

static int change_capture_state(int from, int to)
{
	return __atomic_compare_exchange_n(&web_capture_state, &from, to, FALSE,
	                                   __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE);
}

int bma_request_screen_capture(void)
{
	return change_capture_state(CAPTURE_IDLE, CAPTURE_QUEUED);
}

enum bma_capture_result bma_screen_capture_result(char name[BMA_CAPTURE_FILENAME_MAX], int timeout)
{
	for (;;) {
		int state = __atomic_load_n(&web_capture_state, __ATOMIC_ACQUIRE);
		if (state == CAPTURE_SAVED || state == CAPTURE_FAILED) {
			if (state == CAPTURE_SAVED)
				strcpy(name, web_capture_name);
			__atomic_store_n(&web_capture_state, CAPTURE_IDLE, __ATOMIC_RELEASE);
			return state == CAPTURE_SAVED ? BMA_CAPTURE_SAVED : BMA_CAPTURE_FAILED;
		}
		if (!timeout)
			return BMA_CAPTURE_PENDING;
		if (state == CAPTURE_IDLE || state == CAPTURE_ABANDONED ||
		    (state == CAPTURE_QUEUED && change_capture_state(state, CAPTURE_IDLE)) ||
		    (state == CAPTURE_SAVING && change_capture_state(state, CAPTURE_ABANDONED)))
			return BMA_CAPTURE_TIMED_OUT;
	}
}

void bma_request_power(int power_off)
{
	request_power = power_off ? 1 : 0;
}

void bma_request_coldstart(void)
{
	request_coldstart = TRUE;
}

/* Name kept from BMC64, whose web UI code calls it. */
void emu_autostart_interrupt(const char *path)
{
	Util_strlcpy(autostart_path, path, sizeof(autostart_path));
	request_autostart = TRUE;
}

/* ---- Media requests from the web UI (media_request.h) ---------------------- */

#if SIO_MAX_DRIVES != BMA_MEDIA_DRIVES
#error "BMA_MEDIA_DRIVES must match atari800's SIO_MAX_DRIVES"
#endif

enum { MEDIA_DISK_INSERT, MEDIA_DISK_EJECT, MEDIA_CART_EJECT, MEDIA_TAPE_INSERT, MEDIA_TAPE_EJECT };

struct media_request {
	int what;
	int drive;
	char path[BMA_MEDIA_PATH_MAX];
};

/* A ring with one writer, the web UI's server (its tasks run one at a time
   on core 0), and one reader, the emulator. The counters only go up. */
static struct media_request media_queue[BMA_MEDIA_QUEUE];
static unsigned media_queued;
static unsigned media_done;

/* What bma_media_get() reports: brought up to date by the emulator when
   the web UI asks, copied out under media_lock by the web UI. Tickets count
   the refreshes asked for and done; they only go up. */
static struct bma_media media_shown;
static int media_lock;
static unsigned media_wanted;
static unsigned media_filled;

static int queue_media(int what, int drive, const char *path)
{
	unsigned queued = __atomic_load_n(&media_queued, __ATOMIC_RELAXED);
	struct media_request *request;

	if (queued - __atomic_load_n(&media_done, __ATOMIC_ACQUIRE) >= BMA_MEDIA_QUEUE)
		return FALSE;
	request = &media_queue[queued % BMA_MEDIA_QUEUE];
	request->what = what;
	request->drive = drive;
	Util_strlcpy(request->path, path != NULL ? path : "", sizeof(request->path));
	__atomic_store_n(&media_queued, queued + 1, __ATOMIC_RELEASE);
	return TRUE;
}

int bma_request_disk_insert(int drive, const char *path)
{
	return drive >= 1 && drive <= BMA_MEDIA_DRIVES && queue_media(MEDIA_DISK_INSERT, drive, path);
}

int bma_request_disk_eject(int drive)
{
	return drive >= 1 && drive <= BMA_MEDIA_DRIVES && queue_media(MEDIA_DISK_EJECT, drive, NULL);
}

int bma_request_cart_eject(void)
{
	return queue_media(MEDIA_CART_EJECT, 0, NULL);
}

int bma_request_tape_insert(const char *path)
{
	return queue_media(MEDIA_TAPE_INSERT, 0, path);
}

int bma_request_tape_eject(void)
{
	return queue_media(MEDIA_TAPE_EJECT, 0, NULL);
}

static void lock_media(void)
{
	while (__atomic_exchange_n(&media_lock, 1, __ATOMIC_ACQUIRE))
		;
}

static void unlock_media(void)
{
	__atomic_store_n(&media_lock, 0, __ATOMIC_RELEASE);
}

unsigned bma_request_media(void)
{
	return __atomic_add_fetch(&media_wanted, 1, __ATOMIC_ACQ_REL);
}

/* Copies each path only as far as it goes. */
int bma_media_get(unsigned ticket, struct bma_media *media)
{
	int filled = (int) (__atomic_load_n(&media_filled, __ATOMIC_ACQUIRE) - ticket) >= 0;
	int i;

	lock_media();
	for (i = 0; i < BMA_MEDIA_DRIVES; i++) {
		media->drive_state[i] = media_shown.drive_state[i];
		Util_strlcpy(media->drive[i], media_shown.drive[i], sizeof(media->drive[i]));
	}
	media->cart_type = media_shown.cart_type;
	Util_strlcpy(media->cart_description, media_shown.cart_description, sizeof(media->cart_description));
	Util_strlcpy(media->cart, media_shown.cart, sizeof(media->cart));
	Util_strlcpy(media->cassette, media_shown.cassette, sizeof(media->cassette));
	unlock_media();
	return filled;
}

static int disk_in(int i)
{
	return SIO_drive_status[i] == SIO_READ_ONLY || SIO_drive_status[i] == SIO_READ_WRITE;
}

/* Brings media_shown up to date. Only the emulator writes it, so it is
   compared without the lock, and the lock is only taken to change a field
   that differs. */
static void update_media(void)
{
	int type = CARTRIDGE_main.type;
	const char *path;
	int i;

	for (i = 0; i < BMA_MEDIA_DRIVES; i++) {
		int state = SIO_drive_status[i] == SIO_OFF ? BMA_DRIVE_OFF
		          : disk_in(i) ? BMA_DRIVE_INSERTED : BMA_DRIVE_EMPTY;
		path = disk_in(i) ? SIO_filename[i] : "";
		if (state != media_shown.drive_state[i] || strcmp(path, media_shown.drive[i]) != 0) {
			lock_media();
			media_shown.drive_state[i] = state;
			Util_strlcpy(media_shown.drive[i], path, sizeof(media_shown.drive[i]));
			unlock_media();
		}
	}

	if (type <= CARTRIDGE_NONE || type >= CARTRIDGE_TYPE_COUNT)
		type = CARTRIDGE_NONE;
	path = type != CARTRIDGE_NONE ? CARTRIDGE_main.filename : "";
	if (type != media_shown.cart_type || strcmp(path, media_shown.cart) != 0) {
		lock_media();
		media_shown.cart_type = type;
		Util_strlcpy(media_shown.cart_description,
		             type != CARTRIDGE_NONE && CARTRIDGES[type].description != NULL
		             ? CARTRIDGES[type].description : "",
		             sizeof(media_shown.cart_description));
		Util_strlcpy(media_shown.cart, path, sizeof(media_shown.cart));
		unlock_media();
	}

	path = CASSETTE_status != CASSETTE_STATUS_NONE ? CASSETTE_filename : "";
	if (strcmp(path, media_shown.cassette) != 0) {
		lock_media();
		Util_strlcpy(media_shown.cassette, path, sizeof(media_shown.cassette));
		unlock_media();
	}
}

static void do_media_request(const struct media_request *request)
{
	int drive = request->drive;

	switch (request->what) {
	case MEDIA_DISK_INSERT:
		if (SIO_Mount(drive, request->path, FALSE))
			Log_print("Web UI: D%d: %s", drive, request->path);
		else
			Log_print("Web UI: D%d: cannot insert %s", drive, request->path);
		break;
	case MEDIA_DISK_EJECT:
		if (disk_in(drive - 1)) {
			Log_print("Web UI: D%d: ejected %s", drive, SIO_filename[drive - 1]);
			SIO_Dismount(drive);
		}
		break;
	case MEDIA_CART_EJECT:
		if (CARTRIDGE_main.type != CARTRIDGE_NONE) {
			Log_print("Web UI: cartridge %s removed", CARTRIDGE_main.filename);
			CARTRIDGE_RemoveAutoReboot();
		}
		break;
	case MEDIA_TAPE_INSERT:
		if (CASSETTE_Insert(request->path))
			Log_print("Web UI: cassette %s", request->path);
		else
			Log_print("Web UI: cannot insert cassette %s", request->path);
		break;
	case MEDIA_TAPE_EJECT:
		if (CASSETTE_status != CASSETTE_STATUS_NONE) {
			Log_print("Web UI: cassette %s ejected", CASSETTE_filename);
			CASSETTE_Remove();
		}
		break;
	}
}

/* Does the waiting requests, in order, then brings the record up to date
   if the web UI has asked since the last time. */
static void handle_media(void)
{
	unsigned done = media_done;
	unsigned wanted;

	while (done != __atomic_load_n(&media_queued, __ATOMIC_ACQUIRE)) {
		do_media_request(&media_queue[done % BMA_MEDIA_QUEUE]);
		__atomic_store_n(&media_done, ++done, __ATOMIC_RELEASE);
	}
	wanted = __atomic_load_n(&media_wanted, __ATOMIC_ACQUIRE);
	if (wanted != media_filled) {
		update_media();
		__atomic_store_n(&media_filled, wanted, __ATOMIC_RELEASE);
	}
}

static void handle_power_request(void)
{
	if (request_power >= 0) {
		int power_off = request_power;
		request_power = -1;
		Log_print(power_off ? "Shutting down" : "Rebooting");
		/* Shuts atari800 down, which closes the disk images. */
		Atari800_Exit(FALSE);
		sync_files();
		if (power_off)
			host_power_off();
		else
			host_reboot();
	}
}

static void handle_requests(void)
{
	handle_media();
	if (request_autostart) {
		request_autostart = FALSE;
		Log_print("Web UI: starting %s", autostart_path);
		if (AFILE_OpenFile(autostart_path, TRUE, 1, FALSE) == AFILE_ERROR)
			Log_print("Cannot start %s", autostart_path);
	}
	if (request_coldstart) {
		request_coldstart = FALSE;
		Log_print("Web UI: cold start");
		Atari800_Coldstart();
	}
	handle_power_request();
}

/* The main loop doesn't run while a menu is open. Reboot, power off and
   media requests happen at once; for anything else this returns TRUE, and
   the menus are closed (see PLATFORM_Keyboard) so the main loop can do it. */
int BMA_MenuRequests(void)
{
	handle_media();
	handle_power_request();
	return request_coldstart || request_autostart ||
	       __atomic_load_n(&web_capture_state, __ATOMIC_ACQUIRE) == CAPTURE_QUEUED;
}

/* ---- On-screen message ------------------------------------------------------ */

/* A small 5x7 font for the web UI's address, which atari800's own status
   line can't show (it has no '.' or ':'). Only the characters used. */
static const struct { char c; const char *rows[7]; } msg_font[] = {
	{'0', {".###.", "#...#", "#..##", "#.#.#", "##..#", "#...#", ".###."}},
	{'1', {"..#..", ".##..", "..#..", "..#..", "..#..", "..#..", ".###."}},
	{'2', {".###.", "#...#", "....#", "...#.", "..#..", ".#...", "#####"}},
	{'3', {"####.", "....#", "....#", ".###.", "....#", "....#", "####."}},
	{'4', {"...#.", "..##.", ".#.#.", "#..#.", "#####", "...#.", "...#."}},
	{'5', {"#####", "#....", "####.", "....#", "....#", "#...#", ".###."}},
	{'6', {".###.", "#....", "#....", "####.", "#...#", "#...#", ".###."}},
	{'7', {"#####", "....#", "...#.", "..#..", ".#...", ".#...", ".#..."}},
	{'8', {".###.", "#...#", "#...#", ".###.", "#...#", "#...#", ".###."}},
	{'9', {".###.", "#...#", "#...#", ".####", "....#", "....#", ".###."}},
	{'.', {".....", ".....", ".....", ".....", ".....", ".##..", ".##.."}},
	{':', {".....", ".##..", ".##..", ".....", ".##..", ".##..", "....."}},
	{'/', {"....#", "....#", "...#.", "..#..", ".#...", "#....", "#...."}},
	{'B', {"####.", "#...#", "#...#", "####.", "#...#", "#...#", "####."}},
	{'E', {"#####", "#....", "#....", "####.", "#....", "#....", "#####"}},
	{'H', {"#...#", "#...#", "#...#", "#####", "#...#", "#...#", "#...#"}},
	{'I', {".###.", "..#..", "..#..", "..#..", "..#..", "..#..", ".###."}},
	{'P', {"####.", "#...#", "#...#", "####.", "#....", "#....", "#...."}},
	{'T', {"#####", "..#..", "..#..", "..#..", "..#..", "..#..", "..#.."}},
	{'U', {"#...#", "#...#", "#...#", "#...#", "#...#", "#...#", ".###."}},
	{'W', {"#...#", "#...#", "#...#", "#.#.#", "#.#.#", "##.##", "#...#"}},
};

static char message[48];

/* Draws MESSAGE centred near the bottom of the visible screen. */
static void draw_message(void)
{
	int len = (int) strlen(message);
	int width = len * 6 + 2;
	int x0 = (Screen_visible_x1 + Screen_visible_x2 - width) / 2;
	int y0 = Screen_visible_y2 - 14;
	UBYTE *screen = (UBYTE *) Screen_atari;
	int i, x, y;

	if (x0 < 0)
		x0 = 0;
	for (y = 0; y < 11; y++)
		memset(screen + (y0 + y) * Screen_WIDTH + x0, 0x00, width);
	for (i = 0; i < len; i++) {
		unsigned k;
		for (k = 0; k < sizeof(msg_font) / sizeof(msg_font[0]); k++)
			if (msg_font[k].c == message[i])
				break;
		if (k == sizeof(msg_font) / sizeof(msg_font[0]))
			continue; /* space or unknown */
		for (y = 0; y < 7; y++)
			for (x = 0; x < 5; x++)
				if (msg_font[k].rows[y][x] == '#')
					screen[(y0 + 2 + y) * Screen_WIDTH + x0 + 2 + i * 6 + x] = 0x0f;
	}
}

/* ATASCII font from atari800's MEMORY_GetCharset, also used by the updater. */
static void present_capture_message(int wait)
{
	enum { HEIGHT = 12, MAX_CHARS = (PLAYFIELD_WIDTH - 4) / 8, MAX_WIDTH = MAX_CHARS * 8 + 4 };
	static UBYTE charset[1024];
	static int have_charset;
	UBYTE saved[HEIGHT][MAX_WIDTH];
	int len = (int) strlen(capture_message);
	int shown = len > MAX_CHARS ? MAX_CHARS : len;
	int width = shown * 8 + 4;
	int bottom = view_mode == VIEW_PLAYFIELD ? PLAYFIELD_TOP + PLAYFIELD_HEIGHT : Screen_visible_y2;
	UBYTE *pixels = fb_pixels + (bottom - HEIGHT - 3) * fb_pitch +
	                (Screen_WIDTH - width) / 2;
	int i, x, y;

	if (!have_charset) {
		MEMORY_GetCharset(charset);
		have_charset = TRUE;
	}
	for (y = 0; y < HEIGHT; ++y) {
		UBYTE *row = pixels + y * fb_pitch;
		memcpy(saved[y], row, width);
		memset(row, 0, width);
	}
	for (i = 0; i < shown; ++i) {
		unsigned char ch = capture_message[i];
		if (len > shown && i >= shown - 7)
			ch = i < shown - 4 ? '.' : capture_message[len - shown + i];
		for (y = 0; y < 8; ++y)
			for (x = 0; x < 8; ++x)
				if (charset[ch * 8 + y] & (0x80 >> x))
					pixels[(y + 2) * fb_pitch + i * 8 + x + 2] = 0x0f;
	}
	host_video_present(wait);
	/* The presenter consumes the source before returning. Keep it clean for F10. */
	for (y = 0; y < HEIGHT; ++y)
		memcpy(pixels + y * fb_pitch, saved[y], width);
}

/* Shows the web UI's address on screen once the network is up. */
static void show_network_address(void)
{
	static int shown = FALSE;
	char ip[32];
	if (shown || !host_network_address(ip, sizeof(ip)))
		return;
	shown = TRUE;
	snprintf(message, sizeof(message), "WEB UI: HTTP://%s/", ip);
	message_frames = 15 * 50;
	Log_print("Web UI: http://%s/", ip);
}

/* ---- Start up and shut down ------------------------------------------------- */

int PLATFORM_Initialise(int *argc, char *argv[])
{
	if (host_video_init(Screen_WIDTH, Screen_HEIGHT, &fb_pixels, &fb_pitch) != 0) {
		Log_print("Cannot initialise the display");
		return FALSE;
	}
	/* Let atari800 draw straight into the frame buffer when the layout
	   matches. Screen_Initialise only allocates a screen if none is set. */
	if (fb_pitch == Screen_WIDTH && Screen_atari == NULL) {
		Screen_atari = (ULONG *) fb_pixels;
		draw_direct = TRUE;
	}
	memset(fb_pixels, 0, fb_pitch * Screen_HEIGHT);

	read_border_setting();
	apply_view();
	PLATFORM_PaletteUpdate();

	host_display_match_rate(atari_fps());
	measure_refresh_rate();
	update_sync_mode();

	BMA_KeyboardInit();

	crash_logging_driver = UI_BASIC_driver;
	crash_logging_driver.fInit = crash_logging_init;
	UI_driver = &crash_logging_driver;

	if (!Sound_Initialise(argc, argv))
		return FALSE;

	return TRUE;
}

int PLATFORM_Exit(int run_monitor)
{
	Log_flushlog();

	if (run_monitor) {
		/* There is no monitor console unless one is wired to the serial
		   port; keep the emulation running. */
		if (host_option_int("serial_monitor", 0))
			return MONITOR_Run();
		return TRUE;
	}

	return FALSE;
}

static void bma_on_exit(void)
{
	/* atari800 has shut down and closed its files: start again. */
	host_reboot();
}

/* Directory holding atari800.cfg and the ROM folder. Only the PC test
   harness changes it. */
static const char *sd_root(void)
{
	return host_option("root", "/");
}

static const char *screen_capture_source(void)
{
	if (CARTRIDGE_main.type > CARTRIDGE_NONE)
		return CARTRIDGE_main.filename;
	if (SIO_drive_status[0] == SIO_READ_ONLY || SIO_drive_status[0] == SIO_READ_WRITE)
		return SIO_filename[0];
	return NULL;
}

static unsigned next_screen_capture_number(const char *path)
{
	DIR *dir = opendir(path);
	struct dirent *entry;
	unsigned highest = 0;
	int read_error, close_error;

	if (dir == NULL) {
		Log_print("Cannot open screen capture folder %s: %s", path, strerror(errno));
		return 0;
	}
	for (;;) {
		errno = 0;
		entry = readdir(dir);
		if (entry == NULL)
			break;
		unsigned number = BMA_ScreenCaptureNumber(entry->d_name);
		if (number > highest)
			highest = number;
	}
	read_error = errno;
	close_error = closedir(dir);
	if (read_error != 0)
		Log_print("Cannot read screen capture folder %s: %s", path, strerror(read_error));
	else if (close_error != 0)
		Log_print("Cannot close screen capture folder %s: %s", path, strerror(errno));
	return read_error == 0 && close_error == 0 ? highest + 1 : 0;
}

/* Screen indices and palette: atari800's screen.h and colours.h.
   Indexed PNG output: libpng's simplified write API (png.h). */
static int save_screen_capture(char name[BMA_CAPTURE_FILENAME_MAX])
{
	static unsigned next_number;
	const char *root = sd_root();
	char label[BMA_CAPTURE_LABEL_MAX];
	char dir[FILENAME_MAX], path[FILENAME_MAX];
	png_image image = {0};
	png_byte palette[256 * 3];
	const UBYTE *pixels;
	FILE *file;
	int i, n, written, closed;

	BMA_ScreenCaptureLabel(screen_capture_source(), label);
	n = snprintf(dir, sizeof(dir), "%s%sscreencaptures", root,
	             *root && root[strlen(root) - 1] == '/' ? "" : "/");
	if (n < 0 || n >= (int) sizeof(dir)) {
		Log_print("Screen capture folder path is too long");
		return FALSE;
	}
	if (mkdir(dir, 0777) != 0 && errno != EEXIST) {
		Log_print("Cannot create screen capture folder %s: %s", dir, strerror(errno));
		return FALSE;
	}
	if (next_number == 0) {
		next_number = next_screen_capture_number(dir);
		if (next_number == 0)
			return FALSE;
	}
	for (;;) {
		if (next_number > BMA_CAPTURE_NUMBER_MAX) {
			Log_print("Screen capture numbering exhausted in %s", dir);
			return FALSE;
		}
		snprintf(name, BMA_CAPTURE_FILENAME_MAX, "%0*u-%s.png",
		         BMA_CAPTURE_NUMBER_WIDTH, next_number, label);
		n = snprintf(path, sizeof(path), "%s/%s", dir, name);
		if (n < 0 || n >= (int) sizeof(path)) {
			Log_print("No usable screen capture filename in %s", dir);
			return FALSE;
		}
		/* Circle's SD file adapter does not implement fdopen's F_GETFL. */
		file = fopen(path, "wbx");
		if (file != NULL)
			break;
		if (errno != EEXIST) {
			Log_print("Cannot create screen capture %s: %s", path, strerror(errno));
			return FALSE;
		}
		++next_number;
	}
	pixels = (const UBYTE *) Screen_atari +
	         Screen_visible_y1 * Screen_WIDTH + Screen_visible_x1;
	for (i = 0; i < 256; ++i) {
		palette[3 * i] = Colours_GetR(i);
		palette[3 * i + 1] = Colours_GetG(i);
		palette[3 * i + 2] = Colours_GetB(i);
	}
	image.version = PNG_IMAGE_VERSION;
	image.width = Screen_visible_x2 - Screen_visible_x1;
	image.height = Screen_visible_y2 - Screen_visible_y1;
	image.format = PNG_FORMAT_RGB_COLORMAP;
	image.colormap_entries = 256;
	image.flags = PNG_IMAGE_FLAG_FAST;
	written = png_image_write_to_stdio(&image, file, 0, pixels, Screen_WIDTH, palette);
	if (!written)
		Log_print("Cannot write screen capture %s: %s", path, image.message);
	closed = fclose(file);
	if (closed != 0)
		Log_print("Cannot close screen capture %s: %s", path, strerror(errno));
	if (written && closed == 0) {
		++next_number;
		Log_print("Screen capture saved: %s", path);
		return TRUE;
	}
	if (unlink(path) != 0)
		Log_print("Cannot remove incomplete screen capture %s: %s", path, strerror(errno));
	return FALSE;
}

/* ---- For the BMA800XL menu ---------------------------------------------------- */

const char *BMA_SdRoot(void)
{
	return sd_root();
}

double BMA_RefreshRate(void)
{
	return refresh_rate;
}

/* The frame lock or border setting changed. */
void BMA_VideoSettingsChanged(void)
{
	update_sync_mode();
	restart_sound();
	read_border_setting();
	apply_view();
}

/* The video mode was chosen in the menu (PAL or NTSC, and on the Pi 5 the
   resolution setting): the display's mode is set again where the host can,
   and the frame lock and sound follow. */
void BMA_DisplayModeChanged(void)
{
	if (host_display_match_rate(atari_fps())) {
		measure_refresh_rate();
		reset_refresh_tracking();
	}
	update_sync_mode();
	restart_sound();
	apply_view();
}

/* Builds atari800's command line from cmdline.txt options. */
static int build_args(char **argv, int max)
{
	static char argv0[FILENAME_MAX];
	int argc = 0;
	const char *value;

	/* atari800 keeps atari800.cfg, and looks for ROMs, in the directory of
	   argv[0]: the root of the SD card. */
	Util_catpath(argv0, sd_root(), "atari800");
	argv[argc++] = argv0;

	value = host_option("machine", NULL);
	if (value != NULL) {
		if (strcmp(value, "400") == 0 || strcmp(value, "800") == 0)
			argv[argc++] = "-atari";
		else if (strcmp(value, "1200xl") == 0)
			argv[argc++] = "-1200";
		else if (strcmp(value, "xe") == 0 || strcmp(value, "130xe") == 0)
			argv[argc++] = "-xe";
		else if (strcmp(value, "320xe") == 0)
			argv[argc++] = "-320xe";
		else if (strcmp(value, "xegs") == 0)
			argv[argc++] = "-xegs";
		else if (strcmp(value, "5200") == 0)
			argv[argc++] = "-5200";
		else
			argv[argc++] = "-xl";
	}

	value = host_option("tv", NULL);
	if (value != NULL)
		argv[argc++] = strcmp(value, "ntsc") == 0 ? "-ntsc" : "-pal";

	value = host_option("basic", NULL);
	if (value != NULL)
		argv[argc++] = strcmp(value, "1") == 0 || strcmp(value, "on") == 0
		               ? "-basic" : "-nobasic";

	/* A hard disk interface on the parallel bus (atari800's pbi_mio.c,
	   pbi_bb.c); its ROM and disk image are set in atari800.cfg. */
	value = host_option("pbi", NULL);
	if (value != NULL && argc < max) {
		if (strcmp(value, "mio") == 0) {
			argv[argc++] = "-mio";
			Log_print("Hard disk: ICD MIO");
		}
		else if (strcmp(value, "bb") == 0) {
			argv[argc++] = "-bb";
			Log_print("Hard disk: CSS Black Box");
		}
	}

	/* A disk, program or cartridge to start: autostart=/games/foo.atr */
	value = host_option("autostart", NULL);
	if (value != NULL && *value != '\0' && argc < max) {
		argv[argc++] = strdup(value);
	}

	argv[argc] = NULL;
	return argc;
}

/* Disk Set at Boot (menu.c): mounts the disks of a set saved by atari800's
   Save Disk Set, read as its Load Disk Set does (ui.c): one image per line
   for D1: to D8:, "Empty" or "Off" for none. A drive already holding a
   disk, from autostart, keeps it. */
static void load_disk_set(void)
{
	const char *set = host_option("disk_set", "");
	char filename[FILENAME_MAX];
	FILE *fp;
	int i;

	if (set[0] == '\0')
		return;
	fp = fopen(set, "r");
	if (fp == NULL) {
		Log_print("Disk set %s not found", set);
		return;
	}
	Log_print("Disk set: %s", set);
	for (i = 0; i < SIO_MAX_DRIVES && fgets(filename, sizeof(filename), fp) != NULL; i++) {
		Util_chomp(filename);
		if (filename[0] == '\0' || strcmp(filename, "Empty") == 0 || strcmp(filename, "Off") == 0)
			continue;
		if (SIO_drive_status[i] == SIO_READ_ONLY || SIO_drive_status[i] == SIO_READ_WRITE)
			Log_print("  D%d: kept %s", i + 1, SIO_filename[i]);
		else if (SIO_Mount(i + 1, filename, FALSE))
			Log_print("  D%d: %s", i + 1, filename);
		else
			Log_print("  D%d: cannot mount %s", i + 1, filename);
	}
	fclose(fp);
}

void bma800xl_main(void)
{
	static char *argv[16];
	int argc = build_args(argv, 14);
	int frames_since_sync = 0;
	int capture_pending = FALSE;

	atexit(bma_on_exit);

	read_usb_sticks();
	if (!Atari800_Initialise(&argc, argv)) {
		host_log("atari800 failed to start; see the serial log");
		for (;;)
			host_sleep_us(1000000);
	}
	/* atari800 logs why (a ROM it cannot load). */
	if ((strcmp(host_option("pbi", ""), "mio") == 0 && !PBI_MIO_enabled)
	    || (strcmp(host_option("pbi", ""), "bb") == 0 && !PBI_BB_enabled))
		Log_print("Hard disk: not started");
	load_disk_set();
	/* The file browser starts in the SD card's root unless the
	   configuration says otherwise. */
	if (UI_n_atari_files_dir == 0) {
		Util_strlcpy(UI_atari_files_dir[0], sd_root(), FILENAME_MAX);
		UI_n_atari_files_dir = 1;
	}
	if (UI_n_saved_files_dir == 0) {
		Util_strlcpy(UI_saved_files_dir[0], sd_root(), FILENAME_MAX);
		UI_n_saved_files_dir = 1;
	}

	/* An update waiting on the SD card (src/update/) shows its view before
	   the emulation starts. It returns if the user carries on without
	   updating; its view is atari800's normal one, so the border setting's
	   is set again. */
	update_run_if_pending();
	apply_view();

	for (;;) {
		INPUT_key_code = PLATFORM_Keyboard();
		if (INPUT_key_code == AKEY_SCREENSHOT) {
			capture_pending = TRUE;
			INPUT_key_code = AKEY_NONE;
		}

		/* F1, Home or Select+Start open the BMA800XL menu, which leads on
		   to atari800's. Alt+letter shortcuts go straight to atari800's. */
		if (INPUT_key_code == AKEY_UI && UI_alt_function < 0) {
			if (!BMA_Menu())
				INPUT_key_code = AKEY_NONE;
		}

		if (INPUT_key_code == AKEY_KEYB) {
			/* The on-screen keyboard (F11): pick one key to press. */
			Sound_Pause();
			UI_BASIC_in_kbui = TRUE;
			INPUT_key_code = UI_BASIC_OnScreenKeyboard(NULL, Atari800_machine_type);
			UI_BASIC_in_kbui = FALSE;
			switch (INPUT_key_code) {
			case AKEY_OPTION:
				INPUT_key_consol &= ~INPUT_CONSOL_OPTION;
				break;
			case AKEY_SELECT:
				INPUT_key_consol &= ~INPUT_CONSOL_SELECT;
				break;
			case AKEY_START:
				INPUT_key_consol &= ~INPUT_CONSOL_START;
				break;
			}
			/* Don't let the key that closed it reach the emulation. */
			while (PLATFORM_Keyboard() != AKEY_NONE)
				Atari800_Sync();
			Sound_Continue();
		}

		BMA_ReadMouse();
		Atari800_Frame();
		if (Atari800_display_screen) {
			int web_capture = change_capture_state(CAPTURE_QUEUED, CAPTURE_SAVING);
			if (capture_pending || web_capture) {
				char name[BMA_CAPTURE_FILENAME_MAX];
				int saved = save_screen_capture(name);
				if (saved)
					snprintf(capture_message, sizeof(capture_message), "Saved: %s", name);
				else
					strcpy(capture_message, "Screen capture failed");
				capture_message_until = host_time() + 2.0;
				capture_pending = FALSE;
				if (web_capture) {
					if (saved)
						strcpy(web_capture_name, name);
					if (!change_capture_state(CAPTURE_SAVING, saved ? CAPTURE_SAVED : CAPTURE_FAILED))
						__atomic_store_n(&web_capture_state, CAPTURE_IDLE, __ATOMIC_RELEASE);
				}
			}
			PLATFORM_DisplayScreen();
		} else
			host_yield();

		if (++frames_since_sync >= 50) {
			frames_since_sync = 0;
			sync_files();
			show_network_address();
		}
		handle_requests();
		check_usb_sticks();
	}
}
