# Booster display pod (enclosure), v0.3

A round "gauge pod": white with green AMS accents (a window ring, a rim, **BATTERY MONITOR**,
gauge ticks and a battery icon). It sits on a stand that turns it
**15° towards the driver** and tilts it **10° back**. It holds the 1.28" GC9A01 display, the ESP32-C3
Super Mini and the 7 dupont wires (knotted or loose). Designed for a Bambu Lab P1S.

![v0.3](enclosure-v0.3.png)

Status: **first print pending** (white PLA, green accents).
- Display dimensions measured from the user's XY1.28TFT-S7P module with a tape measure: glass 35.6, PCB 37.2, tab 22.5 wide reaching 27.2 from centre, pins at 24.1.
- Print `fittest` first to confirm.

## Files (`stl/`, already in print orientation, no supports unless noted)
| File | What | Notes |
|---|---|---|
| `booster-pod-fittest.stl` | front 7 mm of the shell | ~15 min. Check the glass fits the seat, the window is centred, the text reads well |
| `booster-pod-shell.stl` | main body | face down; the bed texture becomes the front finish |
| `booster-pod-cap.stl` | rear cap with ESP32 cradle, button holes, vents, mount slot | outside face down |
| `booster-pod-retainer.stl` | ring that holds the display | flat |
| `booster-pod-button.stl` | BOOT plunger | print 2 (spare) |
| `booster-pod-stand.stl` | angled console stand | foot down; VHB tape or Velcro underneath |
| `booster-pod-accent_inlay.stl` | the green accents (0.6 mm) | AMS: in Bambu Studio, right-click the shell → *Add part* → *Load*, pick this file (it lines up by itself), set it to **green**. It only uses the first 3 layers, so only a few filament swaps |
| `booster-pod-ballmount.stl` | 17 mm ball, for phone-mount bases | alternative to the stand; **needs supports** |

Settings: 0.2 mm layers, 3 walls, 15 % infill.
- **PLA** is fine for the test fit. A car parked in the sun gets hotter than 55–60 °C, so print the final version in **PETG or ASA**.
- **Without an AMS:** the accents are engraved. Go over them with a green or black paint marker.
- The stand looks best printed in green.

## Assembly
1. Drop the display glass into the shell's seat with the **pin header at the top**, then press the retainer ring in until it clicks past the 4 bumps.
2. Plug the 7 wires onto the display.
3. Rear cap:
   - Push a plunger through the hole **behind the ESP32's B (BOOT) button** from the inside, disc end inside.
   - The other hole is RESET; use a toothpick for that one.
4. ESP32 (chip, buttons and USB facing the cap):
   - Slide the antenna end into the slot.
   - Press the USB end down onto its pad. A dab of hot glue or foam tape keeps it put.
   - Plug in the wires.
5. Fit the cap. It only goes in one way. Twist ~25° until the USB-C socket lines up with the slot in the right side wall.
6. Plug in USB-C from the right side.
7. Slide the pod down onto the stand's rail, then stick the stand to the console.
8. Firmware v1.3.1 or later: **double-tap BOOT** to flip the image 180° (the display sits upside down in the pod). It's remembered.

## Changing the angle or fit (`booster_pod.scad`, OpenSCAD 2021+)
- **Angle:** `yaw` (turn, default 15), `tilt` (lean back, default 10), `driver` (`"left"`/`"right"`), `lift` (gap under the pod).
- **Display fit:** `glass_d`, `pcb_d`, `tab_w`, `tab_top`. Adjust these after the fit test.
- **Label:** `label` (the text) and `label_size`.
- **Exporting STLs:** `openscad -o x.stl -D 'part="shell"' booster_pod.scad` (and the same for `cap`, `retainer`, `button`, `stand`, `ballmount`, `text_inlay`, `fittest`).
- **Pictures:** `part="stand_view"`, `"rear"`, `"xray"`, `"assembly"`, `"exploded"`.
