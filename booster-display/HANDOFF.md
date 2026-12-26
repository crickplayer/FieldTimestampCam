# Handoff: Super Starter (Leagend JS300) battery display

## Goal
Show the battery info from a Leagend JS300 "Super Starter" (jump-start module installed in the car) on a 1.28" round GC9A01 240x240 SPI screen driven by an ESP32-C3 Super Mini. The data is what the "Super Starter" Android app shows (package `com.dc.js200`). The display must be read-only, with no start/boost or settings commands.

## Firmware v1.4.0: Home Assistant over MQTT (built, not yet tested on hardware)
- The user travels and wants to watch the car battery remotely. The board sits indoors within BLE range of the car, on home Wi-Fi.
- The user's Home Assistant already has an MQTT broker (used by an Amazon air-quality monitor). The user chose MQTT discovery.
- `src/home.h` / `src/home.cpp`:
  - **Wi-Fi:** STA mode at 8.5 dBm (Super Mini). It reconnects by itself, and retries the join every 30 s.
  - **MQTT:** PubSubClient in its own FreeRTOS task (stack 8 KB, priority 1), so a slow broker never blocks the display or BLE.
    - LWT `booster/booster_xxxx/status` offline/online; state JSON `booster/booster_xxxx/state`, retained, every 30 s (or 5 s after an important change).
    - 15 discovery entities under `homeassistant/…/booster_xxxx/<key>/config`. Discovery is re-sent when `homeassistant/status` = online.
  - **Settings:** saved in NVS namespace `home` (ssid, wpass, host, port, user, mpass). Entered on `192.168.4.1/settings` in update mode.
    - `ota.cpp` only got a weak `otaAddRoutes()` hook and a link on the upload page. The updater itself is unchanged.
  - `homeStop()` runs from `otaOnEnterUpdateMode()` before update mode takes the radio.
- `main.cpp`:
  - **Start-up order:** `homeSetup()` (Wi-Fi), then NimBLE, then the 115 KB frame. The frame is only allocated if 60 KB stays free with Wi-Fi on; otherwise the screen draws directly.
  - BLE scan window drops from 80 to 30 ms (of 100) when the home link is on (coexistence; it's enabled in the framework sdkconfig).
  - `buildHomeSnapshot()`:
    - car comes from the newer of live data and broadcast, kept for 15 min, with its age;
    - starter comes from live data only, kept for 5 min.
  - Details page gets an 8th row, "Home Asst" (rows squeeze to 16 px). The version line ends in " HA" when connected.
- **Checked here:**
  - Builds: app 1,150,976 bytes = 87.8 % of the 1.25 MB slot (v1.3.1 was 1,099,392).
  - Compiled `home.cpp` on the host with stub libraries: all 17 published messages are valid JSON, and every `value_template` key is in the state JSON.
  - Settings page screenshot and details-page preview look right.
- **Not checked:** on hardware. Watch these:
  - heap with Wi-Fi + BLE + frame (the `[alive]` log prints `heap=`);
  - BLE link stability with Wi-Fi coexistence;
  - Wi-Fi range at 8.5 dBm.
- Could not reach the user's laptop (Remote Control folders on DESKTOP-PG820KK aren't served to cloud sessions), so the HA side is a written guide: `HOME-ASSISTANT.md`.
  - Broker: use HA's IP, not `core-mosquitto`.
  - It includes automations for low battery, monitor offline and no starter data.

## Wi-Fi updates (OTA), from v1.2.0
- **Every build must stay OTA-compatible.** Follow `HANDOFF-OTA-compatibility.md` (the user's rules from the v1.1.0 OTA session).
- `src/ota.h` / `src/ota.cpp` contain the updater (written in this repo, because the v1.1.0 code was never pushed):
  - Hold BOOT (GPIO 9) for 1 s: Wi-Fi AP `Booster-XXXX` with an 8-digit password on screen, upload page at `192.168.4.1`.
  - The page refuses images without the app marker `0xABCD5432` at byte 32, so the MERGED file is rejected.
  - `verifyRollbackLater()` returns true. The firmware calls `esp_ota_mark_app_valid_cancel_rollback()` after 20 s. The bootloader has rollback enabled.
- Partitions: default.csv (nvs, otadata, app0 and app1 of 1280K each, spiffs, coredump). Don't change them.
- v1.2.0 app size: 1,016,460 bytes, 77.5 % of the 1.25 MB slot. v1.2.1: 1,017,556 bytes, 77.6 %.
- Release files: `firmware/booster-display-v1.2.0-esp32c3-MERGED-USB-0x0.bin` and `...-WIFI-PAGE-ONLY.bin`.
- Bump `FW_VERSION` in `src/ota.h` for every release.
- Serial lines now end in CR+LF, which fixes the staircase in the esptool-js console.

## Enclosure v0.4 (after the first white print)
- User feedback on the v0.3 print:
  - nothing held the ESP32 on the cap;
  - the twist-lock made lining up the USB awkward with the wires inside;
  - the glass-only seat didn't hold the display;
  - 6–8 in jumpers are hard to fit.
- Display: the pocket is now the full module outline (`pcb2d()`: round PCB + tab, depth glass_t + pcb_t). The retainer's header gap is 20 wide, so it presses the sides of the tab.
- Cap:
  - **Push-on** now: the tongue fills the USB slot, which is open at the rim (13 × 7.4 with rounded corners), and keys the cap.
  - Held by 3 PRINTED screws (user's choice over snaps, then asked for printed screws): `scr_ang` 45/180/315 at r 25. Round "rope" thread = off-centre circle (r 2.3, offset 0.5) twisted by linear_extrude: major 5.6, pitch 2, 0.35 radial clearance; the same profile is cut into the d10 bosses (45° wedge to the wall). Phase/handedness checked by intersecting `screw_placed()` with the shell (tw_k = 1 clears, -1 collides). Cap holes 6.2 with a 9.2 × 2.8 counterbore. 6 screws on both plates.
  - Pry notch on the rim at 135°.
- ESP32 clip:
  - 2 fixed hooks at the USB end, at |y| ≈ 5.45, between the socket and the header rows (lip 0.9).
  - A spring beam latch at the antenna end, anchored by a post at y = −11.
  - Corner ledges, fences, and the pad under the socket.
  - `esp_x1` moved 0.4 mm inward to make room for the hooks.
- Checked in OpenSCAD:
  - Intersections of the cap and shell with the board, socket, header strips, dupont housings and a 12 × 6.5 plug grip: none. The board only rests on its supports.
  - All STLs and 3MFs are watertight.
- Buttons re-measured from photos: BOOT/RST side by side 8.5 mm in from the USB edge at y ∓2.4 (BOOT on the GPIO 5..21 row side); socket reaches 6.5 in and sticks out 1.8. The board model was mirrored before (5V row is +y seen from the cap). Plunger d3.0, disc d4.4 flattened toward the socket; holes d3.4 marked B/R.
- The user's jumpers are ~20 cm (8 in). Recommended 10 cm female-female jumpers.
- New `booster-pod-v0.4-reprint.3mf` (shell + inlay, cap, retainer).

## Enclosure v0.3
- Display dimensions measured from the user's photos (XY1.28TFT-S7P module): glass 35.6, PCB 37.2, tab 22.5 wide / 27.2 from centre, pins at 24.1; window 34.2.
- Green AMS accent inlay `accent_inlay.stl` replaces `text_inlay`: window ring, outer rim, BATTERY MONITOR (size 3.6), gauge ticks, battery icon.
- The stand is shown in green.

## Enclosure v0.2 and firmware v1.3.1
- `enclosure/booster_pod.scad` is a parametric OpenSCAD model; print-ready STLs are in `enclosure/stl/`. See `enclosure/README.md`.
  - 66 mm gauge pod with "BATTERY MONITOR" engraved on the bezel (plus an optional AMS inlay).
  - The display header is at the top.
  - The ESP32 sits on the rear cap: components and buttons face the cap, USB-C exits the right side wall.
  - The keyed twist-lock cap has a dovetail slot; the console stand (yaw 15 toward the driver, tilt 10) and the 17 mm ball mount carry the rail.
  - All parts are checked watertight and sit on the bed.
  - The first print is white PLA (fit test). The display dimensions are estimates, so print `fittest` first.
- Firmware v1.3.1: **double-tap BOOT flips the image 180°** (saved in NVS, `Preferences` "ui"/"flip"), needed in the pod.
  - Single tap = page; it's reported 400 ms after release so a double tap can be told apart.
  - 1 s hold = Wi-Fi update.
  - App 1,099,392 bytes (83 %).

## Field test 5 and v1.3.0: LIVE works; redesign
- With v1.2.4 the display reaches **LIVE**: car 12.50 V / 58 % LOW, starter 14.80 V / 98 % IDLE, 43 °C.
- The starter data dropped in and out: `NODATA r6/3 3s`. Same class of bug as before: in LIVE, `now - d.at` wrapped because packets processed after `now` was read set `d.at > now`. Fixed with `ageMs()`, which never wraps, used for every data-age check. The link-lost step label is now computed before `linkState` changes.
- User requests, done in v1.3.0:
  - °F
  - gauge, percent and pill colour follow the status (red for LOW, etc.)
  - better visuals
  - more information from the app
- Implementation:
  - `src/ui.h` / `src/ui.cpp` are pure drawing (UiModel to Adafruit_GFX): FreeSans fonts, rounded gauge arcs, status pills
  - `main.cpp` builds the UiModel and draws it into a 115 KB `GFXcanvas16` frame, pushed with `drawRGBBitmap` (no flicker); it falls back to direct drawing if the allocation fails
  - the frame is freed through the weak hook `otaOnEnterUpdateMode()` before Wi-Fi starts
- Details page (short BOOT tap via `otaTakeShortPress()`; a 1 s hold still opens update mode):
  - start count (D15504), booster fw (D15501), RSSI and last crank V (advert bytes 11-12)
  - alternator check while the engine runs (car V 13.5–14.9 = OK)
- `tools/ui-preview` renders `ui.cpp` on the desktop (stub Arduino headers plus the real GFX library) to PNGs: `preview.cpp`, `render.py`, `sheet.py`.
- App 1,097,568 bytes (83 %).
- Possible next features, from the app's protocol:
  - voltage history graph (D15505, every 2 min)
  - start history and crank quality (D1550A, D15503)
  - battery health / CCA test (D15529, an active test: ask first)
  - on-screen alerts (low power, abnormal crank)
  - excluded on purpose: force start (D1550F) and any settings writes

## Field test 4 and v1.2.4: ROOT CAUSE FOUND (my bug)
- v1.2.3 was installed **over Wi-Fi OTA** (the screen shows `v1.2.3 app1`), so the OTA path works end to end.
- Breadcrumb: `534 START r0/0 4294964…`. The seconds value is a wrapped negative number, so "link lost" fired in the same `loop()` pass as the connect.
- Cause:
  - `loop()` read `connected` at the top, then `connectBooster()` connected, then the link-lost check used the stale `false`
  - it marked the link lost while it was really up, so the next attempt got `conn err 16`
  - `resetBleStack()` then cut the real link, which showed as reason 534
- So the booster has been accepting connections all along.
- v1.2.4 fixes:
  - `connected` and `now` are re-read before the link checks
  - the stack is never reset while a link is up; a live link is closed cleanly instead
- App 1,069,680 bytes (81 %).

## Field test 3 and v1.2.3: link drops with 534
- In the car with v1.2.2, the board **connects** but then drops with `link lost 534` (0x216 = HCI 0x16, terminated by the **local** host). The next attempt gives `conn err 16`, which the stack reset clears.
- Indoors, far from the car: `conn err 13` (timeout, booster out of range). Expected.
- The phone log was blocked: the Fold doesn't see the board over USB-C. Likely cause: the Super Mini lacks CC resistors. The user is getting a USB-C OTG adapter plus an A-to-C cable.
- v1.2.3 puts a breadcrumb on screen at link loss, `<reason> <step> r<rx>/<tx> <secs>s m<mtu>`, e.g. `534 VER r0/1 31s m247`:
  - step: START, VER, GEN, CNT, REQ, ACK, LIVE, or NODATA (this firmware's own 45 s no-data hang-up)
- Reading the result:
  - ~30 s with r0: a GATT/ATT timeout, so a request went unanswered
  - m23: the MTU exchange didn't complete, and 48-byte notifications won't fit
  - NODATA: live data stopped
- App 1,069,648 bytes (81 %).

## Field test 2 and v1.2.2: connection fails with error 6 or 16
- With v1.2.1 in the car, broadcast data works (12.78 V, 86 %, NORMAL). The connection fails with `connect err 6`, and later `connect err 16`.
- NimBLE 2.5.2 source:
  - 6 = `BLE_HS_ENOMEM` from `ble_gap_connect`, because `ble_hs_conn_can_alloc()` fails: no free connection slot (MAX_CONNECTIONS=1), so a stale connection is still in the host.
  - 16 = `BLE_HS_EREJECT` from `NimBLEClient::connect`, because `m_connStatus != DISCONNECTED`.
  - Both are follow-on errors; the first failure is still unknown.
- v1.2.2:
  - error 6 or 16 triggers a full `NimBLEDevice::deinit(true)` and `init()` before the next attempt
  - the screen shows the last three codes (`conn err 13,6,16`)
  - `CORE_DEBUG_LEVEL=1` prints NimBLE errors to serial
- App 1,024,746 bytes (78.2 %).
- Next: read the first code in the history and whether the phone's Bluetooth was off. Get a laptop console log at the car if possible.

## v1.2.1: update mode kept dropping
- Symptom: the UPDATE MODE screen vanished after the phone's first failed join attempt, meaning the board restarted. The phone also dropped the AP because it has no internet (Samsung "Switch to mobile data"); the workaround is to turn mobile data off.
- Suspected cause (not confirmed): Super Mini brownout or instability at full Wi-Fi TX power.
- Fixes:
  - `WiFi.setTxPower(WIFI_POWER_8_5dBm)`
  - RTC_NOINIT state, so an unexpected reset (brownout, crash or watchdog) goes back into update mode with the same password, at most 3 times; planned restarts clear it
  - the reset reason is shown on the update screen and next to the version (e.g. `v1.2.1 app0 brownout`)
- App size 1,017,556 bytes (77.6 %).

## Field test 1 (in the car)
- Broadcast decoding confirmed: the screen showed car 13.25 V / 82 % / NORMAL from adverts.
- The connection attempt failed (status showed "Retry in 5s"); cause unknown, no serial log yet.
- The values then vanished. Likely cause: connect attempts paused scanning, so the 30 s broadcast staleness timer cleared the display.
- Fixes since then:
  - last broadcast values are kept (dimmed, "LAST n MIN AGO") for 15 min
  - scanning runs 15/30/60 s between connect attempts
  - the failure reason (e.g. `connect err 13`, `no FFF0 service`, `notify err`, `link lost N`) is shown on a second status line
  - the status text is clipped to fit
- Next: read the on-screen error and/or capture the serial log; check whether the phone's Bluetooth was on (the booster allows one connection).

## Current status (2026-12-02)
- Firmware builds and runs. The serial heartbeat confirmed the board runs.
- Screen confirmed working **after fixing the wiring**. A screen test showed red/green/blue fills.
- User is about to flash the main firmware and test at the car.
- **Not yet tested on the real booster:** BLE connection, the start-up exchange, live data, and whether the booster's SoC gets reset.

## Hardware and wiring (corrected and confirmed)
Display header order: VCC, GND, SCL, SDA, DC, CS, RST. The user's wire colours are listed in that order.

| Display pin | Wire colour | ESP32-C3 Super Mini |
|---|---|---|
| VCC | red | 3.3 |
| GND | brown | G |
| SCL (SCK) | blue | GPIO 4 |
| SDA (MOSI) | green | GPIO 6 |
| DC | purple | GPIO 3 |
| CS | orange | GPIO 7 |
| RST | yellow | GPIO 10 |

The 5V pin is unused. Earlier the power was reversed (5V into display GND) and SCL was on 3.3V, which caused a dark screen with the backlight on. The display survived.

## Code
- Repo `crickplayer/FieldTimestampCam`, branch `ccr-53854221-789azq`, folder `booster-display/`.
- `src/main.cpp` is the main firmware. `platformio.ini` uses espressif32@6.9.0, board `esp32-c3-devkitm-1`, NimBLE-Arduino 2.5.2, Adafruit GC9A01A 1.2.0, and Adafruit GFX 1.13.0.
- `firmware/booster-display-vX.Y.Z-esp32c3-MERGED-USB-0x0.bin` (USB at 0x0) and `...-WIFI-PAGE-ONLY.bin` (the Wi-Fi upload page only).
- `firmware/display-test-esp32c3-merged.bin` plus `test/display-test/` is a screen test (hardware SPI versus software SPI colour fills).
- `README.md` has wiring, flashing steps, settings and protocol notes.

### Build settings that matter
- **Flash mode must be DIO, 40 MHz** (`board_build.flash_mode = dio`, `f_flash = 40000000L`). The default QIO build flashed fine but never started on this board.
- The display SPI runs at 16 MHz (`tft.begin(16000000)`).
- Native USB serial: `ARDUINO_USB_MODE=1`, `ARDUINO_USB_CDC_ON_BOOT=1`, 115200 baud. An `[alive]` line prints every 5 seconds.
- Merge command used: `esptool.py --chip esp32c3 merge_bin -o firmware/booster-display-vX.Y.Z-esp32c3-MERGED-USB-0x0.bin --flash_mode dio --flash_freq 40m --flash_size 4MB 0x0 bootloader.bin 0x8000 partitions.bin 0xe000 boot_app0.bin 0x10000 firmware.bin`
- How the user flashes: https://espressif.github.io/esptool-js/ (Program section, Flash Address 0x0, then unplug and replug USB). They view the log in the Console section of the same page.

## Protocol (recovered from the APK with androguard)
- BLE service `FFF0`. Write to `FFF3` (write without response). Notifications on `FFF4`. The app requests MTU 247 and connects over LE.
- Scan: the app filters by service FFF0 and the name "Super Starter" or "JS200". The booster MAC seen earlier was `3c:ab:72:4e:7e:3d`.
- Encryption is AES-128 with key bytes `6c656167656e64fffe30313030303040` ("leagend" FF FE "010000@").
  - Each 16-byte block is encrypted separately (CBC with a zero IV per block, which equals ECB).
  - Commands are zero padded to 16 bytes.
  - Verified: `D15507` padded encrypts to `586d7b2377c6924dcd750acb29f5bf8d`.
- App start-up sequence (class `mh`, handler `T`):
  - Wait 500 ms, send `D1550101` (version). The reply is `D15501`: firmware = byte3 + byte4/10, byte5 = verified flag, byte6 = battery type.
  - If byte5 == 00, the app sends `D15502` 00 01. That's the "genuine" answer, with 01 meaning a non-Chinese UI.
  - Then, in order:
    - clock `D15509`+unix time
    - battery type `D15508`xx (also `D15525` with an SoC voltage table)
    - history `D15505` and `D1550A`
    - start count `D15504`
    - live data `D15507`
- Live reply: first `D15507FF` (acknowledgement), then `D15507` frames of 34 bytes (3 blocks). Byte layout:
  - 5 = car status: 0 normal, 1 low, 2 charging; -1 if flags & 0x40 (not connected); 3 if byte24 == 01 (engine on)
  - 6 = car %, 7–8 = car V×100
  - 9 = temperature sign (1 = negative), 10 = starter °C
  - 11 = starter status: 0 idle, 1 discharging, 2 charging
  - 12 = starter %, 13–14 = starter V×100
  - 15 = flags: 0x40 battery not connected, 0x20 low-temp protection, 0x10 over-temp, 0x04 starter on, 0x01 starter fault
  - 30–31 = starter full V×100
  - Sample capture: 12.63 V / 81 % car, 14.81 V / 98 % starter, 36 °C.
- Advertisement: manufacturer-data AD of length 0x11 or 0x12, carrying 16 encrypted bytes. Decrypted:
  - 0–5 = MAC (used to validate the packet)
  - 6–7 = car V×100
  - 8 = car %, 9 = car status
  - 11–12 = last crank voltage
  - 13 = crank state
  - This lets the display show car data without connecting.

## What the firmware does
- Active scan. Matches the booster by name, FFF0 service or valid encrypted advert data. Optional `PINNED_MAC` setting.
- Connects (timeout 10000 **ms**), subscribes to FFF4, then sends:
  - `D1550101`
  - `D15504`
  - `D15507`, repeated if data stalls
- Sends `D155020001` ("genuine") **only as a fallback**, if the booster asked and no live data arrives after 3 requests. The log says whether it was needed.
- **Never sends** clock, battery type, SoC table, history, firmware-update or start commands.
- Shows broadcast car data while not connected.
- `CONNECT_FOR_LIVE = false` gives broadcast-only mode. The phone app keeps working, but only car data is shown.
- Retries with backoff of 5 s, then 15 s, then 60 s.

## Why the old Schematik firmware failed
It called `setConnectTimeout(5)`. In NimBLE-Arduino 2.x that value is in milliseconds, so every connect attempt timed out after 5 ms. It also used a hard-coded MAC with a passive scan, and skipped the version/genuine start-up messages.

## User concerns and findings
- **Serial-number prompt:** the "Serial No" is the booster's MAC, stored in the phone app's own device list (`ge` / `Battery_Info_Table`). The app asks for it only when the booster isn't in that list: new phone, reinstall, or the device was deleted in the app. The booster can't trigger it, and the ESP32 can't change it.
- **SoC reset (2-hour relearn):** most likely caused by the settings the app writes on every connect (clock, battery type, SoC table). A newly added device starts from app defaults. This is an inference; the booster's own firmware wasn't available. This firmware sends none of those settings.
- **Single connection:** while the ESP32 is connected, the phone app can't connect.

## Next steps
1. User flashes the main firmware and tests at the car with the phone's Bluetooth off. Collect the console log (`[scan]`, `[ble]`, `[tx]`, `[rx]`, `[proto]`, `[alive]`).
2. Confirm that live data arrives, and whether the "genuine" fallback was needed.
3. Confirm the SoC and serial number are unaffected: note the app SoC before, run the display, then check the app.
4. If byte meanings look off against the app's screens, adjust `parseLive` and `decodeAdvert`.
5. Possible extras: OBD2 via a Vgate iCar Pro WiFi adapter (the user owns one, but booster data is the priority), and an enclosure.

## Phone USB flasher (done, needs a real-device test)
- `docs/index.html` is a flasher page for Chrome on Android:
  - install the latest firmware or a file from the phone over USB-C (MERGED-USB at 0x0 only; WIFI-PAGE-ONLY is refused)
  - live serial log with copy/save
  - restart board, erase flash
- Libraries are stored in `docs/vendor/`:
  - esptool-js 0.7.1 (`bundle.js`)
  - web-serial-polyfill 1.0.15 (WebUSB; used on Android because Chrome's Web Serial there only lists Bluetooth ports)
- Firmware for the page is in `docs/firmware/` with `manifest.json`, written by `booster-display/tools/release.sh`.
  - Run that script for every release (bump FW_VERSION in `src/ota.h` first). It also checks the app fits the 1.25 MB slot.
- Hosting: GitHub Pages, branch `ccr-53854221-789azq`, folder `/docs`, at https://crickplayer.github.io/FieldTimestampCam/.
  - The user has to turn Pages on in the repo settings; the session proxy can't call the Pages API.
- Tested in headless Chromium with an Android user agent:
  - modules load, the manifest loads, the WIFI file is refused, a merged file reaches the WebUSB picker
- **Not yet tested with the real board on the Fold.**
