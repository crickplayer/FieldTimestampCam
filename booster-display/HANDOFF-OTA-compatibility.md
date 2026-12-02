# Handoff: every new firmware must stay OTA-compatible

**Project:** ESP32 booster-display board (TruckTracker repo, `C:\Users\crick\Documents\TruckTracker`; build outputs in `C:\Users\crick\Documents\ESP32`)
**Date:** 2026-12-02
**From:** the OTA session that added Wi-Fi updates (firmware v1.1.0)

## Why this matters

From v1.1.0 on, the board gets updates over Wi-Fi from the Galaxy Z Fold 7, with no USB cable. The updater runs inside the firmware itself. If a new build removes or breaks it, the next update has to go over USB again. **Every future firmware has to keep the board able to receive the *next* firmware over Wi-Fi.**

## Rules for every new build

1. **Keep the update-mode code in every build.**
   - Holding BOOT for 1 second enters update mode.
   - The board starts a Wi-Fi AP `Booster-XXXX` with an 8-digit password shown on the board.
   - The upload page at `192.168.4.1` accepts a `.bin` file.
   - New features get added next to this code. Don't strip it out, rewrite it or put it behind a flag that's off.

2. **Keep the rollback safety.**
   - New firmware must run for **20 seconds** before it marks itself as good. If it crashes before then, the board goes back to the previous firmware.
   - Keep the "mark valid after 20 s" step. Don't move it earlier: the firmware should prove it's stable first.
   - Don't add anything at startup that could block or loop forever before that 20-second point without also reaching the rollback path.

3. **Don't change the partition layout.**
   - The board needs two app slots (app0 / app1) plus the OTA data partition. Each slot is **1.25 MB**.
   - A different partition scheme in a new build won't match what's on the board, and Wi-Fi updates will fail or brick it. Changing it means a USB reflash with the merged file. Only do that if it's planned and the user knows.
   - Keep flash size, flash mode and board settings the same as the v1.1.0 build.

4. **Keep the app under the slot size.**
   - v1.1.0 is **1.03 MB of 1.25 MB** (about 280 KB spare).
   - Check the size after every build and report it. If a feature would go over the limit, stop and tell the user before trimming anything or changing partitions.

5. **Bump the version number** (for example v1.2.0) so the board shows which slot and version it booted.

## Release outputs: always produce both files

| File | What it's for | How to flash |
|---|---|---|
| `booster-display-vX.Y-…-MERGED-USB-0x0.bin` | Full image: bootloader, partitions and app | esptool-js / USB at address `0x0` |
| `booster-display-vX.Y-…-WIFI-PAGE-ONLY.bin` | App only | **Only** through the `192.168.4.1` upload page |

**Warning:** the user once flashed the app-only file at `0x0` with esptool-js. That overwrote the bootloader and the screen went black. The fix was to erase and then flash the merged file at `0x0`. To prevent a repeat:
- Name files as shown above, with **WIFI-PAGE-ONLY** in the app file's name.
- Whenever you hand over files, say plainly which file goes where.

## Test checklist for each new firmware

1. Build. Record the app size and check it's under 1.25 MB.
2. On a board running the previous firmware, hold BOOT for 1 s and check that update mode and the `Booster-XXXX` AP appear.
3. From the Fold, join the AP, open `192.168.4.1` and upload the WIFI-PAGE-ONLY file.
4. The board reboots into the *other* slot and shows the new version.
5. Wait more than 20 s, reboot, and check that it stays on the new version.
6. **Test the new firmware's own updater:** enter update mode from the *new* firmware and upload again. This is the step that proves it's OTA-compatible.
7. (Optional) Upload a deliberately broken build and check that it rolls back.

## Still open from the OTA session

- [ ] The board was being recovered after the 0x0 mix-up: erase, then flash the merged file at `0x0`. Check that it's back on v1.1.0.
- [ ] The full Wi-Fi OTA test from the Fold hasn't been done yet.
- [ ] Rename the existing v1.1 app file to `…-WIFI-PAGE-ONLY.bin`.
- [ ] **The OTA changes and docs aren't committed or pushed to GitHub yet.** Commit and push before anything else so the v1.1.0 updater code isn't lost.
- [ ] Optional: fix the log layout so the console doesn't print in a staircase.
- [ ] Later options the user is open to: (A) a web flasher, (B) a native Android app, (C) BLE OTA.
