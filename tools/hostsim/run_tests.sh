#!/bin/bash
#
# run_tests.sh
#
# BMA800XL - A bare metal Atari 800XL emulator for Raspberry Pi
# Copyright (C) 2026 aminch <https://github.com/aminch>
#
# This program is free software: you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation, either version 3 of the License, or
# (at your option) any later version.
#
# This program is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
# GNU General Public License for more details.
#
# You should have received a copy of the GNU General Public License
# along with this program.  If not, see <https://www.gnu.org/licenses/>.
#
# Runs the emulator port on the PC (see host_sim.c) through a set of
# scripted tests and checks the results.
#
#   tools/hostsim/run_tests.sh                  run the tests
#   tools/hostsim/run_tests.sh --update         also replace the reference images
#   tools/hostsim/run_tests.sh --skip-patches   don't reset atari800 and apply
#                                               src/patches/atari800_*.diff
#
# Screenshots are compared with the images in tools/hostsim/expected/.
# Output goes to tools/hostsim/out/.
#

set -u

HERE=$(cd "$(dirname "$0")" && pwd)
OUT=$HERE/out
SIM=$HERE/build/bma800xl_sim
UPDATE=0
SKIP_PATCHES=0
for arg in "$@"
do
    case "$arg" in
        --update) UPDATE=1 ;;
        --skip-patches) SKIP_PATCHES=1 ;;
        *) echo "Usage: $0 [--update] [--skip-patches]" >&2; exit 1 ;;
    esac
done

if [ $SKIP_PATCHES = 0 ]; then
    echo "Applying atari800 patches"
    "$HERE/../apply_atari800_patches.sh" || exit 1
fi

make -s -C "$HERE" -j"$(nproc 2>/dev/null || echo 2)" || exit 1
make -s -C "$HERE" test-mouse || exit 1
make -s -C "$HERE" test-gamepad || exit 1
make -s -C "$HERE" test-fujinet || exit 1
make -s -C "$HERE" test-screen-capture-name || exit 1
make -s -C "$HERE" test-options-upgrade || exit 1

rm -rf "$OUT"
mkdir -p "$OUT"

FAILED=0
pass() { echo "PASS  $1"; }
fail() { echo "FAIL  $1: $2"; FAILED=$((FAILED + 1)); }

# run NAME REFRESH CMDLINE SCRIPT: runs the simulator in out/NAME.
run() {
    local name=$1 refresh=$2 cmdline=$3 script=$4
    mkdir -p "$OUT/$name"
    (cd "$OUT/$name" && printf "$script" | BMA_REFRESH=$refresh \
        BMA_CMDLINE="root=. $cmdline" timeout 600 "$SIM" > log.txt 2>&1)
}

# check_image NAME FILE: compares out/NAME/FILE.ppm with expected/NAME-FILE.png
check_image() {
    local name=$1 file=$2
    local got=$OUT/$name/$file.ppm
    local want=$HERE/expected/$name-$file.png
    if [ ! -f "$got" ]; then
        fail "$name" "no screenshot $file"
        return
    fi
    if [ $UPDATE = 1 ]; then
        python3 -c "from PIL import Image; Image.open('$got').save('$want')"
        echo "      updated expected/$name-$file.png"
        return
    fi
    if [ ! -f "$want" ]; then
        fail "$name" "no reference image expected/$name-$file.png (run with --update)"
        return
    fi
    if python3 - "$got" "$want" <<'EOF'
import sys
from PIL import Image, ImageChops
a = Image.open(sys.argv[1]).convert("RGB")
b = Image.open(sys.argv[2]).convert("RGB")
sys.exit(0 if a.size == b.size and ImageChops.difference(a, b).getbbox() is None else 1)
EOF
    then
        pass "$name: $file matches"
    else
        fail "$name" "$file differs from expected/$name-$file.png"
    fi
}

# check_log NAME REGEX MESSAGE: the log must contain REGEX
check_log() {
    if grep -Eq "$2" "$OUT/$1/log.txt"; then
        pass "$1: $3"
    else
        fail "$1" "$3 (see out/$1/log.txt)"
    fi
}

# check_audio NAME: no audio underruns and every display frame presented
check_audio() {
    local log=$OUT/$1/log.txt
    if grep -q "audio underrun" "$log"; then
        fail "$1" "audio underrun (see out/$1/log.txt)"
    else
        pass "$1: no audio underruns"
    fi
    local line frame presented
    line=$(grep "frames presented" "$log" | tail -1)
    frame=$(echo "$line" | sed 's/.*frame \([0-9]*\):.*/\1/')
    presented=$(echo "$line" | sed 's/.*: \([0-9]*\) frames presented/\1/')
    if [ -n "$frame" ] && [ "$presented" -ge "$frame" ]; then
        pass "$1: no dropped frames ($presented/$frame)"
    else
        fail "$1" "frames presented: $line"
    fi
}

echo "Boot to BASIC and type"
run basic 50 "" '150 shot boot.ppm\n160 type PRINT 2+2\\n\n220 shot print.ppm\n230 quit\n'
check_log basic "synchronised to display" "locked to a 50 Hz display"
check_log basic "Atari screen on after [0-9]+ frames \\(fast start\\)" "the memory test runs fast"
check_log basic "First picture" "the first picture is logged"
check_image basic boot
check_image basic print

echo "PNG screen captures"
run screencaptureclean 50 "" '151 shot frame.ppm\n157 shot next.ppm\n180 quit\n'
run screencapture 50 "" '150 key 0x43 1\n151 shot saved.ppm\n152 key 0x43 0\n180 quit\n'
capture_dir="$OUT/screencapture/screencaptures"
if [ -f "$capture_dir/000001-atari.png" ]; then
    cp "$capture_dir/000001-atari.png" "$OUT/screencapture/first.png"
    cp "$capture_dir/000001-atari.png" "$capture_dir/000009-other-game.png"
fi
run screencapture 50 "" '150 key 0x43 1\n151 shot saved.ppm\n152 key 0x43 0\n156 key 0x43 1\n157 shot next.ppm\n158 key 0x43 0\n180 quit\n'
mkdir -p "$OUT/screencapturefailed"
touch "$OUT/screencapturefailed/screencaptures"
run screencapturefailed 50 "" '150 webui capture\n151 shot failed.ppm\n155 capture-result\n180 quit\n'
check_log screencapturefailed "Cannot open screen capture folder" "the save failure is logged"
check_log screencapturefailed "screen capture result: failed" "the Web UI request reports the failure"
if python3 - "$OUT" <<'EOF'
from pathlib import Path
import sys

from PIL import Image, ImageChops

out = Path(sys.argv[1])
root = out / "screencapture"
clean = out / "screencaptureclean"
captures = sorted((root / "screencaptures").glob("*.png"))
assert [capture.name for capture in captures] == [
    "000001-atari.png", "000009-other-game.png", "000010-atari.png", "000011-atari.png",
]
assert captures[0].read_bytes() == (root / "first.png").read_bytes()
for capture, reference in zip(captures, ["frame.ppm"] * 3 + ["next.ppm"]):
    with Image.open(capture) as image, Image.open(clean / reference) as frame:
        assert image.format == "PNG" and image.mode == "P"
        assert image.size == frame.size
        assert ImageChops.difference(image.convert("RGB"), frame).getbbox() is None
with (Image.open(clean / "frame.ppm") as frame,
      Image.open(root / "saved.ppm") as saved,
      Image.open(out / "screencapturefailed" / "failed.ppm") as failed):
    assert ImageChops.difference(frame, saved).getbbox() is not None
    assert ImageChops.difference(frame, failed).getbbox() is not None
    assert ImageChops.difference(saved, failed).getbbox() is not None
EOF
then
    pass "screencapture: shared sequence continues after restart and feedback stays out of the PNGs"
else
    fail "screencapture" "wrong PNG contents or filenames (see out/screencapture)"
fi

run webcapture 50 "" '140 webui capture\n140 capture-result timeout\n150 webui capture\n150 webui capture\n150 capture-result\n160 capture-result\n180 quit\n'
check_log webcapture "screen capture result: timed out" "a request can be cancelled before a frame"
check_log webcapture "screen capture request: busy" "another request cannot replace a pending one"
check_log webcapture "screen capture result: pending" "a queued request does not report early success"
check_log webcapture "screen capture result: 000001-atari\\.png" "the Web UI receives the saved filename"

echo "Norwegian keyboard"
# tap FRAME USAGE [MODIFIER]: script lines pressing a key (USB HID usage) at
# FRAME, with MODIFIER (0xe1 Shift, 0xe6 AltGr) held around it.
tap() {
    if [ $# -gt 2 ]; then
        printf '%d key %s 1\\n%d key %s 1\\n%d key %s 0\\n%d key %s 0\\n' \
            $1 $3 $(($1 + 1)) $2 $(($1 + 3)) $2 $(($1 + 4)) $3
    else
        printf '%d key %s 1\\n%d key %s 0\\n' $1 $2 $(($1 + 2)) $2
    fi
}
# Shift+7, AltGr+2, Shift+0, +, Shift+¨, AltGr+8, |, Shift+<, å, ø, a type
# "/@=+^[|>A" (å and ø have no Atari key).
run keyboardno 50 "keyboard=no" "$(tap 160 0x24 0xe1)$(tap 168 0x1f 0xe6)$(tap 176 0x27 0xe1)$(tap 184 0x2d)$(tap 190 0x30 0xe1)$(tap 198 0x25 0xe6)$(tap 206 0x35)$(tap 212 0x64 0xe1)$(tap 220 0x2f)$(tap 226 0x33)$(tap 232 0x04)260 shot typed.ppm\n270 quit\n"
check_image keyboardno typed
# In the menus å, ø and æ can be typed: Network (one up from Emulator Menu),
# Wi-Fi Network (two down), type "åøæÅa" and Return.
run keyboardnomenu 50 "keyboard=no" "150 key 0x3a 1\n152 key 0x3a 0\n170 key 0x52 1\n172 key 0x52 0\n175 key 0x52 1\n177 key 0x52 0\n180 key 0x28 1\n182 key 0x28 0\n200 key 0x51 1\n202 key 0x51 0\n208 key 0x51 1\n210 key 0x51 0\n216 key 0x28 1\n218 key 0x28 0\n$(tap 240 0x2f)$(tap 248 0x33)$(tap 256 0x34)$(tap 264 0x2f 0xe1)$(tap 272 0x04)300 shot edit.ppm\n310 key 0x28 1\n312 key 0x28 0\n340 quit\n"
check_image keyboardnomenu edit
if grep -q 'ssid="åøæÅa"' "$OUT/keyboardnomenu/wpa_supplicant.conf" 2>/dev/null; then
    pass "keyboardnomenu: name typed with å, ø and æ saved"
else
    fail "keyboardnomenu" "wpa_supplicant.conf doesn't have ssid=\"åøæÅa\" (see out/keyboardnomenu)"
fi

echo "BMA800XL menu with the keyboard"
run menu 50 "" '150 key 0x3a 1\n152 key 0x3a 0\n180 shot menu.ppm\n190 key 0x29 1\n192 key 0x29 0\n220 shot back.ppm\n230 quit\n'
check_image menu menu
check_image menu back

echo "atari800's menu from the BMA800XL menu"
run emumenu 50 "" '150 key 0x3a 1\n152 key 0x3a 0\n180 key 0x28 1\n182 key 0x28 0\n210 shot menu.ppm\n220 quit\n'
check_image emumenu menu

echo "GPIO joystick menu navigation"
for port in 0 1; do
    run "gpiomenu$port" 50 "gpio_joysticks=1" "150 key 0x3a 1\n152 key 0x3a 0\n170 gpio $port 0x02\n172 gpio $port 0\n190 gpio $port 0x01\n192 gpio $port 0\n210 gpio $port 0x10\n212 gpio $port 0\n240 shot menu.ppm\n250 quit\n"
    if cmp -s "$OUT/gpiomenu$port/menu.ppm" "$OUT/emumenu/menu.ppm"; then
        pass "gpiomenu$port: down, up and fire open the emulator menu"
    else
        fail "gpiomenu$port" "GPIO navigation differs from keyboard navigation"
    fi
done

echo "Alt+D goes straight to atari800's disk menu"
run altd 50 "" '150 key 0xe2 1\n152 key 0x07 1\n154 key 0x07 0\n156 key 0xe2 0\n190 shot disks.ppm\n200 quit\n'
check_image altd disks

echo "Alt+Y: atari800's System Settings, without its Video system item"
run altsystem 50 "" '150 key 0xe2 1\n152 key 0x1c 1\n154 key 0x1c 0\n156 key 0xe2 0\n190 shot system.ppm\n200 quit\n'
check_image altsystem system

echo "German keyboard"
# Shift+7, AltGr+Q, Shift+0, +, ^, AltGr+8, AltGr+9, AltGr+ß, AltGr+<,
# Shift+<, Shift+ß, #, Shift+#, ü, Shift+A, the Z key, the Y key type what
# the US layout types for "/@=+^[]\|>?#'Ayz" (ü has no Atari key).
run keyboardus 50 "" "160 type /@=+^[]\\\\|>?#'Ayz\n260 shot typed.ppm\n270 quit\n"
run keyboardde 50 "keyboard=de" "$(tap 160 0x24 0xe1)$(tap 168 0x14 0xe6)$(tap 176 0x27 0xe1)$(tap 184 0x30)$(tap 190 0x35)$(tap 196 0x25 0xe6)$(tap 204 0x26 0xe6)$(tap 212 0x2d 0xe6)$(tap 220 0x64 0xe6)$(tap 228 0x64 0xe1)$(tap 236 0x2d 0xe1)$(tap 244 0x32)$(tap 250 0x32 0xe1)$(tap 258 0x2f)$(tap 264 0x04 0xe1)$(tap 272 0x1d)$(tap 278 0x1c)320 shot typed.ppm\n330 quit\n"
if [ -f "$OUT/keyboardus/typed.ppm" ] && cmp -s "$OUT/keyboardde/typed.ppm" "$OUT/keyboardus/typed.ppm"; then
    pass "keyboardde: Shift, AltGr, Y and Z type as printed"
else
    fail "keyboardde" "typed text differs from the US layout's (see out/keyboardde, out/keyboardus)"
fi
# Alt with the key printed Y opens System Settings, as Alt+Y does on a US
# keyboard.
run altsystemde 50 "keyboard=de" '150 key 0xe2 1\n152 key 0x1d 1\n154 key 0x1d 0\n156 key 0xe2 0\n190 shot system.ppm\n200 quit\n'
if [ -f "$OUT/altsystem/system.ppm" ] && cmp -s "$OUT/altsystemde/system.ppm" "$OUT/altsystem/system.ppm"; then
    pass "altsystemde: Alt+Y on the German Y key"
else
    fail "altsystemde" "Alt+Y on the German Y key doesn't open System Settings"
fi
# In the menus ä, ö, ü, ß and AltGr+Q's @ can be typed: Wi-Fi Network as
# in keyboardnomenu, type "äöüÄß@" and Return.
run keyboarddemenu 50 "keyboard=de" "150 key 0x3a 1\n152 key 0x3a 0\n170 key 0x52 1\n172 key 0x52 0\n175 key 0x52 1\n177 key 0x52 0\n180 key 0x28 1\n182 key 0x28 0\n200 key 0x51 1\n202 key 0x51 0\n208 key 0x51 1\n210 key 0x51 0\n216 key 0x28 1\n218 key 0x28 0\n$(tap 240 0x34)$(tap 248 0x33)$(tap 256 0x2f)$(tap 264 0x34 0xe1)$(tap 272 0x2d)$(tap 280 0x14 0xe6)310 key 0x28 1\n312 key 0x28 0\n340 quit\n"
if grep -q 'ssid="äöüÄß@"' "$OUT/keyboarddemenu/wpa_supplicant.conf" 2>/dev/null; then
    pass "keyboarddemenu: name typed with ä, ö, ü, ß and AltGr+Q saved"
else
    fail "keyboarddemenu" "wpa_supplicant.conf doesn't have ssid=\"äöüÄß@\" (see out/keyboarddemenu)"
fi

echo "Atari key"
# The key left of 1 then A types an inverse A on a US keyboard; the left
# Windows key does the same on US and German keyboards.
run atarikeyplain 50 "" "$(tap 160 0x04)200 shot typed.ppm\n210 quit\n"
run atarikeygrave 50 "" "$(tap 160 0x35)$(tap 170 0x04)200 shot typed.ppm\n210 quit\n"
run atarikeygui 50 "" "$(tap 160 0xe3)$(tap 170 0x04)200 shot typed.ppm\n210 quit\n"
run atarikeyguide 50 "keyboard=de" "$(tap 160 0xe3)$(tap 170 0x04)200 shot typed.ppm\n210 quit\n"
if [ -f "$OUT/atarikeygrave/typed.ppm" ] && [ -f "$OUT/atarikeyplain/typed.ppm" ] \
    && ! cmp -s "$OUT/atarikeygrave/typed.ppm" "$OUT/atarikeyplain/typed.ppm"; then
    pass "atarikeygrave: the key left of 1 is the Atari key"
else
    fail "atarikeygrave" "the key left of 1 then A types the same as A alone (see out/atarikeygrave)"
fi
for name in atarikeygui atarikeyguide; do
    if [ -f "$OUT/atarikeygrave/typed.ppm" ] && cmp -s "$OUT/$name/typed.ppm" "$OUT/atarikeygrave/typed.ppm"; then
        pass "$name: the left Windows key is the Atari key"
    else
        fail "$name" "the left Windows key then A differs from the key left of 1 then A (see out/$name)"
    fi
done

echo "Joystick test"
# Controllers is one down from Emulator Menu; Joystick Test is eight down
# from the top of Controllers.
run joytest 50 "" '1 pad 0 0\n150 key 0x3a 1\n152 key 0x3a 0\n170 key 0x51 1\n172 key 0x51 0\n180 key 0x28 1\n182 key 0x28 0\n200 key 0x51 1\n202 key 0x51 0\n208 key 0x51 1\n210 key 0x51 0\n216 key 0x51 1\n218 key 0x51 0\n224 key 0x51 1\n226 key 0x51 0\n232 key 0x51 1\n234 key 0x51 0\n240 key 0x51 1\n242 key 0x51 0\n248 key 0x51 1\n250 key 0x51 0\n256 key 0x51 1\n258 key 0x51 0\n264 key 0x28 1\n266 key 0x28 0\n300 pad 0 0x8000\n320 shot right.ppm\n330 pad 0 0x8001\n350 shot fire.ppm\n360 pad 0 0\n370 pad 0 0x2\n375 pad 0 0\n400 shot back.ppm\n410 quit\n'
check_image joytest right
check_image joytest fire
check_image joytest back

echo "Clock status and manual sync in the Network menu"
BMA_IP=192.0.2.1 run clock 50 'network=wifi' \
    "$(tap 150 0x3a)$(tap 170 0x52)$(tap 175 0x52)$(tap 180 0x28)$(for f in 200 210 220 230 240 250 260 270; do tap "$f" 0x51; done)280 shot retry.ppm\n$(tap 290 0x28)450 shot synced.ppm\n$(tap 460 0x28)480 shot syncing.ppm\n600 shot refreshed.ppm\n610 quit\n"
check_image clock retry
check_log clock 'manual clock sync' "Sync Time Now requested a retry"
check_image clock synced
if [ ! -s "$OUT/clock/syncing.ppm" ] || cmp -s "$OUT/clock/synced.ppm" "$OUT/clock/syncing.ppm"; then
    fail clock "no visible change during the second sync"
fi
cmp "$OUT/clock/synced.ppm" "$OUT/clock/refreshed.ppm" || fail clock "sync indicator did not clear"

echo "Wi-Fi scan"
# Network is one up from Emulator Menu; Scan is one down in Network. Choose
# the strongest network, which needs a password: the Network page comes
# back with the password next, which is typed there.
mkdir -p "$OUT/wifiscan"
(cd "$OUT/wifiscan" && printf '150 key 0x3a 1\n152 key 0x3a 0\n170 key 0x52 1\n172 key 0x52 0\n175 key 0x52 1\n177 key 0x52 0\n180 key 0x28 1\n182 key 0x28 0\n200 key 0x51 1\n202 key 0x51 0\n210 key 0x28 1\n212 key 0x28 0\n240 shot list.ppm\n250 key 0x28 1\n252 key 0x28 0\n280 shot network.ppm\n290 key 0x28 1\n292 key 0x28 0\n310 type secret123\\n\n370 quit\n' \
    | BMA_WIFI=1 BMA_REFRESH=50 BMA_CMDLINE="root=." timeout 600 "$SIM" > log.txt 2>&1)
check_image wifiscan list
check_image wifiscan network
if grep -q 'ssid="StdWiFiPoint"' "$OUT/wifiscan/wpa_supplicant.conf" 2>/dev/null \
   && grep -q 'psk="secret123"' "$OUT/wifiscan/wpa_supplicant.conf" \
   && grep -q '^network=wifi' "$OUT/wifiscan/bma800xl-global.cfg" 2>/dev/null; then
    pass "wifiscan: network and password saved"
else
    fail "wifiscan" "wpa_supplicant.conf or bma800xl-global.cfg not as expected (see out/wifiscan)"
fi
# A network name in UTF-8: listed and shown with its own letters (the list's
# columns still line up), and the line editor deletes a whole character.
# Choose it (one down), then edit the name: Left 3 times puts the cursor
# after "Kåffé", Backspace leaves "KåffØst".
mkdir -p "$OUT/wifiutf8"
(cd "$OUT/wifiutf8" && printf '150 key 0x3a 1\n152 key 0x3a 0\n170 key 0x52 1\n172 key 0x52 0\n175 key 0x52 1\n177 key 0x52 0\n180 key 0x28 1\n182 key 0x28 0\n200 key 0x51 1\n202 key 0x51 0\n210 key 0x28 1\n212 key 0x28 0\n240 key 0x51 1\n242 key 0x51 0\n250 shot list.ppm\n260 key 0x28 1\n262 key 0x28 0\n290 shot network.ppm\n300 key 0x51 1\n302 key 0x51 0\n310 key 0x28 1\n312 key 0x28 0\n320 key 0x50 1\n322 key 0x50 0\n328 key 0x50 1\n330 key 0x50 0\n336 key 0x50 1\n338 key 0x50 0\n380 shot edit.ppm\n390 key 0x2a 1\n392 key 0x2a 0\n400 shot edited.ppm\n410 key 0x28 1\n412 key 0x28 0\n440 quit\n' \
    | BMA_WIFI=1 BMA_REFRESH=50 BMA_CMDLINE="root=." timeout 600 "$SIM" > log.txt 2>&1)
check_image wifiutf8 list
check_image wifiutf8 network
check_image wifiutf8 edit
check_image wifiutf8 edited
if grep -q 'ssid="KåffØst"' "$OUT/wifiutf8/wpa_supplicant.conf" 2>/dev/null; then
    pass "wifiutf8: edited name saved"
else
    fail "wifiutf8" "wpa_supplicant.conf doesn't have ssid=\"KåffØst\" (see out/wifiutf8)"
fi
run wifioff 50 "" '150 key 0x3a 1\n152 key 0x3a 0\n170 key 0x52 1\n172 key 0x52 0\n175 key 0x52 1\n177 key 0x52 0\n180 key 0x28 1\n182 key 0x28 0\n200 key 0x51 1\n202 key 0x51 0\n210 key 0x28 1\n212 key 0x28 0\n240 shot off.ppm\n250 quit\n'
check_image wifioff off

echo "A setting changed in the menu is saved"
# Controllers, then Keypad is Joystick 1 (four down) to switch it off.
run setting 50 "" '150 key 0x3a 1\n152 key 0x3a 0\n170 key 0x51 1\n172 key 0x51 0\n180 key 0x28 1\n182 key 0x28 0\n200 key 0x51 1\n202 key 0x51 0\n210 key 0x51 1\n212 key 0x51 0\n220 key 0x51 1\n222 key 0x51 0\n230 key 0x51 1\n232 key 0x51 0\n240 key 0x28 1\n242 key 0x28 0\n270 shot controllers.ppm\n280 quit\n'
if grep -q "^keypad_joystick=0" "$OUT/setting/bma800xl.cfg" 2>/dev/null; then
    pass "setting: bma800xl.cfg has keypad_joystick=0"
else
    fail "setting" "keypad_joystick=0 not saved to bma800xl.cfg"
fi
check_image setting controllers

echo "A profile boots with its own files"
# The same change as above, in a profile: saved to the profile's
# bma800xl.cfg, and atari800 uses the profile's atari800.cfg.
mkdir -p "$OUT/profile/profiles/test"
printf 'config_version=1\nprofile=test\n' > "$OUT/profile/profiles/active.txt"
printf 'config_version=1\nname=Test\n' > "$OUT/profile/profiles/test/profile.txt"
printf 'Atari800\nDISABLE_BASIC=1\n' > "$OUT/profile/profiles/test/atari800.cfg"
run profile 50 "" '150 key 0x3a 1\n152 key 0x3a 0\n170 key 0x51 1\n172 key 0x51 0\n180 key 0x28 1\n182 key 0x28 0\n200 key 0x51 1\n202 key 0x51 0\n210 key 0x51 1\n212 key 0x51 0\n220 key 0x51 1\n222 key 0x51 0\n230 key 0x51 1\n232 key 0x51 0\n240 key 0x28 1\n242 key 0x28 0\n280 quit\n'
check_log profile "\\[sim\\] Profile: Test$" "the profile is running"
check_log profile "Reading Atari800 config file: \\./profiles/test/atari800\\.cfg" "atari800 uses the profile's atari800.cfg"
if grep -q "^keypad_joystick=0" "$OUT/profile/profiles/test/bma800xl.cfg" 2>/dev/null &&
   [ ! -e "$OUT/profile/bma800xl.cfg" ] && [ ! -e "$OUT/profile/atari800.cfg" ] &&
   grep -q "^DISABLE_BASIC=1" "$OUT/profile/profiles/test/atari800.cfg"; then
    pass "profile: settings saved in the profile only"
else
    fail "profile" "settings not saved in profiles/test only (see out/profile)"
fi

# make_profile NAME: a hand-made profile Test (NTSC) in out/NAME, with Main
# running, or Test with ACTIVE=1.
make_profile() {
    mkdir -p "$OUT/$1/profiles/test"
    [ "$2" = 1 ] && printf 'config_version=1\nprofile=test\n' > "$OUT/$1/profiles/active.txt"
    printf 'config_version=1\nname=Test\n' > "$OUT/$1/profiles/test/profile.txt"
    printf 'config_version=1\ntv=ntsc\n' > "$OUT/$1/profiles/test/bma800xl.cfg"
    printf 'Atari800\nDISABLE_BASIC=1\n' > "$OUT/$1/profiles/test/atari800.cfg"
}

echo "Profiles menu: new, switch, rename and delete"
# New Profile from Current Settings, from Main: saved, made the power-on
# profile, and a reboot.
run profilenew 50 "" '150 key 0x3a 1\n152 key 0x3a 0\n160 key 0x52 1\n162 key 0x52 0\n170 key 0x28 1\n172 key 0x28 0\n180 key 0x51 1\n182 key 0x51 0\n190 key 0x28 1\n192 key 0x28 0\n210 type Games\\n\n280 quit\n'
check_log profilenew "Writing config file: \\./profiles/games/atari800\\.cfg" "atari800.cfg saved in the new profile"
check_log profilenew "reboot requested" "reboots into the new profile"
if grep -qx 'profile=games' "$OUT/profilenew/profiles/active.txt" 2>/dev/null &&
   grep -qx 'name=Games' "$OUT/profilenew/profiles/games/profile.txt" 2>/dev/null &&
   grep -qx 'config_version=1' "$OUT/profilenew/profiles/games/bma800xl.cfg" 2>/dev/null; then
    pass "profilenew: Games made and starts at power-on"
else
    fail "profilenew" "profiles/games or active.txt not as expected (see out/profilenew)"
fi

# Select Profile, Test's page (with its disk set's disks), Switch:
# active.txt names it, video.txt has its mode, NTSC 1080p.
make_profile profileswitch 0
printf 'resolution=1920x1080\ndisk_set=disks.set\n' >> "$OUT/profileswitch/profiles/test/bma800xl.cfg"
printf 'disks/dos.atr\nEmpty\nOff\ngames.atr\nEmpty\nEmpty\nEmpty\nEmpty\n' > "$OUT/profileswitch/disks.set"
printf 'include video.txt\n' > "$OUT/profileswitch/config.txt"
run profileswitch 50 "" '150 key 0x3a 1\n152 key 0x3a 0\n160 key 0x52 1\n162 key 0x52 0\n170 key 0x28 1\n172 key 0x28 0\n180 key 0x28 1\n182 key 0x28 0\n190 key 0x51 1\n192 key 0x51 0\n200 key 0x28 1\n202 key 0x28 0\n220 shot page.ppm\n230 key 0x52 1\n232 key 0x52 0\n240 key 0x28 1\n242 key 0x28 0\n290 quit\n'
check_log profileswitch "reboot requested" "reboots into the profile chosen"
check_image profileswitch page
if grep -qx 'profile=test' "$OUT/profileswitch/profiles/active.txt" 2>/dev/null &&
   grep -qx 'sdtv_mode=0' "$OUT/profileswitch/video.txt" 2>/dev/null &&
   grep -qx 'hdmi_mode=16' "$OUT/profileswitch/video.txt"; then
    pass "profileswitch: Test starts at power-on, video.txt NTSC 1080p"
else
    fail "profileswitch" "active.txt or video.txt not as expected (see out/profileswitch)"
fi
if grep -qx 'resolution=1280x720' "$OUT/profileswitch/bma800xl.cfg" 2>/dev/null; then
    pass "profileswitch: Main's 720p saved on leaving it"
else
    fail "profileswitch" "Main's resolution not saved in bma800xl.cfg"
fi

# The same with a video.txt edited by hand: it is left as it is.
make_profile profilevideo 0
printf 'include video.txt\n' > "$OUT/profilevideo/config.txt"
printf 'hdmi_group=2\nhdmi_mode=87\n' > "$OUT/profilevideo/video.txt"
run profilevideo 50 "" '150 key 0x3a 1\n152 key 0x3a 0\n160 key 0x52 1\n162 key 0x52 0\n170 key 0x28 1\n172 key 0x28 0\n180 key 0x28 1\n182 key 0x28 0\n190 key 0x51 1\n192 key 0x51 0\n200 key 0x28 1\n202 key 0x28 0\n230 key 0x52 1\n232 key 0x52 0\n240 key 0x28 1\n242 key 0x28 0\n290 quit\n'
check_log profilevideo "video.txt edited by hand" "a video.txt edited by hand is noted in the log"
if [ "$(cat "$OUT/profilevideo/video.txt")" = "$(printf 'hdmi_group=2\nhdmi_mode=87')" ] &&
   grep -qx 'profile=test' "$OUT/profilevideo/profiles/active.txt" 2>/dev/null; then
    pass "profilevideo: switched, video.txt left as it is"
else
    fail "profilevideo" "video.txt changed or not switched (see out/profilevideo)"
fi

# Rename Profile, with Test running.
make_profile profilerename 1
run profilerename 50 "" '150 key 0x3a 1\n152 key 0x3a 0\n160 key 0x52 1\n162 key 0x52 0\n170 key 0x28 1\n172 key 0x28 0\n180 key 0x51 1\n182 key 0x51 0\n190 key 0x51 1\n192 key 0x51 0\n200 key 0x28 1\n202 key 0x28 0\n210 key 0x2a 1\n212 key 0x2a 0\n220 key 0x2a 1\n222 key 0x2a 0\n230 key 0x2a 1\n232 key 0x2a 0\n240 key 0x2a 1\n242 key 0x2a 0\n260 type Demo\\n\n330 quit\n'
if grep -qx 'name=Demo' "$OUT/profilerename/profiles/test/profile.txt" 2>/dev/null; then
    pass "profilerename: renamed Demo"
else
    fail "profilerename" "profile.txt not renamed (see out/profilerename)"
fi

# Delete Profile, with Main running.
make_profile profiledelete 0
run profiledelete 50 "" '150 key 0x3a 1\n152 key 0x3a 0\n160 key 0x52 1\n162 key 0x52 0\n170 key 0x28 1\n172 key 0x28 0\n180 key 0x51 1\n182 key 0x51 0\n190 key 0x51 1\n192 key 0x51 0\n200 key 0x28 1\n202 key 0x28 0\n210 key 0x28 1\n212 key 0x28 0\n220 key 0x52 1\n222 key 0x52 0\n230 key 0x28 1\n232 key 0x28 0\n240 key 0x28 1\n242 key 0x28 0\n270 quit\n'
if [ ! -e "$OUT/profiledelete/profiles/test" ]; then
    pass "profiledelete: Test deleted"
else
    fail "profiledelete" "profiles/test still there (see out/profiledelete)"
fi

echo "Per-port gamepad button editor and keyboard capture"
run padmapping 50 "" '1 pad 0 0\n1 padname 0 Generic USB Controller\n150 key 0x3a 1\n152 key 0x3a 0\n170 key 0x51 1\n172 key 0x51 0\n180 key 0x28 1\n182 key 0x28 0\n200 key 0x28 1\n202 key 0x28 0\n220 key 0x4f 1\n222 key 0x4f 0\n240 key 0x28 1\n242 key 0x28 0\n260 key 0x28 1\n262 key 0x28 0\n280 pad 0 1\n282 pad 0 0\n300 key 0x51 1\n302 key 0x51 0\n320 key 0x28 1\n322 key 0x28 0\n340 key 0x51 1\n342 key 0x51 0\n360 key 0x51 1\n362 key 0x51 0\n380 key 0x28 1\n382 key 0x28 0\n400 key 0x28 1\n402 key 0x28 0\n420 pad 0 2\n422 pad 0 0\n440 key 0x28 1\n442 key 0x28 0\n460 key 0x28 1\n462 key 0x28 0\n480 key 0x0d 1\n482 key 0x0d 0\n510 shot mapping.ppm\n520 quit\n'
if grep -qx 'joy1_buttons=2,1013,2,1040,7,20,3,4' "$OUT/padmapping/bma800xl.cfg" 2>/dev/null; then
    pass "padmapping: Option and captured J saved for port 1"
else
    fail "padmapping" "button editor did not save the expected mapping"
fi

echo "Restore default gamepad buttons"
mapping_menu_script='150 key 0x3a 1\n152 key 0x3a 0\n170 key 0x51 1\n172 key 0x51 0\n180 key 0x28 1\n182 key 0x28 0\n200 key 0x28 1\n202 key 0x28 0\n220 key 0x4f 1\n222 key 0x4f 0\n240 key 0x28 1\n242 key 0x28 0\n'
mapping_script=$mapping_menu_script
for frame in 260 276 292 308 324 340 356 372 388 404 420 436 452; do
    mapping_script+="$(tap "$frame" 0x51)"
done
mapping_script+='480 key 0x28 1\n482 key 0x28 0\n510 quit\n'
run paddefaults 50 "joy1_buttons=2,1013,2,1040,0,0,3,4" "$mapping_script"
if grep -qx 'joy1_buttons=default' "$OUT/paddefaults/bma800xl.cfg" 2>/dev/null \
    && grep -qx 'joy1_buttons2=default' "$OUT/paddefaults/bma800xl.cfg"; then
    pass "paddefaults: device defaults restored and saved"
else
    fail "paddefaults" "default buttons were not saved"
fi

echo "Named connected controller selection"
run paddevices 50 "" '1 pad 0 0\n1 padname 0 8BitDo M30 2.4G\n1 pad 1 0\n1 padname 1 Xbox Controller\n150 key 0x3a 1\n152 key 0x3a 0\n170 key 0x51 1\n172 key 0x51 0\n180 key 0x28 1\n182 key 0x28 0\n200 key 0x28 1\n202 key 0x28 0\n220 key 0x28 1\n222 key 0x28 0\n250 shot devices.ppm\n260 key 0x51 1\n262 key 0x51 0\n280 key 0x28 1\n282 key 0x28 0\n300 shot selected.ppm\n310 quit\n'
if grep -qx 'joy1_pad=1' "$OUT/paddevices/bma800xl.cfg" 2>/dev/null; then
    pass "paddevices: connected controller selected by name"
else
    fail "paddevices" "named device selection was not saved"
fi

echo "Per-port direction, axis, dead-zone and diagonal menus"
run padinputsettings 50 "" '1 pad 0 0\n1 padaxis 0 2 0 -100 100\n1 padaxis 0 3 0 -100 100\n150 key 0x3a 1\n152 key 0x3a 0\n170 key 0x51 1\n172 key 0x51 0\n180 key 0x28 1\n182 key 0x28 0\n200 key 0x28 1\n202 key 0x28 0\n220 key 0x51 1\n222 key 0x51 0\n240 key 0x51 1\n242 key 0x51 0\n260 key 0x28 1\n262 key 0x28 0\n280 key 0x51 1\n282 key 0x51 0\n320 key 0x28 1\n322 key 0x28 0\n340 key 0x51 1\n342 key 0x51 0\n360 key 0x28 1\n362 key 0x28 0\n380 key 0x51 1\n382 key 0x51 0\n400 key 0x51 1\n402 key 0x51 0\n420 key 0x51 1\n422 key 0x51 0\n440 key 0x28 1\n442 key 0x28 0\n460 key 0x51 1\n462 key 0x51 0\n480 key 0x28 1\n482 key 0x28 0\n500 key 0x52 1\n502 key 0x52 0\n520 key 0x52 1\n522 key 0x52 0\n540 key 0x28 1\n542 key 0x28 0\n560 key 0x51 1\n562 key 0x51 0\n580 key 0x28 1\n582 key 0x28 0\n600 key 0x51 1\n602 key 0x51 0\n620 key 0x51 1\n622 key 0x51 0\n640 key 0x28 1\n642 key 0x28 0\n660 shot configured.ppm\n680 quit\n'
if grep -qx 'joy1_input=2,2,40,2' "$OUT/padinputsettings/bma800xl.cfg" 2>/dev/null \
    && ! grep -q '^joy2_input=' "$OUT/padinputsettings/bma800xl.cfg"; then
    pass "padinputsettings: all four options saved for port 1 only"
else
    fail "padinputsettings" "joystick options were not saved as expected"
fi

# The simulator supplies saved settings through BMA_CMDLINE on a fresh run.
saved_input=$(grep '^joy1_input=' "$OUT/padinputsettings/bma800xl.cfg")
run padinputsettings 50 "$saved_input" '1 pad 0 0\n1 padaxis 0 2 0 -100 100\n1 padaxis 0 3 0 -100 100\n150 key 0x3a 1\n152 key 0x3a 0\n170 key 0x51 1\n172 key 0x51 0\n180 key 0x28 1\n182 key 0x28 0\n200 key 0x51 1\n202 key 0x51 0\n208 key 0x51 1\n210 key 0x51 0\n216 key 0x51 1\n218 key 0x51 0\n224 key 0x51 1\n226 key 0x51 0\n232 key 0x51 1\n234 key 0x51 0\n240 key 0x51 1\n242 key 0x51 0\n248 key 0x51 1\n250 key 0x51 0\n256 key 0x51 1\n258 key 0x51 0\n264 key 0x28 1\n266 key 0x28 0\n300 padaxis 0 2 80 -100 100\n320 shot right.ppm\n330 pad 0 1\n350 shot fire.ppm\n360 pad 0 0\n360 padhat 0 1\n380 shot ignoredhat.ppm\n400 quit\n'
if python3 - "$OUT/padinputsettings" "$HERE/expected" <<'EOF'
import sys
from pathlib import Path
from PIL import Image, ImageChops
root, expected = map(Path, sys.argv[1:])
for actual, reference in (("right", "right"), ("fire", "fire"), ("ignoredhat", "right")):
    a = Image.open(root / (actual + ".ppm")).convert("RGB")
    b = Image.open(expected / ("joytest-" + reference + ".png")).convert("RGB")
    assert ImageChops.difference(a, b).getbbox() is None, actual + " differs from expected joystick state"
EOF
then
    pass "padinputsettings: reloaded axis pair drives joystick/fire and ignores D-pad"
else
    fail "padinputsettings" "saved axis configuration did not drive the Atari joystick correctly"
fi

echo "Axis menu has Automatic and four zero-based pairs"
run padaxischoices 50 "" '1 pad 0 0\n150 key 0x3a 1\n152 key 0x3a 0\n170 key 0x51 1\n172 key 0x51 0\n180 key 0x28 1\n182 key 0x28 0\n200 key 0x28 1\n202 key 0x28 0\n220 key 0x51 1\n222 key 0x51 0\n230 key 0x51 1\n232 key 0x51 0\n240 key 0x51 1\n242 key 0x51 0\n260 key 0x28 1\n262 key 0x28 0\n280 key 0x51 1\n282 key 0x51 0\n300 key 0x51 1\n302 key 0x51 0\n320 key 0x51 1\n322 key 0x51 0\n330 key 0x51 1\n332 key 0x51 0\n335 key 0x51 1\n337 key 0x51 0\n340 key 0x28 1\n342 key 0x28 0\n360 quit\n'
if grep -qx 'joy1_input=1,3,50,0' "$OUT/padaxischoices/bma800xl.cfg" 2>/dev/null; then
    pass "padaxischoices: four numeric choices stop at 3 & 4, with automatic source by default"
else
    fail "padaxischoices" "unexpected axis choices or default direction source"
fi

echo "Joystick type set to paddles"
run padtype 50 "" '1 pad 0 0\n150 key 0x3a 1\n152 key 0x3a 0\n170 key 0x51 1\n172 key 0x51 0\n180 key 0x28 1\n182 key 0x28 0\n200 key 0x28 1\n202 key 0x28 0\n220 key 0x51 1\n222 key 0x51 0\n240 key 0x28 1\n242 key 0x28 0\n260 key 0x51 1\n262 key 0x51 0\n280 key 0x28 1\n282 key 0x28 0\n300 quit\n'
if grep -qx 'joy1_mode=paddles' "$OUT/padtype/bma800xl.cfg" 2>/dev/null \
    && ! grep -q '^joy2_mode=' "$OUT/padtype/bma800xl.cfg"; then
    pass "padtype: joystick 1 saved as paddles"
else
    fail "padtype" "paddle type was not saved for port 1"
fi

echo "M30 standard button order and physical-letter defaults"
run padm30order 50 "joy1_pad=1" '1 pad 0 0\n150 key 0x3a 1\n152 key 0x3a 0\n170 key 0x51 1\n172 key 0x51 0\n180 key 0x28 1\n182 key 0x28 0\n200 key 0x28 1\n202 key 0x28 0\n220 key 0x4f 1\n222 key 0x4f 0\n240 key 0x28 1\n242 key 0x28 0\n280 shot standard.ppm\n300 padname 0 8BitDo M30 2.4G\n310 shot m30.ppm\n320 quit\n'
if python3 - "$OUT/padm30order" <<'EOF'
import sys
from pathlib import Path
from PIL import Image, ImageChops
root = Path(sys.argv[1])
standard = Image.open(root / "standard.ppm").convert("RGB")
m30 = Image.open(root / "m30.ppm").convert("RGB")
buttons = (0, 48, standard.width, 112)
assert ImageChops.difference(standard.crop(buttons), m30.crop(buttons)).getbbox() is None, "M30 first eight buttons differ from standard order/defaults"
assert ImageChops.difference(standard, m30).getbbox(), "M30 profile was not displayed"
EOF
then
    pass "padm30order: A/B/X/Y/L/R/Select/Start match the standard menu and defaults"
else
    fail "padm30order" "M30 menu order or defaults differ"
fi

echo "M30 physical A confirms, Y does not, B goes back"
run padm30menu 50 "joy1_pad=1" '1 pad 0 0\n1 padname 0 8BitDo M30 2.4G\n150 key 0x3a 1\n152 key 0x3a 0\n170 key 0x51 1\n172 key 0x51 0\n180 key 0x28 1\n182 key 0x28 0\n210 shot before.ppm\n230 pad 0 1\n232 pad 0 0\n250 shot y.ppm\n270 pad 0 4\n272 pad 0 0\n290 shot a.ppm\n310 pad 0 2\n312 pad 0 0\n330 shot b.ppm\n340 quit\n'
if python3 - "$OUT/padm30menu" <<'EOF'
import sys
from pathlib import Path
from PIL import Image, ImageChops
root = Path(sys.argv[1])
before, y, a, b = [
    Image.open(root / name).convert("RGB")
    for name in ("before.ppm", "y.ppm", "a.ppm", "b.ppm")
]
assert ImageChops.difference(before, y).getbbox() is None, "physical Y activated a menu item"
assert ImageChops.difference(before, a).getbbox(), "physical A did not activate a menu item"
assert ImageChops.difference(before, b).getbbox() is None, "physical B did not return to the parent menu"
EOF
then
    pass "padm30menu: physical A confirms, Y ignored, B goes back"
else
    fail "padm30menu" "M30 menu controls do not match the physical buttons"
fi

echo "Live controller menu hotplug"
for screen in controllers port device buttons
do
    case "$screen" in
        controllers) navigation='200 key 0x51 1\n202 key 0x51 0\n' ;;
        port) navigation='200 key 0x28 1\n202 key 0x28 0\n220 key 0x51 1\n222 key 0x51 0\n' ;;
        device) navigation='200 key 0x28 1\n202 key 0x28 0\n220 key 0x28 1\n222 key 0x28 0\n240 key 0x51 1\n242 key 0x51 0\n' ;;
        buttons) navigation='200 key 0x28 1\n202 key 0x28 0\n220 key 0x4f 1\n222 key 0x4f 0\n240 key 0x28 1\n242 key 0x28 0\n' ;;
    esac
    run "padhotplug-$screen" 50 "joy1_pad=1" "150 key 0x3a 1\n152 key 0x3a 0\n170 key 0x51 1\n172 key 0x51 0\n180 key 0x28 1\n182 key 0x28 0\n${navigation}280 shot before.ppm\n300 pad 0 0\n300 padname 0 8BitDo M30 2.4G\n305 shot connected.ppm\n320 pad 0 -1\n325 shot after.ppm\n340 quit\n"
    if python3 - "$OUT/padhotplug-$screen" <<'EOF'
import sys
from pathlib import Path
from PIL import Image, ImageChops
root = Path(sys.argv[1])
before, connected, after = [
    Image.open(root / name).convert("RGB")
    for name in ("before.ppm", "connected.ppm", "after.ppm")
]
assert ImageChops.difference(before, connected).getbbox(), "connection not shown within five frames"
assert ImageChops.difference(before, after).getbbox() is None, "disconnect or highlight not restored within five frames"
EOF
    then
        pass "padhotplug-$screen: live connection/disconnection and highlight"
    else
        fail "padhotplug-$screen" "menu did not refresh correctly"
    fi
done

echo "Preserve device selection when another controller disconnects"
run padhotplug-selection 50 "" '1 pad 0 0\n1 padname 0 First Controller\n1 pad 1 0\n1 padname 1 Second Controller\n150 key 0x3a 1\n152 key 0x3a 0\n170 key 0x51 1\n172 key 0x51 0\n180 key 0x28 1\n182 key 0x28 0\n200 key 0x28 1\n202 key 0x28 0\n220 key 0x28 1\n222 key 0x28 0\n240 key 0x51 1\n242 key 0x51 0\n260 key 0x51 1\n262 key 0x51 0\n280 pad 0 -1\n300 key 0x28 1\n302 key 0x28 0\n320 quit\n'
if grep -qx 'joy1_pad=2' "$OUT/padhotplug-selection/bma800xl.cfg" 2>/dev/null; then
    pass "padhotplug-selection: highlighted device retained after list changes"
else
    fail "padhotplug-selection" "highlighted device changed after unplugging another pad"
fi

echo "Cancel button capture and unplug a controller"
run padcapturecancel 50 "" "1 pad 0 0\n${mapping_menu_script}250 shot before.ppm\n260 key 0x28 1\n262 key 0x28 0\n280 pad 0 0x100\n282 pad 0 0\n300 shot after.ppm\n310 quit\n"
if cmp -s "$OUT/padcapturecancel/before.ppm" "$OUT/padcapturecancel/after.ppm"; then
    pass "padcapturecancel: Home cancels capture without leaving the editor"
else
    fail "padcapturecancel" "capture cancellation changed or left the editor"
fi
run padcaptureunplug 50 "joy1_pad=1" "1 pad 0 0\n${mapping_menu_script}250 shot before.ppm\n260 key 0x28 1\n262 key 0x28 0\n280 pad 0 -1\n290 shot disconnected.ppm\n300 key 0x29 1\n302 key 0x29 0\n320 shot after.ppm\n330 quit\n"
if cmp -s "$OUT/padcaptureunplug/before.ppm" "$OUT/padcaptureunplug/after.ppm"; then
    pass "padcaptureunplug: unplugging returns safely to the editor"
else
    fail "padcaptureunplug" "unplugging did not return to the editor"
fi

echo "Logging switched to a file in the menu"
# Logging (six down from Emulator Menu), then File (two down from Off).
run logging 50 "" '150 key 0x3a 1\n152 key 0x3a 0\n170 key 0x51 1\n172 key 0x51 0\n180 key 0x51 1\n182 key 0x51 0\n190 key 0x51 1\n192 key 0x51 0\n200 key 0x51 1\n202 key 0x51 0\n206 key 0x51 1\n208 key 0x51 0\n210 key 0x51 1\n212 key 0x51 0\n214 key 0x28 1\n216 key 0x28 0\n230 key 0x51 1\n232 key 0x51 0\n236 key 0x51 1\n238 key 0x51 0\n246 key 0x28 1\n248 key 0x28 0\n270 shot menu.ppm\n280 quit\n'
check_log logging "logging: file" "the log goes to the file at once"
if grep -q "^enable_logging=file" "$OUT/logging/bma800xl-global.cfg" 2>/dev/null \
   && ! grep -q "^enable_logging=" "$OUT/logging/bma800xl.cfg" 2>/dev/null; then
    pass "logging: bma800xl-global.cfg has enable_logging=file"
else
    fail "logging" "enable_logging=file not saved to bma800xl-global.cfg only"
fi
check_image logging menu

echo "A sound buffer shorter than the board's shortest"
# audio_buffer_ms=20 on a board whose shortest is 40 (as the Pi 5): the
# sound opens at 40 ms, and the menu's Buffer starts at 40 ms. Sound (three
# down from Emulator Menu), Buffer (one down), then one down from 40 ms.
mkdir -p "$OUT/soundmin"
(cd "$OUT/soundmin" && printf '150 key 0x3a 1\n152 key 0x3a 0\n170 key 0x51 1\n172 key 0x51 0\n180 key 0x51 1\n182 key 0x51 0\n190 key 0x51 1\n192 key 0x51 0\n210 key 0x28 1\n212 key 0x28 0\n230 key 0x51 1\n232 key 0x51 0\n240 key 0x28 1\n242 key 0x28 0\n260 key 0x51 1\n262 key 0x51 0\n270 key 0x28 1\n272 key 0x28 0\n290 quit\n' \
    | BMA_SOUND_MIN_MS=40 BMA_REFRESH=50 BMA_CMDLINE="root=. audio_buffer_ms=20" timeout 600 "$SIM" > log.txt 2>&1)
check_log soundmin "Sound buffer 20 ms is too short on this Pi; using 40 ms" "the short buffer is logged"
check_log soundmin "sound open: [0-9] channel\(s\), 1764 frames" "the sound opens at 40 ms"
if grep -q "^audio_buffer_ms=60" "$OUT/soundmin/bma800xl-global.cfg" 2>/dev/null; then
    pass "soundmin: the menu offers 40 ms first"
else
    fail "soundmin" "audio_buffer_ms=60 not saved to bma800xl-global.cfg (see out/soundmin)"
fi

echo "Menu and file browser with a gamepad"
mkdir -p "$OUT/pad/games"
# Home, then A for the Emulator Menu and A for Run Atari Program.
run pad 50 "" '1 pad 0 0\n150 pad 0 0x100\n155 pad 0 0\n180 shot menu.ppm\n190 pad 0 1\n195 pad 0 0\n210 pad 0 1\n215 pad 0 0\n250 shot browser.ppm\n260 quit\n'
check_image pad menu
check_log pad "frame 250: saved browser.ppm" "file browser opened"

echo "Autostart a program"
mkdir -p "$OUT/xex"
python3 - "$OUT/xex/red.xex" <<'EOF'
import sys
# LDA #$34 / STA COLOR4 / STA COLOR2 / JMP * : a red screen
code = bytes([0xA9, 0x34, 0x8D, 0xC8, 0x02, 0x8D, 0xC6, 0x02, 0x4C, 0x08, 0x20])
xex = bytes([0xFF, 0xFF, 0x00, 0x20]) + (0x2000 + len(code) - 1).to_bytes(2, "little") + code
xex += bytes([0xE0, 0x02, 0xE1, 0x02, 0x00, 0x20])
open(sys.argv[1], "wb").write(xex)
EOF
run xex 50 "autostart=red.xex" '200 shot red.ppm\n210 quit\n'
check_image xex red

echo "A crash is written to the log"
mkdir -p "$OUT/crash"
python3 - "$OUT/crash/crash.xex" <<'EOF'
import sys
# LDA #$34 / LDX #$56 / CIM: the crash menu
code = bytes([0xA9, 0x34, 0xA2, 0x56, 0x02])
xex = bytes([0xFF, 0xFF, 0x00, 0x20]) + (0x2000 + len(code) - 1).to_bytes(2, "little") + code
xex += bytes([0xE0, 0x02, 0xE1, 0x02, 0x00, 0x20])
open(sys.argv[1], "wb").write(xex)
EOF
run crash 50 "autostart=crash.xex" '200 quit\n'
check_log crash 'Atari crashed: code \$02 \(CIM\) at \$2004' "the crash is logged"
check_log crash "A=34 X=56 " "the registers are logged"
check_log crash '\$1FFC: .* A9 34 A2 56 02 ' "the code around the crash is logged"

echo "A drive reply received at the wrong speed has a framing error"
# A boot disk that sends a status command through POKEY itself, as
# MyPicoDos does, and receives the reply at the drive's speed (divisor $28)
# and then at 1050 Turbo speed (divisor 6). The first must be OK, the
# second a framing error: MyPicoDos 4.05 crashed (CIM at $174D) when its
# 1050 Turbo probe succeeded (patch atari800_sio_framing_error.diff).
mkdir -p "$OUT/siospeed"
python3 - "$OUT/siospeed/sio.atr" <<'EOF'
import sys
def text(s):  # screen codes, $FF ends
    return [ord(c) - 0x20 for c in s] + [0xFF]
boot = bytes([
    0x00, 0x02, 0x00, 0x07, 0x06, 0x07,  # 2 boot sectors at $0700, run $0706
    0x78,                    # SEI
    0xA9, 0x28, 0x8D, 0x08, 0xD2,  # AUDCTL = $28 (channels 3+4, 1.79 MHz)
    0xA9, 0x00, 0x8D, 0x06, 0xD2,  # AUDF4 = 0
    0xA9, 0xA0, 0x8D, 0x07, 0xD2,  # AUDC4 = $A0 (silent)
    0xA2, 0x28, 0x20, 0x2D, 0x07,  # LDX #$28 / JSR probe
    0xA0, 0x50, 0x20, 0x9D, 0x07,  # LDY #80 / JSR show (line 2)
    0xA2, 0x06, 0x20, 0x2D, 0x07,  # LDX #$06 / JSR probe
    0xA0, 0x78, 0x20, 0x9D, 0x07,  # LDY #120 / JSR show (line 3)
    0x4C, 0x2A, 0x07,        # JMP *
    # $072D probe: status command, reply received at divisor X; returns
    # the SKSTAT bits of all 7 reply bytes ANDed (bit 7 clear: framing error)
    0xA9, 0x28, 0x8D, 0x04, 0xD2,  # AUDF3 = $28
    0xA9, 0x34, 0x8D, 0x03, 0xD3,  # PBCTL = $34 (command line on)
    0xA9, 0x23, 0x8D, 0x0F, 0xD2,  # SKCTL = $23 (send)
    0x8D, 0x0A, 0xD2,        # SKRES
    0xA0, 0x00,              # LDY #0
    0xA9, 0x00, 0x8D, 0x0E, 0xD2,  # send: IRQEN = 0
    0xA9, 0x10, 0x8D, 0x0E, 0xD2,  # IRQEN = $10 (output needed)
    0xB9, 0xB0, 0x07,        # LDA frame,Y
    0x8D, 0x0D, 0xD2,        # STA SEROUT
    0xAD, 0x0E, 0xD2, 0x29, 0x10, 0xD0, 0xF9,  # wait for output needed
    0xC8, 0xC0, 0x05, 0xD0, 0xE4,  # INY / CPY #5 / BNE send
    0xAD, 0x0E, 0xD2, 0x29, 0x08, 0xD0, 0xF9,  # wait for output done
    0x8E, 0x04, 0xD2,        # AUDF3 = X
    0xA9, 0x13, 0x8D, 0x0F, 0xD2,  # SKCTL = $13 (receive)
    0x8D, 0x0A, 0xD2,        # SKRES
    0xA9, 0x3C, 0x8D, 0x03, 0xD3,  # PBCTL = $3C (command line off)
    0xA9, 0xFF, 0x85, 0x80,  # $80 = $FF
    0xA0, 0x07,              # LDY #7 (ACK, C, 4 bytes, checksum)
    0xA9, 0x00, 0x8D, 0x0E, 0xD2,  # recv: IRQEN = 0
    0xA9, 0x20, 0x8D, 0x0E, 0xD2,  # IRQEN = $20 (input ready)
    0xAD, 0x0E, 0xD2, 0x29, 0x20, 0xD0, 0xF9,  # wait for input ready
    0xAD, 0x0F, 0xD2, 0x25, 0x80, 0x85, 0x80,  # $80 &= SKSTAT
    0x88, 0xD0, 0xE5,        # DEY / BNE recv
    0xA9, 0x00, 0x8D, 0x0E, 0xD2,  # IRQEN = 0
    0xA5, 0x80, 0x60,        # LDA $80 / RTS
    # $079D show: "OK" or "FRAMING ERROR" at SAVMSC+Y from SKSTAT bit 7
    0xA2, 0x00, 0x0A, 0xB0, 0x02, 0xA2, 0x03,  # X = 0 (OK) or 3 (error)
    0xBD, 0xB5, 0x07, 0x30, 0x06,  # print: LDA texts,X / BMI done
    0x91, 0x58, 0xE8, 0xC8, 0xD0, 0xF5,  # STA (SAVMSC),Y / INX / INY / BNE
    0x60,                    # done: RTS
    0x31, 0x53, 0x00, 0x00, 0x84,  # $07B0 frame: D1 status, checksum
] + text("OK") + text("FRAMING ERROR"))  # $07B5 texts
sectors = 720
image = boot + bytes(sectors * 128 - len(boot))
paragraphs = len(image) // 16
header = bytes([0x96, 0x02, paragraphs & 0xFF, paragraphs >> 8 & 0xFF, 0x80, 0x00,
                paragraphs >> 16]) + bytes(9)
open(sys.argv[1], "wb").write(header + image)
EOF
run siospeed 50 "autostart=sio.atr" '300 shot result.ppm\n310 quit\n'
check_image siospeed result

echo "FujiNet N1 reads a page and sends its bytes to a Telnet session"
mkdir -p "$OUT/fujinet"
python3 - "$OUT/fujinet/network.xex" <<'EOF'
import sys
import struct
code = bytearray()
def set_byte(address, value):
    code.extend((0xa9, value, 0x8d, address & 255, address >> 8))
def sio(command, direction, buffer, length, aux):
    dcb = struct.pack("<4B3H", 0x71, 1, ord(command), direction, buffer, 3, length)
    for i, b in enumerate(dcb + struct.pack("<H", aux)):
        set_byte(0x300 + i, b)
    code.extend((0x20, 0x59, 0xe4, 0x10, 0x01, 0x02))  # SIOV; BPL ok; CIM
def expect(address, value):
    code.extend((0xad, address & 255, address >> 8, 0xc9, value, 0xf0, 1, 0x02))
sio('O', 0x80, 0x4000, 256, 4)
sio('S', 0x40, 0x4200, 4, 0)
expect(0x4200, 5)
sio('R', 0x40, 0x4300, 2, 2)
sio('S', 0x40, 0x4200, 4, 0)
expect(0x4200, 3)
sio('R', 0x40, 0x4302, 3, 3)
sio('S', 0x40, 0x4200, 4, 0)
expect(0x4200, 0)
expect(0x4203, 136)  # FujiNet EOF
sio('C', 0, 0, 0, 0)
sio('O', 0x80, 0x4100, 256, 12)
sio('W', 0x80, 0x4300, 5, 5)
sio('C', 0, 0, 0, 0)
code.extend((0x4c, len(code) & 255, (0x2000 + len(code)) >> 8))
def segment(address, data):
    return struct.pack("<HH", address, address + len(data) - 1) + data
with open(sys.argv[1], 'wb') as f:
    f.write(b'\xff\xff' + segment(0x2000, code))
    for address, url in [(0x4000, b'N:HTTPS://test.invalid/page'), (0x4100, b'N:TELNET://test.invalid:23/')]:
        f.write(segment(address, (url + b'\x9b').ljust(256, b'\0')))
    f.write(segment(0x02e0, struct.pack("<H", 0x2000)))
EOF
printf 'Atari800\nFUJINET_N1=1\n' > "$OUT/fujinet/atari800.cfg"
BMA_FUJINET_REPLY=hello run fujinet 50 'autostart=network.xex' '250 quit\n'
check_log fujinet '\[sim\] FujiNet sent hello$' "SIO open, status, split read, EOF, close and write"

echo "Gamepad in a game, with an idle extra pad in slot 1"
mkdir -p "$OUT/joy"
python3 - "$OUT/joy/joy.xex" <<'EOF'
import sys
# Background colour from joystick 1: STICK0 * 16, or red while fire is held.
code = bytes([
    0xAD, 0x78, 0x02,        # loop: LDA STICK0
    0x0A, 0x0A, 0x0A, 0x0A,  #       ASL x4
    0xAE, 0x84, 0x02,        #       LDX STRIG0
    0xD0, 0x02,              #       BNE store
    0xA9, 0x34,              #       LDA #$34 (red)
    0x8D, 0xC8, 0x02,        # store: STA COLOR4
    0x8D, 0xC6, 0x02,        #       STA COLOR2
    0x4C, 0x00, 0x20,        #       JMP loop
])
xex = bytes([0xFF, 0xFF, 0x00, 0x20]) + (0x2000 + len(code) - 1).to_bytes(2, "little") + code
xex += bytes([0xE0, 0x02, 0xE1, 0x02, 0x00, 0x20])
open(sys.argv[1], "wb").write(xex)
EOF
# Pad 1 is connected but idle; pad 2 is the one being used.
run joy 50 "autostart=joy.xex" '1 pad 0 0\n1 pad 1 0\n200 pad 1 0x8000\n230 shot right.ppm\n240 pad 1 0x8001\n260 shot fire.ppm\n270 quit\n'
check_log joy "Gamepad 2 is joystick 1" "the pad in use becomes joystick 1"
check_image joy right
check_image joy fire

echo "USB mouse as a CX22 Trak-Ball"
mkdir -p "$OUT/trakball"
python3 - "$OUT/trakball/trak.xex" <<'EOF'
import sys
# Background colour from the trackball's direction bits in STICK0 (bit 0
# right, bit 2 down) times 16, or red while its button is held.
code = bytes([
    0xAD, 0x78, 0x02,        # loop: LDA STICK0
    0x29, 0x05,              #       AND #$05
    0x0A, 0x0A, 0x0A, 0x0A,  #       ASL x4
    0xAE, 0x84, 0x02,        #       LDX STRIG0
    0xD0, 0x02,              #       BNE store
    0xA9, 0x34,              #       LDA #$34 (red)
    0x8D, 0xC8, 0x02,        # store: STA COLOR4
    0x8D, 0xC6, 0x02,        #       STA COLOR2
    0x4C, 0x00, 0x20,        #       JMP loop
])
xex = bytes([0xFF, 0xFF, 0x00, 0x20]) + (0x2000 + len(code) - 1).to_bytes(2, "little") + code
xex += bytes([0xE0, 0x02, 0xE1, 0x02, 0x00, 0x20])
open(sys.argv[1], "wb").write(xex)
EOF
# Alt+J (Controller Configuration), down twice to Mouse device, Trak-ball
# (eight down), Escape back to the program. Then the mouse moves right and
# down, left only (down stays), and clicks.
TRAK_KEYS='150 key 0xe2 1\n152 key 0x0d 1\n154 key 0x0d 0\n156 key 0xe2 0\n'
TRAK_KEYS+='170 key 0x51 1\n172 key 0x51 0\n178 key 0x51 1\n180 key 0x51 0\n190 key 0x28 1\n192 key 0x28 0\n'
for i in 0 1 2 3 4 5 6 7; do
    TRAK_KEYS+="$((210 + 6 * i)) key 0x51 1\n$((212 + 6 * i)) key 0x51 0\n"
done
TRAK_KEYS+='270 key 0x28 1\n272 key 0x28 0\n290 key 0x29 1\n292 key 0x29 0\n'
run trakball 50 "autostart=trak.xex" "${TRAK_KEYS}320 mouse 20 20 0\n350 shot rightdown.ppm\n360 mouse -20 0 0\n390 shot left.ppm\n400 mouse 0 0 1\n420 shot click.ppm\n430 quit\n"
check_image trakball rightdown
check_image trakball left
check_image trakball click

echo "The mouse device, port and speed are kept in atari800.cfg"
mkdir -p "$OUT/mousesave" "$OUT/mouseload"
cp "$OUT/trakball/trak.xex" "$OUT/mousesave/"
printf 'Atari800\nMOUSE_PORT=2\nMOUSE_SPEED=5\n' > "$OUT/mousesave/atari800.cfg"
run mousesave 50 "autostart=trak.xex" "${TRAK_KEYS}320 webui start trak.xex save\n400 quit\n"
if [ "$(grep '^MOUSE_' "$OUT/mousesave/atari800.cfg" | tr '\n' ' ')" = "MOUSE_DEVICE=TRAK MOUSE_PORT=2 MOUSE_SPEED=5 " ]; then
    pass "mousesave: the device chosen, the port and the speed are saved"
else
    fail "mousesave" "$(grep '^MOUSE_' "$OUT/mousesave/atari800.cfg")"
fi
cp "$OUT/trakball/trak.xex" "$OUT/mouseload/"
printf 'Atari800\nMOUSE_DEVICE=TRAK\nMOUSE_PORT=9\n' > "$OUT/mouseload/atari800.cfg"
run mouseload 50 "autostart=trak.xex" "320 mouse 0 0 1\n350 shot click.ppm\n360 quit\n"
if cmp -s "$OUT/mouseload/click.ppm" "$OUT/trakball/click.ppm"; then
    pass "mouseload: the saved trackball works, and a wrong port is ignored"
else
    fail "mouseload" "the picture differs from the trackball chosen in the menu"
fi

echo "The Home press that opens the menu isn't also Escape in it"
run padhold 50 "" '1 pad 0 0\n150 pad 0 0x100\n250 pad 0 0\n280 shot menu.ppm\n290 quit\n'
check_image padhold menu

echo "Web UI requests while the menu is open"
run menureset 50 "" '150 key 0x3a 1\n152 key 0x3a 0\n200 webui coldstart\n400 shot after.ppm\n401 quit\n'
check_log menureset "Web UI: cold start" "cold start leaves the menu and runs"
run menureboot 50 "" '150 key 0x3a 1\n152 key 0x3a 0\n200 webui reboot\n1000 quit\n'
check_log menureboot "reboot requested at frame 2[0-9]{2}$" "reboot happens with the menu open"

echo "NTSC on a 60 Hz display"
run ntsc 60 "tv=ntsc" '150 shot boot.ppm\n3000 audio\n3001 quit\n'
check_log ntsc "Atari 59.92 Hz, synchronised to display" "NTSC locked to a 60 Hz display"
check_audio ntsc

echo "PAL on a 50 Hz display, one minute"
run pal 50 "tv=pal" '3000 audio\n3001 quit\n'
check_audio pal

echo "Display slightly off its first measurement, 15 minutes"
mkdir -p "$OUT/drift"
(cd "$OUT/drift" && printf '45000 audio\n45001 quit\n' | BMA_REFRESH=50 BMA_REFRESH_LATER=50.003 \
    BMA_CMDLINE="root=. tv=pal" timeout 600 "$SIM" > log.txt 2>&1)
check_log drift "display refresh rate 50.003" "refresh rate refined"
check_audio drift

echo "The menu answers at once after a long game"
# atari800's frame clock used to drift ahead while the display paced the
# emulation, and the first menu sleep then waited for it (25 s after 10
# minutes here, a minute or more on a Pi).
mkdir -p "$OUT/longplay"
(cd "$OUT/longplay" && printf '30000 key 0x3a 1\n30002 key 0x3a 0\n30060 key 0x29 1\n30062 key 0x29 0\n30120 shot back.ppm\n30121 quit\n' \
    | BMA_SOUND_HALF=1 BMA_REFRESH=50 BMA_CMDLINE="root=. tv=pal" timeout 600 "$SIM" > log.txt 2>&1)
if python3 - "$OUT/longplay/back.ppm" "$HERE/expected/menu-back.png" <<'EOF'
import sys
from PIL import Image, ImageChops
a = Image.open(sys.argv[1]).convert("RGB")
b = Image.open(sys.argv[2]).convert("RGB")
sys.exit(0 if ImageChops.difference(a, b).getbbox() is None else 1)
EOF
then
    pass "longplay: menu opened and closed within a second"
else
    fail "longplay" "menu still showing a second after Escape (see out/longplay)"
fi
if grep -q "clock was" "$OUT/longplay/log.txt"; then
    fail "longplay" "atari800's clock got ahead (see out/longplay/log.txt)"
else
    pass "longplay: atari800's clock kept with real time"
fi

echo "PAL on a 60 Hz display (not locked)"
run mismatch 60 "tv=pal" '600 audio\n601 quit\n'
check_log mismatch "timer paced" "falls back to timer pacing"

echo "The power key (Pi 400: Fn+F10) shuts down"
run powerkey 50 "" '150 key 0x66 1\n152 key 0x66 0\n250 quit\n'
check_log powerkey "Shutting down" "the power key while playing"
check_log powerkey "power off requested" "the power key powers off"
run powerkeymenu 50 "" '150 key 0x3a 1\n152 key 0x3a 0\n180 key 0x66 1\n182 key 0x66 0\n250 quit\n'
check_log powerkeymenu "power off requested" "the power key in the menu powers off"

echo "USB sticks"
# usb/, usb2/ and usb3/ are the sticks. A 720 sector disk on one, started at
# boot, is ejected when that stick is pulled out. Its boot sector loads at
# $0700 and loops (JMP $0706), so the Atari keeps running.
mkdir -p "$OUT/usbeject/usb"
python3 -c "import sys; boot = bytes([0, 1, 0, 7, 6, 7, 0x4c, 6, 7]); sys.stdout.buffer.write(bytes([0x96, 2, 0x80, 0x16, 0x80, 0]) + bytes(10) + boot + bytes(720 * 128 - len(boot)))" \
    > "$OUT/usbeject/usb/blank.atr"
(cd "$OUT/usbeject" && printf '140 key 0x43 1\n142 key 0x43 0\n150 usb 1 0\n155 key 0x43 1\n157 key 0x43 0\n165 quit\n' \
    | BMA_USB=1 BMA_REFRESH=50 BMA_CMDLINE="root=. autostart=usb/blank.atr" timeout 600 "$SIM" > log.txt 2>&1)
check_log usbeject "usb/ removed: D1: ejected" "a disk on the stick is ejected when it is pulled out"
if [ -s "$OUT/usbeject/screencaptures/000001-blank.png" ] &&
   [ -s "$OUT/usbeject/screencaptures/000002-atari.png" ]; then
    pass "usbeject: screen captures keep a shared sequence when the D1 label changes"
else
    fail "usbeject" "missing screen captures with the D1 or fallback label"
fi
# Two sticks, the disk on the second: pulling out the first leaves it in,
# pulling out the second ejects it.
for pull in 1 2; do
    mkdir -p "$OUT/usbtwo$pull/usb" "$OUT/usbtwo$pull/usb2"
    cp "$OUT/usbeject/usb/blank.atr" "$OUT/usbtwo$pull/usb2/"
    (cd "$OUT/usbtwo$pull" && printf "150 usb $pull 0\\n160 quit\\n" \
        | BMA_USB=2 BMA_REFRESH=50 BMA_CMDLINE="root=. autostart=usb2/blank.atr" timeout 600 "$SIM" > log.txt 2>&1)
done
if grep -q "ejected" "$OUT/usbtwo1/log.txt"; then
    fail "usbtwo1" "a disk on the second stick was ejected when the first was pulled out"
else
    pass "usbtwo1: pulling out the first stick leaves the second's disk in"
fi
check_log usbtwo2 "usb2/ removed: D1: ejected" "pulling out the second stick ejects its disk"
# The file selector: with a stick in, folders start with [Drives], then
# [..]; both go to the drive page from a drive's root. It lists [SD:] and
# [USB:]. Alt+D, Return on D1, Return on [Drives], then Down to [USB:] and
# Return.
mkdir -p "$OUT/usbfiles/usb"
cp "$OUT/usbeject/usb/blank.atr" "$OUT/usbfiles/usb/"
(cd "$OUT/usbfiles" && printf '150 key 0xe2 1\n152 key 0x07 1\n154 key 0x07 0\n156 key 0xe2 0\n190 key 0x28 1\n192 key 0x28 0\n220 shot root.ppm\n230 key 0x28 1\n232 key 0x28 0\n260 shot drives.ppm\n270 key 0x51 1\n272 key 0x51 0\n280 key 0x28 1\n282 key 0x28 0\n310 shot usb.ppm\n320 quit\n' \
    | BMA_USB=1 BMA_REFRESH=50 BMA_CMDLINE="root=." timeout 600 "$SIM" > log.txt 2>&1)
check_image usbfiles root
check_image usbfiles drives
check_image usbfiles usb

echo "Hard disk interface"
# No ROMs in the test folder: the board is asked for, then reported as not
# started (a missing Black Box ROM must not crash atari800).
run pbimio 50 "pbi=mio" '150 quit\n'
check_log pbimio "Hard disk: ICD MIO" "pbi=mio asks for the MIO"
check_log pbimio "Hard disk: not started" "a missing MIO ROM is reported"
run pbibb 50 "pbi=bb" '150 quit\n'
check_log pbibb "Hard disk: CSS Black Box" "pbi=bb asks for the Black Box"
check_log pbibb "Hard disk: not started" "a missing Black Box ROM is reported"
if grep -q "Hard disk" "$OUT/basic/log.txt"; then
    fail basic "a hard disk interface was asked for without pbi"
else
    pass "basic: no hard disk interface without pbi"
fi
# Hard Disk is four down from Emulator Menu; Interface, then ICD MIO (one
# down in the list).
run pbimenu 50 "" "$(tap 150 0x3a)$(for f in 170 180 190 200; do tap "$f" 0x51; done)$(tap 210 0x28)$(tap 230 0x28)$(tap 250 0x51)$(tap 260 0x28)290 quit\n"
if grep -qx 'pbi=mio' "$OUT/pbimenu/bma800xl.cfg" 2>/dev/null; then
    pass "pbimenu: ICD MIO saved as pbi=mio"
else
    fail "pbimenu" "pbi=mio not saved to bma800xl.cfg"
fi

echo "Disk Set at Boot"
# A set as atari800's Save Disk Set writes it: D1: a disk, D2: empty, D3: a
# missing image, D4: another disk.
for name in diskset disksetauto disksetmenu; do
    mkdir -p "$OUT/$name"
    cp "$OUT/usbeject/usb/blank.atr" "$OUT/$name/a.atr"
    cp "$OUT/usbeject/usb/blank.atr" "$OUT/$name/b.atr"
    printf 'a.atr\nEmpty\nmissing.atr\nb.atr\nEmpty\nEmpty\nEmpty\nEmpty\n' > "$OUT/$name/disks.set"
done
run diskset 50 "disk_set=disks.set" '150 quit\n'
check_log diskset "D1: a.atr$" "the set's D1: is mounted"
check_log diskset "D4: b.atr$" "the set's D4: is mounted"
check_log diskset "D3: cannot mount missing.atr" "a missing image is skipped"
if grep -q "D2:" "$OUT/diskset/log.txt"; then
    fail diskset "an empty drive in the set was mounted"
else
    pass "diskset: an empty drive in the set is left empty"
fi
# autostart keeps D1:; the set fills the other drives.
cp "$OUT/disksetauto/a.atr" "$OUT/disksetauto/c.atr"
run disksetauto 50 "disk_set=disks.set autostart=c.atr" '150 quit\n'
check_log disksetauto "D1: kept c.atr" "a disk started by autostart keeps D1:"
check_log disksetauto "D4: b.atr$" "the set fills the other drives with autostart"
run disksetmissing 50 "disk_set=nothere.set" '150 quit\n'
check_log disksetmissing "Disk set nothere.set not found" "a missing set is reported"
# Disk Set at Boot is five down from Emulator Menu; Don't Use a Disk Set is
# one down in it.
run disksetmenu 50 "disk_set=disks.set" "$(tap 150 0x3a)$(for f in 170 180 190 200 210; do tap "$f" 0x51; done)$(tap 220 0x28)$(tap 240 0x51)$(tap 250 0x28)280 quit\n"
if grep -qx 'disk_set=' "$OUT/disksetmenu/bma800xl.cfg" 2>/dev/null; then
    pass "disksetmenu: Don't Use a Disk Set clears disk_set"
else
    fail "disksetmenu" "disk_set not cleared in bma800xl.cfg"
fi

echo "Video, Mode: PAL/NTSC and the display's mode"
# Video is two down from Emulator Menu, and opens on Mode; NTSC 720p is one
# down in its list.
# The simulator is a Pi 3 with a 720p 50 Hz display, so NTSC needs a
# reboot, which is offered at once (Reboot Now).
mode_open="$(tap 150 0x3a)$(tap 170 0x51)$(tap 180 0x51)$(tap 190 0x28)$(tap 210 0x28)"
mode_script="$mode_open$(tap 230 0x51)$(tap 240 0x28)"
mkdir -p "$OUT/modemenu"
printf 'disable_overscan=1\ninclude video.txt\n' > "$OUT/modemenu/config.txt"
run modemenu 50 "" "$mode_script$(tap 270 0x28)600 quit\n"
if grep -qx 'hdmi_mode=4' "$OUT/modemenu/video.txt" 2>/dev/null &&
   grep -qx 'hdmi_mode:1=4' "$OUT/modemenu/video.txt" &&
   grep -qx 'sdtv_mode=0' "$OUT/modemenu/video.txt"; then
    pass "modemenu: video.txt has 720p 60 Hz and NTSC composite"
else
    fail "modemenu" "video.txt doesn't have NTSC 720p (see out/modemenu)"
fi
if grep -qx 'tv=ntsc' "$OUT/modemenu/bma800xl.cfg" 2>/dev/null &&
   grep -qx 'resolution=1280x720' "$OUT/modemenu/bma800xl.cfg"; then
    pass "modemenu: NTSC 720p saved as tv=ntsc, resolution=1280x720"
else
    fail "modemenu" "tv=ntsc and resolution=1280x720 not saved to bma800xl.cfg"
fi
check_log modemenu "Atari 59.92 Hz, timer paced" "the Atari switched to NTSC at once"
check_log modemenu "reboot requested at frame 2[0-9]{2}$" "a reboot is offered for the display"
# PAL 1080p (two down), then Later: the Video menu shows it waiting for a
# reboot, and none is offered when leaving it.
mkdir -p "$OUT/modelater"
printf 'disable_overscan=1\ninclude video.txt\n' > "$OUT/modelater/config.txt"
run modelater 50 "" "$mode_open$(tap 230 0x51)$(tap 236 0x51)$(tap 250 0x28)265 shot reboot.ppm\n$(tap 270 0x51)$(tap 280 0x28)300 shot menu.ppm\n$(tap 310 0x29)$(tap 330 0x29)400 shot atari.ppm\n500 quit\n"
check_image modelater reboot
check_image modelater menu
if grep -qx 'hdmi_mode=31' "$OUT/modelater/video.txt" 2>/dev/null &&
   ! grep -Eq "reboot requested at frame [0-4]?[0-9]{1,2}$" "$OUT/modelater/log.txt"; then
    pass "modelater: 1080p written, no reboot after Later"
else
    fail "modelater" "video.txt doesn't have 1080p, or a reboot after Later"
fi
# The list has PAL and NTSC Composite too (the simulator is a Pi 3 on
# HDMI). NTSC Composite (five down), then Later: from HDMI to composite
# takes a reboot.
mkdir -p "$OUT/modecomposite"
printf 'disable_overscan=1\ninclude video.txt\n' > "$OUT/modecomposite/config.txt"
run modecomposite 50 "" "${mode_open}225 shot list.ppm\n$(for f in 230 236 242 248 254; do tap "$f" 0x51; done)$(tap 262 0x28)$(tap 290 0x51)$(tap 300 0x28)320 shot menu.ppm\n400 quit\n"
check_image modecomposite list
check_image modecomposite menu
if grep -qx 'sdtv_mode=0' "$OUT/modecomposite/video.txt" 2>/dev/null &&
   grep -qx 'hdmi_mode=4' "$OUT/modecomposite/video.txt" &&
   grep -qx 'enable_tvout=1' "$OUT/modecomposite/video.txt"; then
    pass "modecomposite: NTSC composite written, with enable_tvout and HDMI 720p 60 Hz"
else
    fail "modecomposite" "video.txt doesn't have sdtv_mode=0, enable_tvout=1 and hdmi_mode=4"
fi
if ! grep -qx 'enable_tvout=1' "$OUT/modelater/video.txt" 2>/dev/null; then
    pass "modelater: no enable_tvout for HDMI"
else
    fail "modelater" "enable_tvout written for an HDMI mode"
fi
# A config.txt from before video.txt: Mode shows Legacy, and choosing it
# warns first (Continue). NTSC 720p (one down) then moves the mode: the
# video lines are commented out, include video.txt takes the first one's
# place, the old file is kept as config.txt.bak, and a reboot follows.
legacy_config='disable_overscan=1\nhdmi_group=1\nhdmi_mode=19\n[pi4]\nhdmi_group:1=1\nhdmi_mode:1=19\n[all]\nsdtv_mode=2\ngpu_mem=64\n'
mkdir -p "$OUT/modelegacy"
printf "$legacy_config" > "$OUT/modelegacy/config.txt"
run modelegacy 50 "" "$(tap 150 0x3a)$(tap 170 0x51)$(tap 180 0x51)$(tap 190 0x28)205 shot video.ppm\n$(tap 210 0x28)225 shot warning.ppm\n$(tap 230 0x28)$(tap 250 0x51)$(tap 260 0x28)$(tap 290 0x28)600 quit\n"
check_image modelegacy video
check_image modelegacy warning
if [ "$(cat "$OUT/modelegacy/config.txt" 2>/dev/null)" = "$(printf 'disable_overscan=1\ninclude video.txt\n#hdmi_group=1\n#hdmi_mode=19\n[pi4]\n#hdmi_group:1=1\n#hdmi_mode:1=19\n[all]\n#sdtv_mode=2\ngpu_mem=64')" ] &&
   [ "$(cat "$OUT/modelegacy/config.txt.bak" 2>/dev/null)" = "$(printf "$legacy_config")" ]; then
    pass "modelegacy: config.txt includes video.txt, old lines commented, backup kept"
else
    fail "modelegacy" "config.txt or config.txt.bak not as expected (see out/modelegacy)"
fi
if grep -qx 'hdmi_mode=4' "$OUT/modelegacy/video.txt" 2>/dev/null; then
    pass "modelegacy: NTSC 720p written to video.txt"
else
    fail "modelegacy" "video.txt doesn't have hdmi_mode=4"
fi
check_log modelegacy "reboot requested at frame 2[0-9]{2}$" "a reboot is offered after the move"
# The first video line in [pi4]: include video.txt goes at the end, under
# [all]. Choosing the entry shown (PAL 720p) still moves it, and no reboot
# is needed.
mkdir -p "$OUT/modelegacypi4"
printf 'disable_overscan=1\n[pi4]\nhdmi_mode:1=19\n[all]\ngpu_mem=64\n' > "$OUT/modelegacypi4/config.txt"
run modelegacypi4 50 "" "$(tap 150 0x3a)$(tap 170 0x51)$(tap 180 0x51)$(tap 190 0x28)$(tap 210 0x28)$(tap 230 0x28)$(tap 250 0x28)600 quit\n"
if [ "$(cat "$OUT/modelegacypi4/config.txt" 2>/dev/null)" = "$(printf 'disable_overscan=1\n[pi4]\n#hdmi_mode:1=19\n[all]\ngpu_mem=64\n\n[all]\ninclude video.txt')" ] &&
   ! grep -Eq "reboot requested at frame [0-5]?[0-9]{1,2}$" "$OUT/modelegacypi4/log.txt"; then
    pass "modelegacypi4: include video.txt at the end under [all], no reboot"
else
    fail "modelegacypi4" "config.txt not as expected, or a reboot (see out/modelegacypi4)"
fi

echo "Web UI media requests"
# A standard 8 KB cartridge that loops at $A000, two disks and an empty tape.
mkdir -p "$OUT/webmedia"
python3 - "$OUT/webmedia/cart.car" <<'EOF'
import struct, sys
rom = bytearray(8192)
rom[0:4] = bytes([0x4c, 0x00, 0xa0, 0x60])               # JMP $A000; RTS
rom[0x1ffa:0x2000] = bytes([0x00, 0xa0, 0x00, 0x04, 0x03, 0xa0])
open(sys.argv[1], "wb").write(b"CART" + struct.pack(">II", 1, sum(rom)) + bytes(4) + rom)
EOF
python3 -c "import sys; boot = bytes([0, 1, 0, 7, 6, 7, 0x4c, 6, 7]); sys.stdout.buffer.write(bytes([0x96, 2, 0x80, 0x16, 0x80, 0]) + bytes(10) + boot + bytes(720 * 128 - len(boot)))" \
    > "$OUT/webmedia/a.atr"
cp "$OUT/webmedia/a.atr" "$OUT/webmedia/b.atr"
printf 'FUJI\0\0\0\0' > "$OUT/webmedia/t.cas"
# Five requests at once: four wait, the fifth is refused. Eject then insert
# in the same drive is done in that order.
run webmedia 50 "autostart=cart.car" '120 media\n130 webui disk 1 a.atr\n130 webui disk 2 b.atr\n130 webui disk 3 missing.atr\n130 webui tape t.cas\n130 webui disk 4 a.atr\n135 media\n140 webui diskeject 1\n140 webui disk 1 b.atr\n140 webui diskeject 2\n140 webui tapeeject\n145 media\n146 webui diskoff 2\n146 webui diskoff 1\n150 webui carteject\n155 media\n160 quit\n'
check_log webmedia "media cart: 1 Standard 8 KB cartridge\|.*cart\.car" "a cartridge started at boot is seen"
if grep "media answered" "$OUT/webmedia/log.txt" | grep -qv "answered 1 frame"; then
    fail "webmedia" "the record was not brought up to date by the next frame"
else
    pass "webmedia: the record is brought up to date by the next frame"
fi
check_log webmedia "media D1: off $" "an unused drive is off"
check_log webmedia "media request disk: busy" "a fifth waiting request is refused"
check_log webmedia "Web UI: D1: a\.atr" "a disk is inserted in D1:"
check_log webmedia "media D2: in b\.atr" "the inserted disk is seen in D2:"
check_log webmedia "Web UI: D3: cannot insert missing\.atr" "a missing image is reported"
check_log webmedia "media cassette: t\.cas" "the tape is seen"
check_log webmedia "Web UI: D1: ejected a\.atr" "D1: is ejected"
check_log webmedia "media D1: in b\.atr" "an insert after an eject is done after it"
check_log webmedia "media D2: empty $" "an ejected drive is empty"
check_log webmedia "Web UI: cassette t\.cas ejected" "the tape is ejected"
check_log webmedia "Web UI: cartridge .*cart\.car removed" "the cartridge is removed"
if [ "$(grep -c 'media D4: in' "$OUT/webmedia/log.txt")" = 0 ]; then
    pass "webmedia: the refused request is not done"
else
    fail "webmedia" "the refused request was done"
fi
check_log webmedia "Web UI: D2: off$" "an empty drive is switched off"
check_log webmedia "Web UI: D1: off, ejected b\.atr" "switching off a drive with a disk ejects it"
if [ "$(grep 'media D1:' "$OUT/webmedia/log.txt" | tail -1)" = "[sim] media D1: off " ] &&
   [ "$(grep 'media D2:' "$OUT/webmedia/log.txt" | tail -1)" = "[sim] media D2: off " ]; then
    pass "webmedia: switched off drives are seen as off"
else
    fail "webmedia" "a switched off drive is not seen as off"
fi
if [ "$(grep 'media cart:' "$OUT/webmedia/log.txt" | tail -1)" = "[sim] media cart: 0 |" ]; then
    pass "webmedia: no cartridge after it is removed"
else
    fail "webmedia" "a cartridge is still seen after it was removed"
fi
# With BMA800XL's menu open the request is done and the menu stays open.
mkdir -p "$OUT/webmediamenu"
cp "$OUT/webmedia/a.atr" "$OUT/webmediamenu/"
run webmediamenu 50 "" '150 key 0x3a 1\n152 key 0x3a 0\n180 shot before.ppm\n181 webui disk 1 a.atr\n182 media\n200 shot after.ppm\n210 quit\n'
check_log webmediamenu "media D1: in a\.atr" "a disk is inserted while the menu is open"
check_log webmediamenu "media answered 1 frame" "the record is brought up to date in the menu"
if cmp -s "$OUT/webmediamenu/before.ppm" "$OUT/webmediamenu/after.ppm"; then
    pass "webmediamenu: the menu stays open"
else
    fail "webmediamenu" "the screen changed: the menu was closed"
fi

# The hard disk set from the web UI: saved, and waiting for a reboot.
mkdir -p "$OUT/webhdd"
run webhdd 50 "" '120 media\n130 webui hdd mio hd.img\n135 media\n140 webui hdd bb\n145 media\n150 webui hdd off\n155 media\n160 quit\n'
check_log webhdd "media hdd: off running off reboot 0 disk $" "no hard disk at boot"
check_log webhdd "Web UI: hard disk ICD MIO hd\.img, after a reboot" "the MIO hard disk is set"
check_log webhdd "media hdd: mio running off reboot 1 disk hd\.img$" "the MIO and its image are seen, waiting for a reboot"
check_log webhdd "media hdd: bb running off reboot 1 disk $" "the Black Box is set without an image"
check_log webhdd "Web UI: hard disk off, after a reboot" "the hard disk is switched off"
if [ "$(grep 'media hdd:' "$OUT/webhdd/log.txt" | tail -1)" = "[sim] media hdd: off running off reboot 1 disk " ]; then
    pass "webhdd: switched off, still waiting for a reboot"
else
    fail "webhdd" "the hard disk is not seen as off"
fi
if grep -q "^pbi=off" "$OUT/webhdd/bma800xl.cfg" 2>/dev/null &&
   grep -q "^MIO_SCSI_DISK=hd\.img" "$OUT/webhdd/atari800.cfg" 2>/dev/null; then
    pass "webhdd: saved in bma800xl.cfg and atari800.cfg"
else
    fail "webhdd" "the hard disk settings were not saved"
fi

# Starting a cartridge from the web UI, then with save: only the second is
# kept in atari800.cfg. Removing it with save leaves no cartridge there.
mkdir -p "$OUT/webcartsave"
cp "$OUT/webmedia/cart.car" "$OUT/webcartsave/"
run webcartsave 50 "" '120 webui start cart.car\n140 webui start cart.car save\n150 quit\n'
check_log webcartsave "Web UI: starting cart\.car" "a cartridge is started"
# atari800 also writes atari800.cfg at the first boot: only count from the start.
if [ "$(sed -n '/Web UI: starting/,$p' "$OUT/webcartsave/log.txt" | grep -c 'Writing config file')" = 1 ] &&
   grep -q "^CARTRIDGE_FILENAME=cart\.car" "$OUT/webcartsave/atari800.cfg" 2>/dev/null; then
    pass "webcartsave: saved only when asked"
else
    fail "webcartsave" "atari800.cfg was not written once, with the cartridge"
fi
# Booting with that cartridge saved, removing it: only with save is it
# left out of atari800.cfg.
for name in webcartkeep webcartout; do
    mkdir -p "$OUT/$name"
    cp "$OUT/webcartsave/cart.car" "$OUT/webcartsave/atari800.cfg" "$OUT/$name/"
done
run webcartkeep 50 "" '120 webui carteject\n140 quit\n'
run webcartout 50 "" '120 webui carteject save\n140 quit\n'
check_log webcartout "Web UI: cartridge .*cart\.car removed" "the saved cartridge is in at boot and removed"
if grep -q "^CARTRIDGE_FILENAME=cart\.car" "$OUT/webcartkeep/atari800.cfg" &&
   grep -q "^CARTRIDGE_TYPE=0" "$OUT/webcartout/atari800.cfg"; then
    pass "webcartout: removing saves atari800.cfg only when asked"
else
    fail "webcartout" "atari800.cfg is wrong after removing the cartridge"
fi

echo "Configuration saved"
check_log basic "Writing config file" "atari800.cfg written"
if grep -q "^DISABLE_BASIC=0" "$OUT/basic/atari800.cfg" 2>/dev/null; then
    pass "basic: BASIC on by default"
else
    fail "basic" "BASIC not on by default"
fi

echo
if [ $FAILED = 0 ]; then
    echo "All tests passed."
else
    echo "$FAILED test(s) failed."
    exit 1
fi
