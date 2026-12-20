#
# Builds the PC test harness for the emulator port (see host_sim.c).
#
#   make -C tools/hostsim
#   tools/hostsim/run_tests.sh
#

ROOT := ../..
A8_DIR := $(ROOT)/third_party/atari800/src
include $(ROOT)/src/port/atari800.mk

A8_VERSION := $(shell grep -m1 '^AC_INIT' $(ROOT)/third_party/atari800/configure.ac | cut -d, -f2 | tr -d ' []')

CC ?= cc
CFLAGS = -O2 -g -I $(ROOT)/src/port -I $(A8_DIR) -DA8_VERSION=\"$(A8_VERSION)\" -w

OUT := build
BUILD := $(OUT)
THIRD_PARTY := $(ROOT)/third_party
ZLIB_BUILD := $(OUT)/zlib
include $(ROOT)/src/port/screen_capture.mk
.DEFAULT_GOAL := all

OBJS := $(addprefix $(OUT)/a8/,$(A8_SRCS:.c=.o)) \
        $(OUT)/port/platform.o $(OUT)/port/keyboard.o $(OUT)/port/gamepad.o \
        $(OUT)/port/menu.o $(OUT)/port/menu_controllers.o $(OUT)/port/modem.o \
        $(OUT)/port/file_selector.o $(OUT)/port/screen_capture.o $(OUT)/port/screen_capture_name.o \
        $(OUT)/port/webui_requests.o $(OUT)/port/profiles_atari.o \
        $(OUT)/port/profile_summary.o $(OUT)/port/menu_profiles.o \
        $(OUT)/port/fujinet.o $(OUT)/gamepad_profiles.o $(OUT)/options_keys.o \
        $(OUT)/host_sim.o $(OUT)/update_stub.o \
        $(OUT)/profiles/profile_kv.o $(OUT)/profiles/profile_store.o \
        $(OUT)/profiles/profile_boot.o $(OUT)/sd_fs_posix.o $(OUT)/sd_fs_file.o \
        $(PNG_OBJS) $(ZLIB_COMMON) $(ZLIB_DEFLATE)

all: $(OUT)/bma800xl_sim

$(OUT)/mouse_test: mouse_test.c $(A8_DIR)/input.c $(ROOT)/src/port/config.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -Wall -ffunction-sections -fdata-sections -o $@ $< -Wl,--gc-sections

test-mouse: $(OUT)/mouse_test
	./$(OUT)/mouse_test

GAMEPAD_HEADERS := $(ROOT)/src/port/gamepad.h $(ROOT)/src/gamepad_profiles.h $(ROOT)/src/usb_hid_keys.h

$(OUT)/gamepad_test: gamepad_test.c $(ROOT)/src/port/keyboard.c $(ROOT)/src/port/gamepad.c $(ROOT)/src/gamepad_profiles.c $(ROOT)/src/port/bma800xl.h $(ROOT)/src/host.h $(GAMEPAD_HEADERS)
	@mkdir -p $(OUT)
	$(CC) $(filter-out -w,$(CFLAGS)) -Wall -Wextra -Wno-unused-parameter -ffunction-sections -fdata-sections -o $@ $< $(ROOT)/src/gamepad_profiles.c -Wl,--gc-sections

test-gamepad: $(OUT)/gamepad_test
	./$(OUT)/gamepad_test

$(OUT)/fujinet_protocol_test: fujinet_protocol_test.cpp $(ROOT)/src/fujinet/protocol.cpp $(ROOT)/src/fujinet/protocol.h
	@mkdir -p $(OUT)
	$(CXX) -O2 -Wall -Wextra -o $@ $< $(ROOT)/src/fujinet/protocol.cpp

test-fujinet: $(OUT)/fujinet_protocol_test
	./$(OUT)/fujinet_protocol_test

CAPTURE_NAME := $(ROOT)/src/port/screen_capture_name
$(OUT)/screen_capture_name_test: screen_capture_name_test.c $(CAPTURE_NAME).c $(CAPTURE_NAME).h
	@mkdir -p $(OUT)
	$(CC) $(filter-out -w,$(CFLAGS)) -Wall -Wextra -o $@ $< $(CAPTURE_NAME).c

test-screen-capture-name: $(OUT)/screen_capture_name_test
	./$(OUT)/screen_capture_name_test

OPTIONS_UPGRADE_SRCS := $(ROOT)/src/options_upgrade.c $(ROOT)/src/options_keys.c \
                        $(ROOT)/tools/sdcard/sd_fs_posix.c $(ROOT)/src/sdcard/sd_fs_file.c
$(OUT)/options_upgrade_test: options_upgrade_test.c $(OPTIONS_UPGRADE_SRCS) \
                             $(ROOT)/src/options_upgrade.h $(ROOT)/src/options_keys.h $(ROOT)/src/sdcard/sd_fs.h
	@mkdir -p $(OUT)
	$(CC) -O2 -g -Wall -Wextra -o $@ $< $(OPTIONS_UPGRADE_SRCS)

test-options-upgrade: $(OUT)/options_upgrade_test
	./$(OUT)/options_upgrade_test

$(OUT)/bma800xl_sim: $(OBJS)
	$(CC) -o $@ $(OBJS) -lm

$(OUT)/a8/%.o: $(A8_DIR)/%.c $(ROOT)/src/port/config.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c -o $@ $<

$(OUT)/port/%.o: $(ROOT)/src/port/%.c $(ROOT)/src/port/config.h $(ROOT)/src/port/bma800xl.h $(ROOT)/src/host.h $(GAMEPAD_HEADERS)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -Wall -c -o $@ $<

$(OUT)/port/menu.o $(OUT)/port/menu_controllers.o $(OUT)/port/menu_profiles.o $(OUT)/port/profiles_atari.o: $(ROOT)/src/port/menu.h
$(OUT)/port/screen_capture.o: CFLAGS += $(PNG_CFLAGS)
$(OUT)/port/screen_capture.o: $(PNG_CONF)
WEBUI_REQUESTS := $(ROOT)/src/port/screen_capture_request.h $(ROOT)/src/port/media_request.h
$(OUT)/port/platform.o $(OUT)/port/screen_capture.o $(OUT)/port/webui_requests.o $(OUT)/host_sim.o: $(WEBUI_REQUESTS)
$(OUT)/port/platform.o $(OUT)/port/screen_capture.o $(OUT)/port/screen_capture_name.o $(OUT)/host_sim.o: $(CAPTURE_NAME).h

$(ZLIB_BUILD)/%.o: $(ZLIB_DIR)/%.c $(wildcard $(ZLIB_DIR)/*.h)
	@mkdir -p $(ZLIB_BUILD)
	$(CC) $(CFLAGS) -DZ_SOLO -c -o $@ $<

$(OUT)/gamepad_profiles.o: $(ROOT)/src/gamepad_profiles.c $(GAMEPAD_HEADERS)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -Wall -c -o $@ $<

# The updater (src/update/) has its own tests (tools/update/test/); here
# its entry points do nothing.
$(OUT)/update_stub.o: $(ROOT)/src/update/update_stub.c $(ROOT)/src/update/update.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -Wall -c -o $@ $<

$(OUT)/options_keys.o: $(ROOT)/src/options_keys.c $(ROOT)/src/options_keys.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -Wall -c -o $@ $<

# The profiles core (src/profiles/) on the test's folder, as in
# tools/profiles_test/.
PROFILES_HEADERS := $(ROOT)/src/profiles/profiles.h $(ROOT)/src/profiles/profiles_internal.h \
                    $(ROOT)/src/sdcard/sd_fs.h
$(OUT)/profiles/%.o: $(ROOT)/src/profiles/%.c $(PROFILES_HEADERS)
	@mkdir -p $(dir $@)
	$(CC) -O2 -g -Wall -c -o $@ $<

$(OUT)/sd_fs_posix.o: $(ROOT)/tools/sdcard/sd_fs_posix.c $(ROOT)/src/sdcard/sd_fs.h
	@mkdir -p $(OUT)
	$(CC) -O2 -g -Wall -c -o $@ $<

$(OUT)/sd_fs_file.o: $(ROOT)/src/sdcard/sd_fs_file.c $(ROOT)/src/sdcard/sd_fs.h
	@mkdir -p $(OUT)
	$(CC) -O2 -g -Wall -c -o $@ $<

$(OUT)/port/profiles_atari.o $(OUT)/port/profile_summary.o $(OUT)/port/menu_profiles.o: $(ROOT)/src/profiles/profiles.h $(ROOT)/src/port/profile_summary.h $(ROOT)/src/port/profiles_atari.h
$(OUT)/host_sim.o: host_sim.c $(ROOT)/src/host.h $(ROOT)/src/options_keys.h $(ROOT)/src/profiles/profiles.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -Wall -c -o $@ $<

clean:
	rm -rf $(OUT)

.PHONY: all clean test-mouse test-gamepad test-fujinet test-screen-capture-name test-options-upgrade
