# Super Starter battery display (ESP32-C3 Super Mini + 1.28" round GC9A01)

Shows the live readings of a Leagend **JS300 / JS200 "Super Starter"** jump-start
module on a small round screen:

* **Left:** car battery voltage, percent, status (Normal / Low / Charging / Engine on /
  Not connected) and a percent gauge.
* **Right:** starter pack voltage, percent, status (Idle / Charging / Discharging,
  plus over-temperature, too-cold and fault warnings) and a gauge.
* **Bottom:** starter temperature and link state (`LIVE`, `BROADCAST`, `Searching...`).

The firmware is **read-only**. It never sends boost/start, firmware-update, clock,
battery-type or history commands.

**Remote monitoring (v1.4.0):** the board can join the home Wi-Fi and send every reading
to Home Assistant over MQTT. A "Booster Monitor" device appears by itself, with alerts
possible on your phone. Setup: [HOME-ASSISTANT.md](HOME-ASSISTANT.md).

## Screens
* **Gauges** (default):
  * car on the left, starter on the right
  * gauge ring, percent and status pill all take the status colour: green normal, red low/fault, orange warning, cyan charging/engine on, grey old or unavailable
  * starter temperature in °F
  * link state (LIVE / BROADCAST / SEARCHING) with the last error underneath
  * firmware version and app slot at the bottom
* **Details**: tap **BOOT** briefly to open it; it returns to the gauges after 30 s. It shows:
  * car and starter volts/percent
  * starter temperature in °F and °C
  * engine off, or an alternator check (OK / LOW / HIGH) while the engine runs
  * booster start count
  * last cranking voltage
  * booster firmware and Bluetooth signal
* Holding **BOOT** for 1 s still opens Wi-Fi update mode.

Layout changes can be checked on a computer: `tools/ui-preview` builds the real `src/ui.cpp`
against the graphics library and writes PNGs of sample screens (see the comment in `preview.cpp`).

## Wiring (same as the Schematik build)

| Screen pin | ESP32-C3 Super Mini |
|---|---|
| VCC | 3V3 |
| GND | GND |
| SCL / SCK | GPIO 4 |
| SDA / MOSI | GPIO 6 |
| CS | GPIO 7 |
| DC | GPIO 3 |
| RST / RES | GPIO 10 |

The BOOT button (GPIO 9) enters Wi-Fi update mode, so leave GPIO 9 unconnected.
| BL / BLK (if present) | 3V3 |

Power the Super Mini from a 5 V USB car adapter on its USB-C port.

## Flashing

Release files are in `firmware/`. **Each file goes to one place only:**

| File | Where it goes |
|---|---|
| `booster-display-vX.Y.Z-esp32c3-MERGED-USB-0x0.bin` | USB only: esptool-js at address **0x0** |
| `booster-display-vX.Y.Z-esp32c3-WIFI-PAGE-ONLY.bin` | Wi-Fi only: the upload page at **192.168.4.1**. **Never** flash at 0x0. |

### From the phone over USB-C (no laptop)
Open the flasher page in **Chrome on the phone**: <https://crickplayer.github.io/FieldTimestampCam/>
(GitHub Pages, served from `docs/` in this repo). Plug the board in with a USB-C data cable, then:
* **Install latest over USB** downloads the newest MERGED-USB file and flashes it at 0x0.
* **Install a file from this phone** flashes a MERGED-USB file you downloaded. It refuses WIFI-PAGE-ONLY files.
* **Live log** shows the board's serial output. **Copy log** or **Save log** to share it.
* **Recovery → Erase the whole flash** if the board won't start after a wrong file.

Chrome's own serial-port feature on Android only lists Bluetooth ports, so the page uses Google's
web-serial-polyfill (WebUSB) on Android. It's stored with the page in `docs/vendor/`, together with esptool-js 0.7.1.

### Over Wi-Fi (normal way, from v1.2.0 on)
1. Hold **BOOT** on the board for 1 second. The screen shows **UPDATE MODE**, a Wi-Fi name
   `Booster-XXXX` and an 8-digit password.
2. On the phone, join that Wi-Fi network with that password.
3. Open **http://192.168.4.1**, choose the `WIFI-PAGE-ONLY.bin` file and tap **Upload and install**.
4. The board installs it into the other app slot and reboots. The bottom of the screen shows
   the new version and slot (for example `v1.2.0 app1`).
5. Leave it running for **more than 20 seconds**. Only then does the new firmware mark itself good.
   If it crashes before that, the board goes back to the previous firmware by itself.

To leave update mode without updating, hold BOOT for 1 second again, or wait 10 minutes.
The page refuses the MERGED-USB file.

### Over USB (first install, or recovery)
1. Open <https://espressif.github.io/esptool-js/> in Chrome or Edge. Connect with a **data** USB-C cable.
   If the board isn't found, hold **BOOT**, tap **RESET**, then release **BOOT**.
2. Set Flash Address **0x0** and select the `MERGED-USB-0x0.bin` file. Click **Program**.
3. Unplug and replug USB.

If the screen goes black after a wrong file at 0x0: click **Erase Flash**, then flash the MERGED-USB file at 0x0.

### PlatformIO (VS Code)
Open this folder and click **Upload**. Keep `platformio.ini` as it is (DIO flash, default two-slot partitions).

## First run
1. Close the Super Starter phone app, or turn the phone's Bluetooth off.
   The booster accepts only one Bluetooth connection at a time.
2. Power the ESP32 near the car. Status goes `Searching...` → `Connecting...` →
   `Handshake...` → `LIVE`.
3. While it is still connecting, the car-battery side may already show values with
   `BROADCAST`. Those come from the booster's advertisements, before any connection.

The serial monitor shows every step (`[scan]`, `[ble]`, `[tx]`, `[rx]`, `[proto]`).
If something fails, those lines tell you where.

## Settings (top of `src/main.cpp`)
* `PINNED_MAC`: lock onto one booster, e.g. `"3c:ab:72:4e:7e:3d"`.
* `CONNECT_FOR_LIVE = false`: broadcast-only mode. The ESP32 never connects, so the
  phone app keeps working, but only car-battery data is shown.
* `SEND_GENUINE_REPLY`: the app always answers the booster's "genuine?" flag with
  `D155020001`. This firmware first tries without it, and sends it only if the booster
  won't stream live data otherwise. Set to `false` to never send it.

## Will it reset the serial number or the car-battery SoC?
* The "enter serial No" screen is part of the **phone app**. The "serial No" is the
  booster's Bluetooth MAC address, stored in the app's own device list. The app asks
  for it only when the booster isn't in that list (new phone, reinstall, cleared app
  data, or the device was deleted in the app). The ESP32 can't change that list.
* On every connection the app also writes **settings** to the booster: the clock
  (`D15509`), the battery type (`D15508`), and for custom types the SoC voltage table
  (`D15508`/`D15525`). A freshly added device starts from the app's default settings,
  so these writes are the most likely cause of the SoC reset and the 2-hour
  relearn. This is an inference from the app code; the booster firmware itself was
  not available to check.
* This firmware sends **none** of those setting commands. It only reads: version
  `D1550101`, start count `D15504`, live data `D15507`, plus the fallback reply above.

## Protocol notes (recovered from the Android app `com.dc.js200`)
* Service `FFF0`. Write to `FFF3` (write without response). Notifications on `FFF4`.
  The app requests MTU 247.
* AES-128. Key = `"leagend"` + `FF FE` + `"010000@"`. Each 16-byte block is
  encrypted on its own (CBC with zero IV per block). Commands are zero padded to 16 bytes.
* Connect sequence used by the app (this firmware sends only the read-only parts): `D1550101` (version) → if reply byte 5 is `00`,
  send `D155020001` ("genuine", non-Chinese UI) → `D15509<time>` → `D15508<battery type>`
  → history `D15505…`/`D1550A…` → `D15504` (start count) → `D15507` (live data).
  This firmware sends only `D1550101`, `D155020001`, `D15504` and `D15507`.
* Live frame `D1 55 07` (34 bytes, 3 blocks). Byte numbers:
  `5` car status, `6` car %, `7-8` car V×100, `9` temp sign (1 = negative), `10` temp °C,
  `11` starter status, `12` starter %, `13-14` starter V×100, `15` flags
  (`0x40` battery not connected, `0x20` low-temp protection, `0x10` over-temp,
  `0x04` starter on, `0x01` starter fault), `24` = `01` means engine on,
  `30-31` starter full V×100.
* Advertisement: manufacturer data AD (length `0x11`/`0x12`). The 16 bytes decrypt to
  `0-5` MAC, `6-7` car V×100 (used by the app's add-device screen), `8` car %,
  `9` car status, `11-12` last crank voltage ×100, `13` crank state.
