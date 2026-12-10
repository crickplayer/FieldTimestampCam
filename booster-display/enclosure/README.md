# Booster display pod (enclosure), v0.4

A round "gauge pod": white with green AMS accents (a window ring, a rim, **BATTERY MONITOR**,
gauge ticks and a battery icon). It sits on a stand that turns it
**15° towards the driver** and tilts it **10° back**. It holds the 1.28" GC9A01 display, the ESP32-C3
Super Mini and the 7 dupont wires. Designed for a Bambu Lab P1S.

![v0.4](enclosure-v0.4.png)

## What changed in v0.4 (after the first white print)
| Problem with v0.3 | v0.4 fix |
|---|---|
| Nothing held the ESP32 on the cap | The board **clips in**. Its USB end slides under 2 hooks beside the socket, then the antenna end presses down past a spring latch. Push the latch back with a fingernail to release it |
| Twist-lock cap: had to twist with the wires inside and line the USB up by eye | The cap **pushes straight in**. A tongue on the cap fits the USB slot, so it only goes in one way and the USB is always lined up. **3 printed screws** hold it, in recessed holes on the back that thread into bosses inside the shell. A notch on the rim (upper left) helps lift the cap off |
| The display only sat on a ring around the glass | The pocket is shaped like the **whole module**: glass, round board and the pin tab. It can't slide or turn, and the retainer ring now also presses on the sides of the tab |
| USB plug might not reach the socket through the wall | The slot is 13 × 7.4 mm, so the plug's grip goes into the wall |
| Button holes were in the wrong place | Re-measured from photos of the board: BOOT and RST sit side by side just past the USB socket. The holes moved there and are marked **B** and **R** on the outside. The plunger is thinner |
| 6–8 in wires are hard to stuff in | Use **10 cm (4 in) female-female jumpers**. Only about 3 cm is needed between the two headers, so 10 cm leaves a loose loop. 20 cm (8 in) wires only fit folded in a zig-zag |

**Reprint:** shell, cap, retainer, 2 plungers and 6 screws (`booster-pod-v0.4-reprint.3mf`, one plate). The stand from the first print still fits; the old plungers don't.

## Files
| File | What | Notes |
|---|---|---|
| `booster-pod-v0.4-reprint.3mf` | shell + green inlay, cap, retainer, 2 plungers, 6 screws | **use this one now** |
| `booster-pod-all-parts.3mf` | everything on one plate (shell + inlay, cap, retainer, 2 buttons, stand, 6 screws) |
| `stl/booster-pod-screw.stl` | printed cap screw | head down | for a fresh build |
| `booster-pod-fittest.3mf` | front 8 mm of the shell | ~15 min. Check the display drops into the pocket |
| `stl/booster-pod-shell.stl` | main body | face down |
| `stl/booster-pod-cap.stl` | rear cap with the ESP32 clip, 3 screw holes, USB tongue, button holes, vents, mount slot | outside face down, no supports |
| `stl/booster-pod-retainer.stl` | ring that clamps the display | flat |
| `stl/booster-pod-button.stl` | BOOT plunger | print 2 (spare) |
| `stl/booster-pod-stand.stl` | angled console stand (`-console-30deg` = steeper) | foot down; VHB tape or Velcro underneath |
| `stl/booster-pod-accent_inlay.stl` | the green accents (0.6 mm) | part of the shell object in the 3MFs |
| `stl/booster-pod-ballmount.stl` | 17 mm ball, for phone-mount bases | alternative to the stand; **needs supports** |

**Screws (printed, no hardware needed):** 6 are on the plates, 3 used plus 3 spares.
- They use a coarse round thread: 5.6 mm across, 2 mm pitch. A real M3 thread (0.5 mm pitch) is too fine for a 0.4 mm nozzle.
- The matching thread is modelled inside the shell's 3 bosses, with 0.35 mm clearance.
- Turn them clockwise with a flat screwdriver or a coin in the slot. Stop when snug; PLA threads strip if forced.
- For stronger screws, select them in Bambu Studio and set 4 walls / 100 % infill for those objects. If one is stiff, run it in and out once to clean the thread.

Settings: 0.2 mm layers, 3 walls, 15 % infill, no supports (except the ball mount).
- **PLA** is fine for the test fit. A car parked in the sun gets hotter than 55–60 °C, so print the final version in **PETG or ASA**.
- **Bambu Studio colours:** the shell object has 2 parts. Select the part named "…GREEN" (or "_2") and press **2** (or right-click → Change Filament) to put it on the green slot.

## Assembly
1. **Display:**
   - Hold the shell with its open back towards you.
   - Lower the display in, **glass first**, with the **pin tab at the top** in the rectangular part of the pocket.
   - It drops flat into the pocket. Press the retainer ring on (its gap goes over the pins) until it clicks past the 4 bumps.
2. **ESP32 on the cap** (chip, buttons and USB socket face the cap; the pins point up):
   - Tilt the board and slide the **USB end** under the 2 hooks next to the tongue. The socket rests on the small pad.
   - Press the other end (antenna end) down until the spring latch clicks over it.
   - **First** push a plunger into the hole marked **B** (BOOT) from the inside, disc end inside, flat side of the disc towards the USB tongue. The **R** hole is RESET (toothpick).
3. **Wires:** plug all 7 in (same colours as before). Let the loop sit in the upper half, away from the USB side.
4. **Close it:** line up the cap's tongue with the USB slot, push the cap straight in, and turn in the 3 printed screws until they're snug.
5. Plug in USB-C from the right side. Slide the pod down onto the stand's rail and stick the stand to the console.
6. Firmware v1.3.1 or later: **double-tap BOOT** to flip the image 180° (the display sits upside down in the pod). It's remembered.

If the ESP32 clip is too tight or loose (Super Mini boards vary by a few tenths of a mm), the clip position comes from `esp_l`/`esp_w` in the `.scad` file.

## Changing the angle or fit (`booster_pod.scad`, OpenSCAD 2021+)
- **Angle:** `yaw` (turn, default 15), `tilt` (lean back, default 10), `driver` (`"left"`/`"right"`), `lift` (gap under the pod).
- **Display fit:** `glass_d`, `pcb_d`, `tab_w`, `tab_top`. Adjust these after the fit test. ESP32 size: `esp_l`, `esp_w`.
- **Label:** `label` (the text) and `label_size`.
- **Exporting STLs:** `openscad -o x.stl -D 'part="shell"' booster_pod.scad` (and the same for `cap`, `retainer`, `button`, `stand`, `ballmount`, `accent_inlay`, `fittest`).
- **Pictures:** `part="stand_view"`, `"rear"`, `"xray"`, `"assembly"`, `"exploded"`.
