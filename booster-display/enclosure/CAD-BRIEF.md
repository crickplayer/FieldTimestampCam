# Design brief: round "Battery Monitor" display pod

Paste this whole document into a text-to-CAD tool. All sizes are in millimetres.
Sizes marked **(measured)** come from the real parts, using a tape measure and photos
(about ±0.5 mm). Sizes marked **(design)** are choices from the current version, which
has already been printed once. Change those if you like.

---

## 1. What it is

A small round enclosure, like a car gauge, for a 1.28" round colour display and a tiny
ESP32 board. It shows car-battery and jump-starter data. It sits on the centre console of
a 2025 Mazda CX-50 (left-hand drive, US), angled towards the driver.

- **Printer:** Bambu Lab P1S (256 × 256 × 256 mm bed), 0.4 mm nozzle, 0.2 mm layers.
- **Colours:** white PLA body, with green accents from the AMS (second filament).
  - The first prints are PLA.
  - The final version will be PETG or ASA, because a parked car gets hotter than PLA can take (about 55 °C).

---

## 2. Parts that go inside

### 2a. Round display module (GC9A01, 240 × 240, sold as "XY1.28TFT-S7P")
| Item | Size |
|---|---|
| Round glass diameter | **35.6** (measured) |
| Visible (active) area diameter | 32.4 (datasheet) |
| Glass + LCD thickness | 1.8 (estimate) |
| Round circuit board (PCB) diameter | **37.2** (measured) |
| PCB thickness | 1.6 (standard) |
| Pin tab: a rectangular tab on one side of the round PCB | **22.5 wide**; its far edge is **27.2 from the screen centre** (measured) |
| Header: 7 pins in one row, 2.54 pitch, on the tab | row centre **24.1 from the screen centre** (measured); the row spans 17.8 |
| Header plastic strip (on the back of the PCB) | 2.5 tall |
| Female jumper plugs on the pins | each plug is 2.5 × 2.5 × 14 long; they stick straight out of the back |
| Glass position | the glass sits on the front face of the PCB, centred on the round part |
| Ribbon cable | a thin flex folds around the PCB edge on the tab side; leave a notch about 16 wide there |

Total depth behind the glass front, with the plugs fitted: about 1.8 + 1.6 + 2.5 + 14 ≈ **20 mm** (plus room for the wires to bend).

### 2b. ESP32-C3 "Super Mini" board
| Item | Size |
|---|---|
| Board | **22.6 long × 18.0 wide × 1.0 thick** (measured) |
| Front face ("component side") | chip, USB-C socket, two buttons, LED |
| Back face | the header pins come out of this side |
| USB-C socket | 9.2 wide × 3.2 tall, centred across the board width. It reaches **6.5 in** from one short edge and **sticks out 1.8** past that edge (measured) |
| Buttons BOOT and RST | side by side, each about 4 × 3.8 × 1.5 tall. Centres are **8.5 from the USB edge** and **2.4 either side of the centreline**, 4.8 apart (measured). BOOT is on the "5…21" pin-row side |
| Header pins | 2 rows of 8, 2.54 pitch, rows **15.24 apart** (7.62 from the centreline), running the length of the board. Plastic strip 2.5 tall, then about 6 of pin |
| Pin labels | 5V-side row from the USB end: 5V, G, 3.3, 4, 3, 2, 1, 0. Other row from the USB end: 5, 6, 7, 8, 9, 10, 20, 21 |
| Pins actually used | G, 3.3, 4, 3 (5V-side row) and 6, 7, 10 (other row) |
| Free edge space for clips | the short end opposite the USB has about 1.9 clear on the pin side. At the USB end, the strip between the pin rows is clear (within ±6 of the centreline) |

### 2c. Wires
- 7 female-to-female jumper wires, about **20 cm (8 in)** long (measured).
- The two headers are only about 3 cm apart. Leave room for a loose loop, or plan on 10 cm jumpers.

### 2d. Power
- A USB-C cable plugs into the ESP32 from outside.
- The plug's rubber grip is about 12 × 6.5. Make the wall opening big enough for the grip to go into the wall: **13 × 7.4**.

---

## 3. What the enclosure must do (requirements)

1. **Hold the display firmly.**
   - Use a pocket shaped like the whole module (glass circle + round PCB + rectangular tab), so it can't slide or turn.
   - A ring or plate behind the PCB clamps it.
   - The pin tab points **up**. The firmware flips the image.
2. **Window:** 34.2 diameter. It shows the whole visible area, and a 0.7 mm lip holds the glass. Bevel it 45° outward on the front face.
3. **Hold the ESP32 firmly.**
   - Use a clip or cradle on the back cover. On the first print the board just rattled around.
   - Fit it with the component side towards the back cover, pins pointing forward into the pod.
4. **USB-C opening** in the side wall, lined up with the socket.
   - The plug must fully seat: the socket face ends up about 1–2 mm inside the wall.
   - The back cover should be keyed so the USB always lines up. The first design's twist-lock made lining it up hard.
5. **BOOT button reachable from outside** (needed for Wi-Fi updates and a double-tap setting).
   - A small plunger through a hole in the back cover, under the BOOT button.
   - A second hole for RESET (pressed with a toothpick).
   - Mark them "B" and "R".
6. **Back cover held by screws.**
   - If the screws are printed, don't use M3: a 0.5 mm pitch can't be printed. Use a coarse round thread, about 5.6 mm across with a 2 mm pitch, with the matching thread modelled into posts in the shell. Give it 0.35 mm radial clearance.
   - Put 6 screws on the plate (3 plus spares).
7. **Room for 7 wires** to loop between the display (top) and the ESP32 (right side, middle height), without crossing the USB opening.
8. **Vents** in the back cover. The car gets hot.
9. **Mount:** a dovetail slot on the back cover, so the pod slides onto a separate stand (and alternatively a 17 mm ball mount for phone holders).
10. **Stand** for the console:
    - Turns the screen **15° towards the driver** (driver is on the LEFT), tilts it **10° back**, with a 6 mm gap underneath.
    - Flat foot for VHB tape or Velcro.
    - A steeper 30° tilt version is a nice extra.
11. **Looks:** round "gauge" pod, white, with green accents inlaid 0.6 mm into the front face so they print in the first 3 layers:
    - a ring around the window;
    - a thin ring near the outer rim;
    - **"BATTERY MONITOR"** curved along the top of the bezel (bold sans, about 3.4 tall);
    - gauge tick marks along the bottom;
    - a small battery icon at the bottom centre.

---

## 4. Current design (v0.4), for reference
| Item | Value |
|---|---|
| Pod outer diameter / depth | **66 / 46** |
| Wall / front face thickness | 2.4 / 2.4 |
| Front edge | rounded or chamfered about 1.2 |
| Display pocket | glass circle 36.1, plus PCB outline grown by 0.25, depth 1.8 + 1.6. The back of the PCB is 5.8 behind the front face |
| Retainer ring | 2 thick, outer 60.4, inner 30.2, with a 20 wide gap for the header. It clicks past 4 small bumps on the wall |
| Back cover | 5 thick, 0.25 clearance to the wall |
| Back cover features | a tongue that fills the bottom of the USB slot; ESP32 clip; 2 button holes (3.4) with 1 mm guide rings; 5 vent slots (2.2 × 7.4) in the upper half; dovetail slot open at the bottom, 12 → 16 wide, 3.4 deep, ending 12 above the centre |
| ESP32 position | long axis horizontal, centred on the horizontal midline. USB edge 27.95 from the pod centre, so the socket is near the right wall. Board 4.2 above the back cover's inner face (the USB socket rests on a 1 mm pad) |
| ESP32 clip | 2 fixed hooks either side of the USB socket, 1.0 × 1.4 posts with a 0.9 lip over the board edge. Spring beam latch at the other end: a 1.2 thick beam on one post, lip with lead-in ramp. Low side fences flush with the board |
| USB slot | 13 wide × 7.4 tall, rounded corners, open at the back rim. Centre 38.4 behind the front face |
| Screws | 3 at 45°, 180°, 315° (0° = USB side) on a 25 radius. Posts 10 diameter × 10 long, with 45° supports to the wall. Head 8.4 × 2.6 with a slot, shank 9, counterbore 9.2 × 2.8 |
| Plunger | 3.0 shaft, 4.4 disc flattened on the USB side (it must not press RST or hit the socket). Holes 3.4 |
| Clearances used | 0.25 for sliding and press fits, 0.35 for printed threads, 0.15 around the ESP32 board |

## 5. Printing rules
- Print the shell face down: no supports, and the inlay ends up in the first layers.
- Print the back cover outside face down, the screws head down and the stand foot down.
- No overhangs steeper than 45° without a chamfer. Minimum wall 1.2 (3 nozzle lines).
- Put all parts on one 256 × 256 plate if possible.
- Bambu Studio names parts in a 3MF; give the green inlay its own part so it can be set to filament 2.

## 6. Lessons from the first two prints
- A twist-lock back cover is a pain with wires inside, and the USB never lined up. Use a keyed cover that goes straight in, held with screws.
- A ring that only fits around the glass doesn't hold the display. The pocket has to follow the PCB and the tab too.
- The ESP32 needs a positive clip, not just walls to rest against.
- Check that the button holes match the real board (the buttons sit past the USB socket, not beside it).
- 20 cm wires are hard to stuff into a 66 mm pod. Leave space, or plan on 10 cm wires.
