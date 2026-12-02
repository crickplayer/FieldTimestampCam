// Helpers for reading ESP32 firmware files: what kind of image a .bin is, which chip
// it was built for, its partition table and app description. No browser APIs, so the
// same code runs in Node for tests (test-flasher/image-tools.test.mjs).

// IMAGE_CHIP_ID (image header byte 12-13) → chip name and bootloader flash offset.
// Values match esptool / esptool-js.
export const CHIPS = {
  0:  { name: "ESP32",     boot: 0x1000 },
  2:  { name: "ESP32-S2",  boot: 0x1000 },
  5:  { name: "ESP32-C3",  boot: 0x0 },
  9:  { name: "ESP32-S3",  boot: 0x0 },
  12: { name: "ESP32-C2",  boot: 0x0 },
  13: { name: "ESP32-C6",  boot: 0x0 },
  16: { name: "ESP32-H2",  boot: 0x0 },
  18: { name: "ESP32-P4",  boot: 0x2000 },
  20: { name: "ESP32-C61", boot: 0x0 },
  23: { name: "ESP32-C5",  boot: 0x2000 },
  25: { name: "ESP32-H21", boot: 0x0 },
  28: { name: "ESP32-H4",  boot: 0x2000 },
  32: { name: "ESP32-S31", boot: 0x2000 },
};
export const chipNameFromId = (id) => (CHIPS[id] ? CHIPS[id].name : `unknown chip (id ${id})`);

const IMAGE_MAGIC = 0xe9;
const APP_DESC_OFFSET = 32;   // 24-byte image header + 8-byte first segment header
const PART_TABLE_OFFSETS = [0x8000, 0x9000, 0xa000, 0xb000, 0xc000, 0xd000, 0xe000, 0xf000];
const MAX_FLASH = 32 * 1024 * 1024;

export const fmtHex = (n, pad = 0) => "0x" + n.toString(16).padStart(pad, "0");
export function fmtSize(n) {
  if (n >= 1048576) return (n / 1048576).toFixed(2) + " MB";
  if (n >= 1024) return (n / 1024).toFixed(n >= 10240 ? 0 : 1) + " KB";
  return n + " B";
}

const u16 = (d, o) => d[o] | (d[o + 1] << 8);
const u32 = (d, o) => (d[o] | (d[o + 1] << 8) | (d[o + 2] << 16) | (d[o + 3] << 24)) >>> 0;
function cstr(d, o, len) {
  let s = "";
  for (let i = 0; i < len && o + i < d.length; i++) {
    const c = d[o + i];
    if (c === 0) break;
    s += c >= 32 && c < 127 ? String.fromCharCode(c) : "?";
  }
  return s;
}

// Chip id from an image header at `off`, or null if there's no valid ESP32 header.
export function headerChipId(d, off = 0) {
  if (d.length < off + 24 || d[off] !== IMAGE_MAGIC) return null;
  const id = u16(d, off + 12);
  return CHIPS[id] ? id : null;
}
export function hasAppDesc(d, off = 0) {
  const o = off + APP_DESC_OFFSET;
  return d.length >= o + 4 && d[o] === 0x32 && d[o + 1] === 0x54 && d[o + 2] === 0xcd && d[o + 3] === 0xab;
}
export function readAppDesc(d, off = 0) {
  if (!hasAppDesc(d, off)) return null;
  const o = off + APP_DESC_OFFSET;
  return {
    version: cstr(d, o + 16, 32),
    projectName: cstr(d, o + 48, 32),
    time: cstr(d, o + 80, 16),
    date: cstr(d, o + 96, 16),
    idfVersion: cstr(d, o + 112, 32),
  };
}

const APP_SUBTYPES = { 0x00: "factory", 0x20: "test" };
const DATA_SUBTYPES = { 0x00: "otadata", 0x01: "phy", 0x02: "nvs", 0x03: "coredump", 0x04: "nvs_keys",
  0x05: "efuse", 0x80: "esphttpd", 0x81: "fat", 0x82: "spiffs", 0x83: "littlefs" };
function typeName(type, sub) {
  if (type === 0) return sub >= 0x10 && sub <= 0x1f ? `app/ota_${sub - 0x10}` : `app/${APP_SUBTYPES[sub] || fmtHex(sub)}`;
  if (type === 1) return `data/${DATA_SUBTYPES[sub] || fmtHex(sub)}`;
  if (type === 2) return `bootloader/${fmtHex(sub)}`;
  if (type === 3) return `partition_table/${fmtHex(sub)}`;
  return `${fmtHex(type)}/${fmtHex(sub)}`;
}

// Parse a partition table that starts at `off`. Returns [] if there isn't one.
export function parsePartitionTable(d, off = 0) {
  const out = [];
  for (let o = off; o + 32 <= d.length && o < off + 0xc00; o += 32) {
    if (d[o] !== 0xaa || d[o + 1] !== 0x50) break;   // 0xEBEB = MD5 entry, 0xFFFF = end
    const type = d[o + 2], subtype = d[o + 3];
    out.push({
      type, subtype, typeName: typeName(type, subtype),
      offset: u32(d, o + 4), size: u32(d, o + 8),
      label: cstr(d, o + 12, 16), flags: u32(d, o + 28),
    });
  }
  return out;
}
function findPartitionTable(d) {
  for (const off of PART_TABLE_OFFSETS) {
    const t = parsePartitionTable(d, off);
    if (t.length) return { at: off, table: t };
  }
  return null;
}
// The slot the bootloader runs when otadata is blank: factory, else ota_0, else the first app.
export function bootAppSlot(table) {
  const apps = table.filter((p) => p.type === 0);
  return apps.find((p) => p.subtype === 0x00) || apps.find((p) => p.subtype === 0x10) || apps[0] || null;
}

// Work out what a .bin file is.
//   kind "full":       bootloader + partition table (+ app), flashed at 0x0
//   kind "app":        application only (Arduino "sketch.bin", PlatformIO "firmware.bin", OTA files)
//   kind "bootloader": bootloader only
//   kind "partitions": partition table only
//   kind "unknown"
// `installable` says whether the simple "install this file" button can handle it.
export function analyzeImage(d) {
  const r = { kind: "unknown", installable: false, chipId: null, bootOffset: null,
              partitionsAt: null, partitions: null, app: null, problem: null };
  if (!d || d.length < 32) { r.problem = "The file is empty or too small."; return r; }
  if (d.length > MAX_FLASH) { r.problem = "The file is bigger than any ESP32 flash chip."; return r; }

  // Full image: a bootloader at the chip's bootloader offset plus a partition table.
  for (const off of [0x0, 0x1000, 0x2000]) {
    const id = headerChipId(d, off);
    if (id == null || hasAppDesc(d, off) || CHIPS[id].boot !== off) continue;
    // Bytes before the bootloader must be blank (0xFF) or it isn't a clean merged image.
    let blank = true;
    for (let i = 0; i < off; i++) if (d[i] !== 0xff) { blank = false; break; }
    if (!blank) continue;
    const pt = findPartitionTable(d);
    if (!pt) {
      r.kind = "bootloader"; r.chipId = id; r.bootOffset = off;
      r.problem = off === 0 ? null : "Bootloader with blank space in front, but no partition table.";
      return r;
    }
    r.kind = "full"; r.chipId = id; r.bootOffset = off;
    r.partitionsAt = pt.at; r.partitions = pt.table;
    const slot = bootAppSlot(pt.table);
    if (slot && slot.offset < d.length) {
      if (headerChipId(d, slot.offset) === id) r.app = readAppDesc(d, slot.offset);
      else r.problem = `The app slot "${slot.label}" at ${fmtHex(slot.offset)} has no valid app in this file.`;
    } else if (slot) {
      r.problem = `The file ends before the app slot "${slot.label}" at ${fmtHex(slot.offset)}: it has no app.`;
    }
    r.installable = !r.problem;
    return r;
  }

  // App-only image.
  if (d[0] === IMAGE_MAGIC && hasAppDesc(d, 0)) {
    r.kind = "app"; r.chipId = headerChipId(d, 0);
    r.app = readAppDesc(d, 0);
    if (r.chipId == null) r.problem = "The app header names a chip this page doesn't know.";
    r.installable = !r.problem;
    return r;
  }

  // Bootloader built for address 0x1000/0x2000 but saved on its own.
  if (d[0] === IMAGE_MAGIC && headerChipId(d, 0) != null) {
    r.kind = "bootloader"; r.chipId = headerChipId(d, 0); r.bootOffset = CHIPS[r.chipId].boot;
    return r;
  }

  const pt = parsePartitionTable(d, 0);
  if (pt.length) { r.kind = "partitions"; r.partitions = pt; return r; }

  if (d[0] === IMAGE_MAGIC) r.problem = "Looks like an ESP8266 or very old ESP32 image. Use the Advanced section with the right address.";
  else if (d.slice(0, 0x1000).every((b) => b === 0xff)) r.problem = "Starts with blank space but has no bootloader where expected.";
  else r.problem = "This isn't an ESP32 firmware image.";
  return r;
}

// Suggest a flash address for a file in the Advanced section.
export function guessAddress(name, d, bootOffset) {
  const n = (name || "").toLowerCase();
  const a = analyzeImage(d);
  if (a.kind === "full") return { address: 0x0, why: `full image for ${chipNameFromId(a.chipId)}` };
  if (/boot_app0/.test(n)) return { address: 0xe000, why: "boot_app0 (Arduino OTA selector)" };
  if (a.kind === "bootloader" || /bootloader/.test(n)) {
    const off = bootOffset != null ? bootOffset : a.bootOffset;
    return off != null
      ? { address: off, why: `bootloader${a.chipId != null ? " for " + chipNameFromId(a.chipId) : ""}` }
      : { address: null, why: "bootloader: connect the board to fill in its address" };
  }
  if (a.kind === "partitions" || /partition/.test(n)) return { address: 0x8000, why: "partition table" };
  if (a.kind === "app") {
    const proj = a.app && a.app.projectName && a.app.projectName !== "arduino-lib-builder" ? " " + a.app.projectName : "";
    return { address: 0x10000, why: `app${proj} (first app slot in standard layouts)` };
  }
  if (/spiffs|littlefs|fatfs|ffat/.test(n)) return { address: null, why: "file system image: enter the address from your partition table" };
  return { address: null, why: a.problem || "unknown file: enter its address" };
}

// ---------------------------------------------------------------- MD5 (hex)
// esptool-js uses this to check the written flash against the file.
const S = [7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22,
  5, 9, 14, 20, 5, 9, 14, 20, 5, 9, 14, 20, 5, 9, 14, 20,
  4, 11, 16, 23, 4, 11, 16, 23, 4, 11, 16, 23, 4, 11, 16, 23,
  6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21];
const K = Array.from({ length: 64 }, (_, i) => Math.floor(Math.abs(Math.sin(i + 1)) * 2 ** 32) >>> 0);
export function md5Hex(input) {
  const len = input.length;
  const total = (((len + 8) >>> 6) + 1) * 64;
  const buf = new Uint8Array(total);
  buf.set(input);
  buf[len] = 0x80;
  const bits = len * 8;
  const dv = new DataView(buf.buffer);
  dv.setUint32(total - 8, bits >>> 0, true);
  dv.setUint32(total - 4, Math.floor(bits / 2 ** 32), true);
  let a0 = 0x67452301, b0 = 0xefcdab89, c0 = 0x98badcfe, d0 = 0x10325476;
  const M = new Uint32Array(16);
  for (let off = 0; off < total; off += 64) {
    for (let i = 0; i < 16; i++) M[i] = dv.getUint32(off + i * 4, true);
    let A = a0, B = b0, C = c0, D = d0;
    for (let i = 0; i < 64; i++) {
      let F, g;
      if (i < 16) { F = (B & C) | (~B & D); g = i; }
      else if (i < 32) { F = (D & B) | (~D & C); g = (5 * i + 1) % 16; }
      else if (i < 48) { F = B ^ C ^ D; g = (3 * i + 5) % 16; }
      else { F = C ^ (B | ~D); g = (7 * i) % 16; }
      F = (F + A + K[i] + M[g]) >>> 0;
      A = D; D = C; C = B;
      B = (B + ((F << S[i]) | (F >>> (32 - S[i])))) >>> 0;
    }
    a0 = (a0 + A) >>> 0; b0 = (b0 + B) >>> 0; c0 = (c0 + C) >>> 0; d0 = (d0 + D) >>> 0;
  }
  const out = new Uint8Array(16), ov = new DataView(out.buffer);
  ov.setUint32(0, a0, true); ov.setUint32(4, b0, true); ov.setUint32(8, c0, true); ov.setUint32(12, d0, true);
  return Array.from(out, (b) => b.toString(16).padStart(2, "0")).join("");
}
