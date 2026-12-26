# Watch the car battery from anywhere with Home Assistant (firmware v1.4.0)

The display board joins your home Wi-Fi and sends its readings to the same MQTT broker that
Home Assistant already uses (the one your Amazon air-quality monitor talks to). Home Assistant
then creates a **Booster Monitor** device by itself, with these entities:

| Entity | What it shows |
|---|---|
| Car battery voltage / Car battery (%) | from the live link, or the jump starter's broadcast |
| Car battery status | Normal, Low battery, Charging, Engine on, No battery |
| Car battery low | on/off, handy for alerts |
| Starter voltage / Starter battery (%) / Starter status | jump starter's own pack |
| Starter temperature | °F |
| Engine running | on/off |
| Last crank voltage | how low the battery dipped on the last start |
| Engine starts | the jump starter's start counter |
| Booster link, Car data age, Booster signal, Wi-Fi signal | diagnostics |

The board sends the readings every 30 seconds, and straight away when something important changes.
- **Unplugged or crashed board:** within about a minute every entity turns **unavailable**.
- **Jump starter out of range for more than 15 minutes:** the readings turn **unknown**.

Both situations can trigger an alert.

---

## 1. Put v1.4.0 on the board (before you leave)
1. Hold **BOOT** for 1 second. The screen shows `UPDATE MODE`, a Wi-Fi name `Booster-XXXX` and a password.
2. On your phone, join that Wi-Fi (turn mobile data off if the phone keeps dropping it), then open **http://192.168.4.1**.
3. Upload **`booster-display-v1.4.0-esp32c3-WIFI-PAGE-ONLY.bin`**. Never use the MERGED file on this page; it's for USB only.
4. The board reboots and shows `v1.4.0` on the splash screen.

(Over USB instead: the phone flasher page, **Install latest**. It uses the MERGED file at 0x0.)

## 2. Find your MQTT broker details (on the Home Assistant laptop)
1. In Home Assistant: **Settings → Devices & services → MQTT**.
2. Open the MQTT settings: the **⋮** menu, then **Reconfigure** (on older versions, **Configure → Re-configure MQTT**).
3. Note the **Broker**, the **Port** (normally 1883) and the **Username**.
   - If the broker says **`core-mosquitto`** or `localhost`, the board can't use that name. Use Home Assistant's **IP address** instead.
   - To find it, look at the address in the browser, e.g. `http://192.168.1.20:8123` → `192.168.1.20`. It's also under **Settings → System → Network**.
4. Login for the board:
   - **Simplest:** reuse the same MQTT username and password the air-quality monitor uses.
   - **Cleaner:** if the broker is the Mosquitto add-on, it accepts any Home Assistant user. Make one called `booster`:
     1. Turn on **Advanced mode** in your user profile.
     2. Go to **Settings → People → Users → Add user**.
     3. Give it a password.

Keep the password out of GitHub. It only goes into the board's settings page.

## 3. Give the board your Wi-Fi and broker details (phone, next to the board)
1. Hold **BOOT** 1 s → join `Booster-XXXX` → open **http://192.168.4.1**.
2. Tap **Home Wi-Fi & Home Assistant settings**.
3. Fill in:
   - **Home Wi-Fi name and password.** It must be a **2.4 GHz** network; the ESP32 can't see 5 GHz.
   - **MQTT broker:** Home Assistant's IP address. `homeassistant.local` also works on most networks, but the IP is more reliable.
   - **Port** (1883), **MQTT username**, **MQTT password**.
4. Tap **Save and restart**.

The settings are kept in the board's flash. They survive power cuts and Wi-Fi firmware updates, but **Erase** in the phone flasher wipes them.

## 4. Check it works
- **On the board:** tap BOOT once for the details page. The last row, **Home Asst**, should say **connected** (green), and the bottom line of the gauges page ends in **HA**.
- **In Home Assistant:** **Settings → Devices & services → MQTT → devices → Booster Monitor**. Press **Add to dashboard** to get a card with everything.

If the Home Asst row shows something else:

| Row says | Meaning / fix |
|---|---|
| `not set up` | Step 3 wasn't saved |
| `no Wi-Fi` | Wrong Wi-Fi name or password, a 5 GHz-only network, or the router is too far away (the Super Mini's Wi-Fi is weak; keep it within a room or two of the router) |
| `broker not found` | The broker address is wrong: use the IP address, not `core-mosquitto` |
| `bad MQTT login` | MQTT username or password is wrong |
| `no broker` | Nothing answered on that address and port: check the port (1883) and that the Mosquitto add-on is running |
| `connected` but no device in HA | In the MQTT integration options, **Enable discovery** must be on, with prefix `homeassistant` (both are the defaults) |

## 5. Alerts on your phone while you travel
You need the **Home Assistant app** on your phone, logged in to your Home Assistant. Its notify action is
called `notify.mobile_app_<your phone>`; find yours under **Developer tools → Actions** by typing `notify.`.

Create these under **Settings → Automations & scenes → Create automation → ⋮ → Edit in YAML**.
Replace `notify.mobile_app_YOUR_PHONE`.
- The entity IDs below are what Home Assistant normally generates for a device named "Booster Monitor".
- If yours differ, pick the right entities in the visual editor instead.

**Car battery getting low** (12.2 V ≈ 50 % for a resting 12 V battery; the 30-minute wait ignores short dips):
```yaml
alias: Car battery low
triggers:
  - trigger: numeric_state
    entity_id: sensor.booster_monitor_car_battery_voltage
    below: 12.2
    for: "00:30:00"
conditions:
  - condition: state
    entity_id: binary_sensor.booster_monitor_engine_running
    state: "off"
actions:
  - action: notify.mobile_app_YOUR_PHONE
    data:
      title: Car battery low
      message: >-
        {{ states('sensor.booster_monitor_car_battery_voltage') }} V,
        {{ states('sensor.booster_monitor_car_battery') }} %
mode: single
```

**Monitor offline** (board unplugged, crashed or off Wi-Fi):
```yaml
alias: Booster monitor offline
triggers:
  - trigger: state
    entity_id: sensor.booster_monitor_booster_link
    to: unavailable
    for: "00:15:00"
actions:
  - action: notify.mobile_app_YOUR_PHONE
    data:
      title: Booster monitor offline
      message: The battery display hasn't reported for 15 minutes.
mode: single
```

**No signal from the jump starter** (board is fine, but can't hear the car):
```yaml
alias: Jump starter out of range
triggers:
  - trigger: state
    entity_id: sensor.booster_monitor_car_battery_voltage
    to: unknown
    for: "00:15:00"
actions:
  - action: notify.mobile_app_YOUR_PHONE
    data:
      title: No data from the car
      message: The display can't hear the jump starter over Bluetooth.
mode: single
```

**Daily report at 9 am** (optional, so you know it's alive):
```yaml
alias: Car battery daily report
triggers:
  - trigger: time
    at: "09:00:00"
actions:
  - action: notify.mobile_app_YOUR_PHONE
    data:
      title: Car battery
      message: >-
        {{ states('sensor.booster_monitor_car_battery_voltage') }} V
        ({{ states('sensor.booster_monitor_car_battery_status') }}),
        starter {{ states('sensor.booster_monitor_starter_battery') }} %
mode: single
```

## 6. Seeing the dashboard away from home
- **Push alerts:** these generally reach your phone through the Home Assistant app's push service, even away from home.
- **Opening the dashboard remotely:** Home Assistant needs remote access, either:
  - **Home Assistant Cloud** (Nabu Casa, about $6.50/month): **Settings → Home Assistant Cloud**, sign in, turn on Remote control. The phone app then works anywhere.
  - **A free option**, such as the Tailscale add-on.
- **Test before you leave:** turn off Wi-Fi on the phone and open the app over mobile data.

## Good to know
- Wi-Fi and Bluetooth share one radio on the ESP32-C3.
  - With Wi-Fi on, the board scans for the jump starter less of the time (30 % instead of 80 %).
  - If the starter link drops more often than before, the drop reason still shows on the gauges page.
- Update mode works as before. Entering it disconnects from Home Assistant, so the entities go unavailable until the board restarts.
- **Turn the link off:** use the button on the settings page.
- **Topics** (for MQTT Explorer and similar):
  - `booster/booster_xxxx/state`: JSON with every reading, retained.
  - `booster/booster_xxxx/status`: `online` / `offline`.
  - Discovery: under `homeassistant/`.
