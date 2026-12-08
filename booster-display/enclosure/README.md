# Booster display pod (enclosure), concept v0.1

A round "gauge pod" for the 1.28" GC9A01 display, the ESP32-C3 Super Mini and the 7 dupont wires.
It's designed for a Bambu Lab P1S. Status: **concept, not yet printed**. Measurements still need
confirming (see below).

![concept](enclosure-concept.png)

## Layout
- **Shell:** 66 mm diameter, 46 mm deep.
  - The front plate (2.4 mm) has a bevelled window that shows the whole 32.4 mm display area.
  - The glass sits in a seat ring with a notch for the display's ribbon fold.
- **Display:** mounted with its 7-pin header at the **top**. The firmware will rotate the image 180°.
  - It is held from behind by a **retainer ring**: a C-ring that snaps past 4 bumps, leaving a gap for the header.
- **ESP32-C3 Super Mini:** sits at the **bottom** on the rear cap, in a cradle (corner pads, a slot for the antenna end, hooks at the USB end).
  - Its USB-C port lines up with an opening in the bottom wall, so the power cable exits underneath.
- **Wires:** from the display header (top) they loop down the sides to the ESP32 (bottom).
  - The route is ~70–76 mm between connector ends, which fits 6" duponts (twisted, or coiled loose).
- **Rear cap:**
  - twist-lock (3 lugs, no screws)
  - BOOT plunger button (short tap = details page, 1 s hold = Wi-Fi update)
  - RESET pinhole
  - vent slots
  - a dovetail rail for interchangeable mounts
- **Mount adapter:** slides onto the dovetail. It has a 17 mm ball, the joint used by most car phone-mount bases (vent clips, dash suction, adhesive).
  - Other adapters (flat adhesive foot, vent clip) can use the same rail.

## Printing (P1S)
- Material: **PETG or ASA**. PLA softens around 55–60 °C, and a car dash gets hotter.
- **Shell:** face-down on the plate (smooth front, no supports; the window bevel is 45°).
- **Cap:** outside face down.
- **Retainer and plunger:** flat.
- **Ball mount:** on its side.
- Settings: 0.2 mm layers, 3 walls, 15–20 % infill.

## Before printing: confirm
1. The display module's round PCB diameter, glass diameter and header-tab size (`glass_d`, `pcb_d`, `tab_w`, `tab_top`).
2. Which side of the Super Mini has the BOOT/RESET buttons relative to the header pins.
   - The concept assumes the buttons face the rear cap.
   - If the buttons are on the pin side, the plunger becomes a longer guided pin, or the firmware gets a no-button update trigger.
3. The mount style.

## Files
- `booster_pod.scad`: the parametric OpenSCAD model. Set `part=` to `shell`, `cap`, `retainer`, `button` or `ballmount` to export STLs.
  - The pictures use `part=assembly|rear|exploded|xray` with `view_rot=[90,0,0]`.
