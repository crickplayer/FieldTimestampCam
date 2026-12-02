// Run: node --test test-flasher/
import test from "node:test";
import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { createHash } from "node:crypto";
import { analyzeImage, guessAddress, md5Hex, parsePartitionTable, bootAppSlot } from "../docs/image-tools.js";

const fw = (n) => new Uint8Array(readFileSync(new URL("../docs/firmware/" + n, import.meta.url)));
const merged = fw("booster-display-v1.3.0-esp32c3-MERGED-USB-0x0.bin");
const app = fw("booster-display-v1.3.0-esp32c3-WIFI-PAGE-ONLY.bin");

function withChip(img, off, id) { const c = img.slice(); c[off + 12] = id & 255; c[off + 13] = id >> 8; return c; }
function partEntry(type, sub, offset, size, label) {
  const e = new Uint8Array(32); const v = new DataView(e.buffer);
  e[0] = 0xaa; e[1] = 0x50; e[2] = type; e[3] = sub; v.setUint32(4, offset, true); v.setUint32(8, size, true);
  e.set(new TextEncoder().encode(label), 12); return e;
}
function table(entries) { const t = new Uint8Array(0xc00).fill(0xff); entries.forEach((e, i) => t.set(e, i * 32)); return t; }
const ARDUINO_TABLE = table([
  partEntry(1, 0x02, 0x9000, 0x5000, "nvs"), partEntry(1, 0x00, 0xe000, 0x2000, "otadata"),
  partEntry(0, 0x10, 0x10000, 0x140000, "app0"), partEntry(0, 0x11, 0x150000, 0x140000, "app1"),
  partEntry(1, 0x82, 0x290000, 0x160000, "spiffs"),
]);
// A classic-ESP32 merged image: 0xFF up to 0x1000, bootloader, table at 0x8000, app at 0x10000.
function esp32Merged({ withApp = true } = {}) {
  const boot = withChip(merged.slice(0, 0x4000), 0, 0);
  const a = withChip(app, 0, 0);
  const img = new Uint8Array(withApp ? 0x10000 + a.length : 0x9000).fill(0xff);
  img.set(boot, 0x1000); img.set(ARDUINO_TABLE, 0x8000); if (withApp) img.set(a, 0x10000);
  return img;
}

test("C3 merged booster image is a full, installable image", () => {
  const r = analyzeImage(merged);
  assert.equal(r.kind, "full"); assert.equal(r.chipId, 5); assert.equal(r.bootOffset, 0);
  assert.equal(r.partitionsAt, 0x8000); assert.ok(r.installable, r.problem);
  assert.ok(r.app && r.app.projectName.length > 0);
});
test("C3 WIFI-PAGE-ONLY file is an app-only image", () => {
  const r = analyzeImage(app);
  assert.equal(r.kind, "app"); assert.equal(r.chipId, 5); assert.ok(r.installable);
  assert.equal(r.app.projectName, analyzeImage(merged).app.projectName);
});
test("classic ESP32 merged image (bootloader at 0x1000) is recognised", () => {
  const r = analyzeImage(esp32Merged());
  assert.equal(r.kind, "full"); assert.equal(r.chipId, 0); assert.equal(r.bootOffset, 0x1000);
  assert.ok(r.installable, r.problem);
  assert.equal(bootAppSlot(r.partitions).label, "app0");
});
test("merged image that stops before the app is refused", () => {
  const r = analyzeImage(esp32Merged({ withApp: false }));
  assert.equal(r.kind, "full"); assert.equal(r.installable, false); assert.match(r.problem, /no app/);
});
test("S3 and C6 app-only images report their chip", () => {
  assert.equal(analyzeImage(withChip(app, 0, 9)).chipId, 9);
  assert.equal(analyzeImage(withChip(app, 0, 13)).chipId, 13);
});
test("C3 bootloader alone, partition table alone, junk", () => {
  assert.equal(analyzeImage(merged.slice(0, 0x7000)).kind, "bootloader");
  assert.equal(analyzeImage(ARDUINO_TABLE).kind, "partitions");
  const junk = analyzeImage(new Uint8Array(5000).fill(7));
  assert.equal(junk.kind, "unknown"); assert.equal(junk.installable, false);
});
test("C3-style bootloader placed at 0x1000 is not treated as a full image", () => {
  const img = new Uint8Array(0x20000).fill(0xff);
  img.set(merged.slice(0, 0x20000 - 0x1000), 0x1000);   // C3 bootloader belongs at 0x0
  assert.notEqual(analyzeImage(img).kind, "full");
});
test("partition table parsing", () => {
  const t = parsePartitionTable(merged, 0x8000);
  assert.ok(t.length >= 3);
  assert.ok(t.some((p) => p.typeName === "data/otadata"));
});
test("address guesses", () => {
  assert.equal(guessAddress("x.ino.bootloader.bin", withChip(merged.slice(0, 0x6000), 0, 0), 0x1000).address, 0x1000);
  assert.equal(guessAddress("x.ino.partitions.bin", ARDUINO_TABLE, 0).address, 0x8000);
  assert.equal(guessAddress("boot_app0.bin", new Uint8Array(0x2000).fill(0xff), 0).address, 0xe000);
  assert.equal(guessAddress("firmware.bin", app, 0).address, 0x10000);
  assert.equal(guessAddress("merged.bin", merged, 0).address, 0);
  assert.equal(guessAddress("spiffs.bin", new Uint8Array(4096), 0).address, null);
});
test("md5 matches node crypto", () => {
  for (const n of [0, 1, 55, 56, 63, 64, 65, 1000, 123457]) {
    const d = new Uint8Array(n).map((_, i) => (i * 31 + 7) & 255);
    assert.equal(md5Hex(d), createHash("md5").update(d).digest("hex"), "len " + n);
  }
  assert.equal(md5Hex(merged), createHash("md5").update(merged).digest("hex"));
});
