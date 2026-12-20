//
// editor.js
//
// BMC64 - A bare metal Commodore emulator for Raspberry Pi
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
// Modified for BMA800XL from BMC64's src/webui/assets/js/editor.js: the
// Atari emulator's settings files, without the C64 BASIC editor.
//
// Overlay text editor for the device's config files (cmdline.txt,
// config.txt, video.txt, atari800.cfg, bma800xl.cfg, bma800xl-global.cfg,
// wpa_supplicant.conf, and the profiles' files in /profiles), which the
// device decides: the file list marks them "edit".
//

import { $, normPath } from "./util.js";
import * as api from "./api.js";
import { rebootNow } from "./dashboard.js";
import { popupConfirm } from "./popup-dialog.js";

// Files the emulator's own menus also write; a menu save overwrites edits
// made here until the next reboot.
const MENU_WRITTEN = /^(atari800|bma800xl)\.cfg$/i;

// The open editor, or null. Holds everything about the file being edited.
let session = null;

const ta = () => $("ed-text");

const nameInput = () => $("ed-name");

// A BASIC program can also be changed by saving it under another name.
function isDirty() {
  return session.loaded &&
    (ta().value !== session.original ||
     (session.basic && nameInput().value !== session.origName));
}

function setMsg(text, isErr) {
  $("ed-msg").className = "msg ed-msg" + (isErr ? " err" : "");
  $("ed-msg").textContent = text;
}

function canSave() {
  let ok = session.loaded && !session.busy && isDirty();
  if (session.basic) {
    ok = ok && nameInput().value.trim() !== "" &&
      (!session.isNew || ta().value.trim() !== "");
  }
  return ok;
}

function refreshButtons() {
  const ok = canSave();
  $("ed-save").disabled = !ok;
  $("ed-save-reboot").disabled = !ok;
  $("ed-cancel").disabled = session.busy;
  $("ed-close").disabled = session.busy;
}

function hintFor(name) {
  let text = "Changes take effect after a reboot. A mistake in a system " +
    "file can stop BMA800XL starting; the previous version is kept as " +
    name + ".bak.";
  if (MENU_WRITTEN.test(name)) {
    text += " Saving from the emulator's menus before you reboot " +
      "overwrites your edits.";
  }
  return text;
}

async function load(s) {
  let bytes;
  try {
    bytes = await api.readFile(s.vol, s.path);
  } catch (e) {
    if (session === s) setMsg("Could not open " + s.name + " — " + e.message, true);
    return;
  }
  if (session !== s) return; // closed while loading

  let text;
  try {
    text = new TextDecoder("utf-8", { fatal: true }).decode(bytes);
    if (text.includes("\u0000")) throw new Error("binary data");
  } catch (e) {
    setMsg(s.name + " is not plain UTF-8 text, so it can't be edited here.", true);
    return;
  }

  // A textarea holds LF line endings; remember if the file used CRLF so
  // saving doesn't silently convert it.
  s.crlf = /\r\n/.test(text) && !/(^|[^\r])\n/.test(text);
  ta().value = text;
  s.original = ta().value; // as the textarea normalised it
  ta().disabled = false;
  s.loaded = true;
  setMsg("");
  refreshButtons();
  // Assigning .value leaves the caret at the end, and focusing would scroll
  // to it; put the caret at the start first and open at the top of the file.
  ta().setSelectionRange(0, 0);
  ta().focus({ preventScroll: true });
  ta().scrollTop = 0;
}

function close(result) {
  const s = session;
  session = null;
  $("editor").hidden = true;
  document.body.classList.remove("modal-open");
  ta().value = "";
  if (s.opener && s.opener.focus) s.opener.focus();
  s.resolve(result);
}

async function requestCancel() {
  if (session.busy) return;
  if (isDirty() && !(await popupConfirm({
    title: "Discard your changes to " + session.name + "?",
    ok: "Discard",
    cancel: "Keep editing",
    danger: true,
  }))) return;
  // The editor may have been closed while the question was open.
  if (session) close({ saved: false, rebooting: false });
}

async function save(andReboot) {
  const s = session;
  if (!canSave()) return;
  if (andReboot && !(await popupConfirm({
    title: "Save " + s.name + " and reboot BMA800XL now?",
    text: "Any unsaved emulator state will be lost.",
    ok: "Save and reboot",
  }))) return;
  if (session !== s) return;

  s.busy = true;
  ta().readOnly = true;
  refreshButtons();
  setMsg("Saving…");

  const text = s.crlf ? ta().value.replace(/\n/g, "\r\n") : ta().value;
  try {
    await api.saveFile(s.vol, s.path, text);
  } catch (e) {
    s.busy = false;
    ta().readOnly = false;
    refreshButtons();
    setMsg("Save failed — " + e.message, true);
    return;
  }

  if (andReboot) {
    setMsg("Saved. Rebooting…");
    await rebootNow();
  }
  close({ saved: true, rebooting: andReboot });
}

// Keep Tab / Shift+Tab inside the dialog while it is open.
function trapTab(ev) {
  const items = Array.from($("editor").querySelectorAll("button, textarea, input"))
    .filter((el) => !el.disabled);
  if (!items.length) return;
  const first = items[0];
  const last = items[items.length - 1];
  if (ev.shiftKey && document.activeElement === first) {
    ev.preventDefault();
    last.focus();
  } else if (!ev.shiftKey && document.activeElement === last) {
    ev.preventDefault();
    first.focus();
  }
}

// Shows the overlay for `s`, laid out for a text file or a BASIC program.
function show(s) {
  const basic = s.basic;
  $("ed-name-row").hidden = !basic;
  $("ed-save-reboot").hidden = basic;
  $("ed-save").textContent = basic ? "Save PRG" : "Save";
  ta().setAttribute("aria-label", basic ? "BASIC listing" : "File contents");
  ta().placeholder = basic && s.isNew ? '10 PRINT "HELLO"\n20 GOTO 10' : "";
  ta().readOnly = false;
  nameInput().disabled = false;
  $("editor").hidden = false;
  document.body.classList.add("modal-open");
}

// Resolves when the editor closes with { saved, rebooting }.
export function openEditor({ vol, path, name }) {
  if (session) return Promise.resolve({ saved: false, rebooting: false });

  return new Promise((resolve) => {
    const s = session = {
      vol, path, name, resolve, basic: false,
      original: "", crlf: false, loaded: false, busy: false,
      opener: document.activeElement,
    };

    $("ed-title").textContent = name;
    $("ed-path").textContent = vol + ":" + path;
    $("ed-hint").textContent = hintFor(name);
    ta().value = "";
    ta().disabled = true;
    setMsg("Loading…");
    show(s);
    refreshButtons();
    $("ed-cancel").focus();
    load(s);
  });
}

export function initEditor() {
  $("ed-cancel").addEventListener("click", requestCancel);
  $("ed-close").addEventListener("click", requestCancel);
  $("ed-save").addEventListener("click", () => save(false));
  $("ed-save-reboot").addEventListener("click", () => save(true));
  ta().addEventListener("input", refreshButtons);
  nameInput().addEventListener("input", refreshButtons);

  $("editor").addEventListener("keydown", (ev) => {
    if (!session) return;
    if (ev.key === "Escape") {
      ev.preventDefault();
      requestCancel();
    } else if ((ev.ctrlKey || ev.metaKey) && ev.key.toLowerCase() === "s") {
      ev.preventDefault();
      save(false);
    } else if (ev.key === "Tab") {
      trapTab(ev);
    }
  });

  window.addEventListener("beforeunload", (ev) => {
    if (session && isDirty()) {
      ev.preventDefault();
      ev.returnValue = "";
    }
  });
}
