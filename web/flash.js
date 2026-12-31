// Backs up, installs and restores an NM-TV-154 from the browser, over Web Serial.
import { ESPLoader, Transport } from "./vendor/esptool-js-0.8.1.js";

const FLASH_BYTES = 0x400000;
const CH340 = 0x1a86;  // the board's USB chip; other ESP boards are not offered
const $ = (id) => document.getElementById(id);
let busy = false, backedUp = false;

const log = (line) => { $("log").textContent += line + "\n"; $("log").scrollTop = 1e9; };
const terminal = { clean() {}, write: (s) => log(s), writeLine: (s) => log(s) };

function status(text, bad = false) {
  $("status").textContent = text;
  $("status").className = bad ? "bad" : "";
  log(text);
}
function progress(fraction) {
  $("progress").hidden = fraction === null;
  $("progress").value = fraction ?? 0;
}
function refresh() {
  const ok = "serial" in navigator && !busy;
  $("backup").disabled = !ok;
  $("install").disabled = !ok || !(backedUp || $("skip").checked);
  $("restore").disabled = !ok || !$("file").files.length;
}

// Connects, checks that this is the right board, runs the job and restarts the board.
async function withBoard(job) {
  busy = true;
  refresh();
  let transport;
  try {
    const port = await navigator.serial.requestPort({ filters: [{ usbVendorId: CH340 }] });
    transport = new Transport(port, false);
    const loader = new ESPLoader({ transport, baudrate: 460800, terminal });
    status("Connecting...");
    await loader.main();
    const chip = loader.chip.CHIP_NAME, size = await loader.detectFlashSize();
    if (chip !== "ESP32" || size !== "4MB")
      throw new Error(`this is a ${chip} with ${size ?? "unknown"} flash, not an NM-TV-154. Nothing was written.`);
    await job(loader);
    await loader.after("hard_reset");
  } catch (e) {
    if (e.name === "NotFoundError") status("No port chosen.", true);
    else status("Failed: " + e.message, true);
  } finally {
    try { await transport?.disconnect(); } catch { /* already closed */ }
    progress(null);
    busy = false;
    refresh();
  }
}

async function sha256(data) {
  const d = await crypto.subtle.digest("SHA-256", data);
  return [...new Uint8Array(d)].map((b) => b.toString(16).padStart(2, "0")).join("");
}

async function backup(loader) {
  status("Reading the whole flash. Leave the cable in.");
  let got = 0;
  const data = await loader.readFlash(0, FLASH_BYTES, (packet) => progress((got += packet.length) / FLASH_BYTES));
  if (data.length !== FLASH_BYTES) throw new Error("the backup came out the wrong size");
  const link = document.createElement("a");
  link.href = URL.createObjectURL(new Blob([data], { type: "application/octet-stream" }));
  link.download = `nm-tv-154-backup-${new Date().toISOString().slice(0, 10)}.bin`;
  link.click();
  backedUp = true;
  status(`Backup saved as ${link.download}. SHA-256 ${(await sha256(data)).slice(0, 16)}...`);
}

// Settings saved by other firmware (its Wi-Fi password and wallet among them) would stay behind
// and can get in the way, so they are erased unless this board already has Nib's layout.
async function withCleanSettings(loader, parts) {
  const table = parts.find((p) => p.address === 0x8000).data;
  const present = await loader.readFlash(0x8000, table.length);
  if (present.length === table.length && table.every((b, i) => b === present[i])) return parts;
  log("First install on this board: clearing the old firmware's saved settings.");
  return [...parts, { address: 0x9000, data: new Uint8Array(0x5000).fill(0xff) }];
}

async function write(loader, fileArray, done) {
  const total = fileArray.reduce((n, f) => n + f.data.length, 0);
  const before = fileArray.map((_, i) => fileArray.slice(0, i).reduce((n, f) => n + f.data.length, 0));
  await loader.writeFlash({
    fileArray, flashMode: "keep", flashFreq: "keep", flashSize: "keep", eraseAll: false, compress: true,
    reportProgress: (i, written, size) => progress((before[i] + (written / size) * fileArray[i].data.length) / total),
  });
  status(done);
}

// Everything is downloaded and checked before the board is touched.
async function firmware() {
  const get = async (path) => {
    const r = await fetch(path, { cache: "no-store" });
    if (!r.ok) throw new Error(`could not download ${path}`);
    return r;
  };
  const manifest = await (await get("firmware/manifest.json")).json();
  return Promise.all(manifest.parts.map(async (p) => {
    const data = new Uint8Array(await (await get("firmware/" + p.file)).arrayBuffer());
    if (await sha256(data) !== p.sha256) throw new Error(`${p.file} arrived damaged`);
    return { address: p.address, data };
  }));
}

$("backup").onclick = () => withBoard(backup);
$("install").onclick = async () => {
  let parts;
  try { parts = await firmware(); } catch (e) { return status("Failed: " + e.message, true); }
  await withBoard(async (l) => write(l, await withCleanSettings(l, parts), "Installed. The board is restarting."));
};
$("restore").onclick = async () => {
  const data = new Uint8Array(await $("file").files[0].arrayBuffer());
  // A full backup is exactly the size of the flash and has the bootloader at 0x1000.
  if (data.length !== FLASH_BYTES || data[0x1000] !== 0xe9)
    return status("That file is not a full 4 MB backup of this board.", true);
  await withBoard((l) => write(l, [{ address: 0, data }], "Restored. The board is restarting."));
};
$("skip").onchange = $("file").onchange = refresh;
$("unsupported").hidden = "serial" in navigator;
refresh();
