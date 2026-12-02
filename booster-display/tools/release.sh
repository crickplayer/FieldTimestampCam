#!/usr/bin/env bash
# Build the booster display firmware and publish the release files.
#
#   booster-display/firmware/   MERGED-USB-0x0 (USB) + WIFI-PAGE-ONLY (Wi-Fi page)
#   docs/firmware/              same files + manifest.json for the phone flasher
#                               (GitHub Pages: https://crickplayer.github.io/FieldTimestampCam/)
#
# Usage: booster-display/tools/release.sh   (PIO=/path/to/pio to override)
# Version comes from FW_VERSION in src/ota.h. Bump it before releasing.
set -euo pipefail

here="$(cd "$(dirname "$0")/.." && pwd)"
repo="$(cd "$here/.." && pwd)"
PIO="${PIO:-pio}"
cd "$here"

ver="$(sed -n 's/^#define FW_VERSION "\(.*\)"/\1/p' src/ota.h)"
[ -n "$ver" ] || { echo "FW_VERSION not found in src/ota.h" >&2; exit 1; }

"$PIO" run

build=".pio/build/esp32-c3-super-mini"
pkgs="${PLATFORMIO_CORE_DIR:-$HOME/.platformio}/packages"
esptool_dir="$(ls -d "$pkgs"/tool-esptoolpy* | head -1)"
pio_python="$(dirname "$(command -v "$PIO")")/python"
[ -x "$pio_python" ] || pio_python=python3

app_bytes="$(stat -c %s "$build/firmware.bin")"
slot=$((1280 * 1024))
echo "App image: $app_bytes bytes of $slot ($(( app_bytes * 100 / slot ))%)"
if [ "$app_bytes" -ge "$slot" ]; then
  echo "App is larger than the 1.25 MB OTA slot - stop and check with the user." >&2
  exit 1
fi

merged="booster-display-v$ver-esp32c3-MERGED-USB-0x0.bin"
wifi="booster-display-v$ver-esp32c3-WIFI-PAGE-ONLY.bin"

rm -f firmware/booster-display-v*-esp32c3-*.bin
PYTHONPATH="$esptool_dir" "$pio_python" "$esptool_dir/esptool.py" --chip esp32c3 merge_bin \
  -o "firmware/$merged" --flash_mode dio --flash_freq 40m --flash_size 4MB \
  0x0 "$build/bootloader.bin" 0x8000 "$build/partitions.bin" \
  0xe000 "$pkgs/framework-arduinoespressif32/tools/partitions/boot_app0.bin" \
  0x10000 "$build/firmware.bin"
cp "$build/firmware.bin" "firmware/$wifi"

mkdir -p "$repo/docs/firmware"
rm -f "$repo"/docs/firmware/booster-display-v*-esp32c3-*.bin
cp "firmware/$merged" "firmware/$wifi" "$repo/docs/firmware/"
cat > "$repo/docs/firmware/manifest.json" <<EOF
{
  "version": "$ver",
  "date": "$(date -u +%Y-%m-%d)",
  "merged": "$merged",
  "wifi": "$wifi",
  "appBytes": $app_bytes,
  "slotBytes": $slot
}
EOF
echo "Released v$ver:"
ls -la firmware "$repo/docs/firmware"
