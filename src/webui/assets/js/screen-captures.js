//
// screen-captures.js - list, preview and download PNG screen captures.
// Sources: BMA800XL's files.js and the filesystem API in api.js.
// SPDX-License-Identifier: GPL-3.0-or-later
//

import { $, tableSort } from "./util.js";
import { listDir, downloadUrl, readFile } from "./api.js";

const FOLDER = "/screencaptures";
const { state: sort, init: initCaptureSort } = tableSort({
  view: "view-screen-captures",
  picker: "capture-sort",
  storageKey: "bma800xl.screenCaptures.sort",
  firstDir: { name: -1, mtime: -1 },
  initial: { key: "name", dir: -1 },
  onChange: render,
});
let entries = [];
let volume;
let listingRequest = 0;
let previewRequest = 0;
let previewUrl;
let previewAnchor;

function status(id, text, error = false) {
  const el = $(id);
  el.className = error ? "msg err" : "msg";
  el.textContent = text;
}

function clearPreview() {
  ++previewRequest;
  const image = $("capture-image");
  image.hidden = true;
  image.removeAttribute("src");
  if (previewUrl) {
    URL.revokeObjectURL(previewUrl);
    previewUrl = undefined;
  }
}

function closePreview() {
  const dialog = $("capture-preview");
  dialog.close();
}

function positionPreview() {
  const dialog = $("capture-preview");
  if (!dialog.open || !previewAnchor) return;
  const { x, y } = previewAnchor;
  const { width, height } = dialog.getBoundingClientRect();
  const { clientWidth, clientHeight } = document.documentElement;
  const gap = 8;
  const left = Math.max(gap, Math.min(x + gap, clientWidth - width - gap));
  let top = y + gap;
  if (top + height > clientHeight - gap && y - height - gap >= gap) {
    top = y - height - gap;
  }
  dialog.style.left = `${left}px`;
  dialog.style.top = `${Math.max(gap, Math.min(top, clientHeight - height - gap))}px`;
}

async function preview(entry, event) {
  clearPreview();
  const request = previewRequest;
  const dialog = $("capture-preview");
  const image = $("capture-image");
  const name = entry.name;
  const path = FOLDER + "/" + name;
  const download = $("capture-download");
  download.href = downloadUrl(volume, path);
  download.download = name;
  $("capture-preview-name").textContent = name;
  status("capture-preview-status", "Loading preview…");
  if (event.detail) {
    previewAnchor = { x: event.clientX, y: event.clientY };
  } else {
    const rect = event.currentTarget.getBoundingClientRect();
    previewAnchor = { x: rect.left, y: rect.top + rect.height / 2 };
  }
  dialog.showModal();
  positionPreview();
  try {
    const bytes = await readFile(volume, path);
    if (!dialog.open || request !== previewRequest) return;
    previewUrl = URL.createObjectURL(new Blob([bytes], { type: "image/png" }));
    image.src = previewUrl;
    await image.decode();
    if (!dialog.open || request !== previewRequest) return;
    image.alt = "Screen capture " + name;
    image.hidden = false;
    status("capture-preview-status", "");
    positionPreview();
  } catch (e) {
    if (!dialog.open || request !== previewRequest) return;
    if (previewUrl) {
      image.removeAttribute("src");
      URL.revokeObjectURL(previewUrl);
      previewUrl = undefined;
    }
    status("capture-preview-status", "Could not preview " + name + " — " + e.message, true);
    positionPreview();
  }
}

function render() {
  const { key, dir: direction } = sort;
  const rows = document.createDocumentFragment();
  const sorted = entries.slice().sort((a, b) => {
    const byName = a.name.localeCompare(b.name);
    if (key === "name") return byName * direction;
    if (!a.mtime || !b.mtime) {
      if (a.mtime || b.mtime) return a.mtime ? -1 : 1;
      return byName * direction;
    }
    return (a.mtime.localeCompare(b.mtime) || byName) * direction;
  });
  for (const entry of sorted) {
    const row = document.createElement("tr");
    const nameCell = row.insertCell();
    const button = document.createElement("button");
    button.type = "button";
    button.className = "capture-name";
    button.textContent = entry.name;
    button.setAttribute("aria-label", "Preview " + entry.name);
    button.setAttribute("aria-haspopup", "dialog");
    button.addEventListener("click", (event) => preview(entry, event));
    nameCell.append(button);
    const date = entry.mtime ? entry.mtime.replace("T", " ") : "Unknown date";
    const mobileDate = document.createElement("div");
    mobileDate.className = "fmeta";
    mobileDate.textContent = date;
    nameCell.append(mobileDate);
    const dateCell = row.insertCell();
    dateCell.className = "col-mod";
    dateCell.textContent = date;
    const link = document.createElement("a");
    link.href = downloadUrl(volume, FOLDER + "/" + entry.name);
    link.download = entry.name;
    link.textContent = "Download";
    link.setAttribute("aria-label", "Download " + entry.name);
    row.insertCell().append(link);
    rows.append(row);
  }
  $("capture-rows").replaceChildren(rows);
}

export async function showScreenCaptures() {
  const request = ++listingRequest;
  closePreview();
  entries = [];
  render();
  status("capture-status", "Loading screen captures…");
  try {
    const data = await listDir(null, FOLDER);
    if (request !== listingRequest) return;
    volume = data.vol;
    entries = data.entries.filter((e) => !e.dir && /\.png$/i.test(e.name));
    render();
    status("capture-status", data.truncated ? "Only part of the folder is shown."
      : entries.length === 0 ? "No screen captures yet." : "");
  } catch (e) {
    if (request !== listingRequest) return;
    status("capture-status", e.status === 404 ? "No screen captures yet."
      : "Could not list screen captures — " + e.message, e.status !== 404);
  }
}

export function hideScreenCaptures() {
  ++listingRequest;
  closePreview();
}

export function initScreenCaptures() {
  initCaptureSort();
  $("capture-refresh").addEventListener("click", showScreenCaptures);
  window.addEventListener("resize", positionPreview);
  const dialog = $("capture-preview");
  dialog.addEventListener("close", () => {
    if (!dialog.open) clearPreview();
  });
}
