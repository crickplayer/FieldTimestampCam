# ESP32 Flasher (any ESP32 board)

A web page that installs firmware on **any ESP32-family board** over USB, from Chrome on an Android phone or Chrome/Edge on a computer. No app or drivers to install.

This is the `universal-esp32-flasher` branch. The **ESP32-C3-only booster display flasher** stays on its own branch (`ccr-53854221-789azq`) and is unchanged.

## What it supports

| | |
|---|---|
| **Chips** | ESP32, ESP32-S2, S3, C2, C3, C5, C6, C61, H2, P4 (anything esptool-js 0.7.1 knows) |
| **Phone (Android Chrome, WebUSB)** | Native-USB boards (C3/S3/C6/H2 "Super Mini" etc.), CH340/CH341, CH343, CH9102 |
| **Computer (Chrome/Edge, Web Serial)** | All of the above, plus CP2102/CP2104 and FTDI |

CP210x and FTDI boards can't be used from Android Chrome because it has no driver for those USB chips. Use a computer for them.

## What it does

1. **Connect:** detects the chip and shows its model, flash size, MAC and USB chip.
2. **Install a ready-made firmware:** a list from `firmware/manifest.json`, filtered to the connected chip.
3. **Install a `.bin` file:** reads the file first and works out:
   - **Full / merged image** (bootloader + partition table + app): written at `0x0`. The page checks that the file's chip and bootloader position match the board (for example 0x1000 on ESP32/S2, 0x0 on C3/S3/C6, 0x2000 on C5/P4).
   - **App-only image** (Arduino `sketch.bin`, PlatformIO `firmware.bin`, OTA files such as `…WIFI-PAGE-ONLY.bin`): the page reads the board's own partition table, writes the app into its factory / `ota_0` slot and clears `otadata` so the board starts it. It never writes an app over the bootloader.
   - A file built for a different chip is refused before anything is written.
4. **Advanced:** several files at chosen addresses (`bootloader.bin`, `partitions.bin`, `boot_app0.bin`, app, file-system images). Addresses are suggested from the file and the chip. Overlaps and unaligned addresses are refused.
5. **Every write is verified** by MD5 against the flash.
6. **Live log** at a selectable baud rate, with restart, copy and save.
7. **Recovery:** erase the whole flash.

## Adding firmware to the list

Put the merged `.bin` in `docs/firmware/` and add an entry to `docs/firmware/manifest.json`:

```json
{
  "builds": [
    {
      "name": "Booster display",
      "board": "ESP32-C3 Super Mini + Super Starter booster display",
      "chip": "ESP32-C3",
      "version": "1.3.0",
      "date": "2026-12-02",
      "file": "booster-display-v1.3.0-esp32c3-MERGED-USB-0x0.bin",
      "wifiFile": "booster-display-v1.3.0-esp32c3-WIFI-PAGE-ONLY.bin",
      "notes": "optional"
    }
  ]
}
```

- `chip` must be the exact esptool name (`ESP32`, `ESP32-S3`, `ESP32-C3`, …).
- `file` must be a full merged image.
- `wifiFile` is optional; it adds a download button for the board's own Wi-Fi update page.

Making a merged image:
- **PlatformIO:** `esptool.py --chip <chip> merge_bin -o merged.bin <bootloader offset> bootloader.bin 0x8000 partitions.bin 0xe000 boot_app0.bin 0x10000 firmware.bin`
- **Arduino IDE 2:** *Sketch → Export Compiled Binary* gives `*.merged.bin`.

## Files

- `index.html`: the page
- `image-tools.js`: reads `.bin` files (image type, chip, partition table, app info, MD5)
- `vendor/`: esptool-js 0.7.1 and web-serial-polyfill 1.0.15 (Apache-2.0), stored here so the page works offline once loaded
- `firmware/`: ready-made firmware and `manifest.json`

Tests for `image-tools.js`: `node --test test-flasher/image-tools.test.mjs`

## Publishing

GitHub Pages serves **one** branch per repository. To publish this page, set *Settings → Pages → Branch* to `universal-esp32-flasher`, folder `/docs`. That replaces the C3 booster page at the same address, so the C3 page would need its own repository (or a subfolder here) to stay online too.
