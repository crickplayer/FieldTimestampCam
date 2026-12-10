// Booster display pod v0.2: round gauge-style enclosure for
//   1.28" GC9A01 round TFT module + ESP32-C3 Super Mini + 7 dupont wires.
// Printer: Bambu Lab P1S. First version: white PLA (fit test). For summer use
// in a parked car, PETG or ASA (PLA softens around 55-60 C).
//
// Pod axes: z = pod axis, front face at z = 0, body extends to -z, screen up = +y.
//   * Display: 7-pin header at the TOP (firmware rotates the image 180 deg).
//   * ESP32: on the rear cap, right of centre, components/buttons facing the cap,
//     pins facing forward; USB-C exits through the RIGHT side wall.
//   * Rear cap: keyed twist-lock, two button holes (BOOT plunger + RESET),
//     vents, and a dovetail SLOT (open at the bottom) for the mounts.
//   * Mounts carry the matching rail and slide up into the slot:
//       stand     - sits on the console, screen turned towards the driver
//       ballmount - 17 mm ball for car phone-holder bases
//
// part = pictures: "assembly" | "stand_view" | "rear" | "xray" | "exploded"
//        STLs (already in print orientation):
//        "shell" | "cap" | "retainer" | "button" | "stand" | "ballmount"
//        "accent_inlay" (AMS 2nd colour) | "fittest" (15-min fit check)
part = "assembly";
view_rot = [0, 0, 0];
$fn = 96;

// ------------------------------------------------------------ stand angles --
yaw    = 15;       // turn towards the driver (degrees)
tilt   = 10;       // lean back so the screen faces up towards the driver's eyes
driver = "left";   // "left" = left-hand drive (US); "right" mirrors the turn
lift   = 6;        // gap between the console and the bottom of the pod

// ------------------------------------------------------------- measure! -----
// Measured from the user's XY1.28TFT-S7P module (tape-measure photos);
// confirm with the "fittest" print before printing the shell.
glass_d   = 35.6;   // round glass diameter (standard 1.28" panel)
glass_t   = 1.8;    // glass + LCD stack thickness
pcb_d     = 37.2;   // round PCB diameter
pcb_t     = 1.6;
tab_w     = 22.5;   // width of the PCB tab with the 7-pin header
tab_top   = 27.2;   // screen centre to the tab's far edge
hdr_y     = 24.1;   // pin row position
active_d  = 32.4;   // visible display area

esp_w = 18.0;  esp_l = 22.6;  esp_t = 1.0;   // Super Mini board
pin_spacer = 2.5;   // black plastic strip on male headers
dupont_l   = 14.0;  // female dupont housing length

// ---------------------------------------------------------------- shell -----
OD = 66;  wall = 2.4;  R = OD / 2;  Ri = R - wall;
depth   = 46;
front_t = 2.4;
win_d   = 34.2;     // window at the glass: shows the whole active area, 0.7 mm lip holds the glass
cap_t   = 5.0;      // thick enough for the 3.4 mm dovetail slot
clr     = 0.25;

label      = "BATTERY MONITOR";
label_size = 3.6;   // cap height ~3.4 mm (strokes ~0.7 mm: two nozzle lines)
label_r    = 24.4;  // baseline radius on the front bezel
label_deep = 0.6;   // inlay/engraving depth (3 layers at 0.2 mm)

z_glass_front = -front_t;
z_pcb_back    = -(front_t + glass_t + pcb_t);
z_cap_inner   = -depth + cap_t;

// ESP32: long axis along x at mid height, USB end at the right side wall
// (mid height is where the round wall is furthest out, so the socket can sit
// 1.25 mm from the wall and a plug reaches it)
esp_yc   = 0;
esp_x1   = sqrt(pow(Ri, 2) - pow(esp_w / 2, 2)) - 0.9;           // USB board edge
esp_x0   = esp_x1 - esp_l;
esp_comp_z = z_cap_inner + 4.2;          // component side (faces the cap)
btn_a    = [esp_x1 - 3.0, esp_yc - 6.7]; // the two buttons beside the USB socket
btn_b    = [esp_x1 - 3.0, esp_yc + 6.7];

// twist-lock: lug angles when locked, widths (one narrow = only one way in)
lug_ang = [90, 210, 330];
lug_w   = [8, 8, 5];
lock_rot = 25;      // insert, then twist 25 degrees to lock

// dovetail slot in the cap: 12 mm at the surface, 16 mm deep inside
slot_top = 12;      // closed end (the mount's rail stops here)

C_PLA   = [0.94, 0.94, 0.92];   // white PLA (pictures)
C_PLA2  = [0.86, 0.86, 0.84];
C_TEXT  = [0.13, 0.78, 0.36];   // AMS accent colour (green)
C_ACC   = [0.95, 0.45, 0.10];

// ================================================================ helpers ====
module dovetail(len, h = 3.2, grow = 0) {
  // along y, centred; profile 12 wide at z=0 widening to 16 at z=h
  rotate([90, 0, 0]) translate([0, 0, -len / 2])
    linear_extrude(len) polygon([[-6 - grow, -0.01], [6 + grow, -0.01], [8 + grow, h + grow], [-8 - grow, h + grow]]);
}

// Liberation Sans Bold advance widths (1/2048 em) for the label letters
function adv(c) = c == "B" ? 1479 : c == "A" ? 1479 : c == "T" ? 1251 : c == "E" ? 1366 :
                  c == "R" ? 1479 : c == "Y" ? 1366 : c == "M" ? 1706 : c == "O" ? 1593 :
                  c == "N" ? 1479 : c == "I" ? 569 : 569;
function adv_mm(c) = adv(c) / 2048 * 1.39 * label_size * 1.08;
function sum_to(s, i) = i <= 0 ? 0 : adv_mm(s[i - 1]) + sum_to(s, i - 1);

// curved label along the top of the bezel, reading left to right
module label2d() {
  total = sum_to(label, len(label));
  for (i = [0:len(label) - 1]) if (label[i] != " ") {
    s_mid = sum_to(label, i) + adv_mm(label[i]) / 2;
    a = 90 + (total / 2 - s_mid) / label_r * 180 / PI;
    translate(label_r * [cos(a), sin(a)]) rotate(a - 90)
      text(label[i], size = label_size, font = "Liberation Sans:style=Bold", halign = "center");
  }
}
// Bezel accents (2nd colour): window ring, outer rim, label, gauge ticks along
// the bottom and a battery icon at the bottom centre.
module ring2d(r0, r1) { difference() { circle(r1); circle(r0); } }
module battery2d(w = 8, h = 4.2, t = 0.8) {
  difference() { square([w, h], center = true); square([w - 2 * t, h - 2 * t], center = true); }
  translate([w / 2, 0]) square([1.0, h * 0.45], center = true);           // terminal
  for (k = [0, 1]) translate([-w / 2 + t + 0.6 + k * 2.1, -(h - 2 * t - 1.0) / 2])
    square([1.5, h - 2 * t - 1.0]);                                       // two bars
}
module accent2d() {
  ring2d(win_d / 2 + front_t + 0.6, win_d / 2 + front_t + 1.8);         // window ring
  ring2d(R - 3.4, R - 2.4);                                               // outer rim
  label2d();
  for (a = [212:8:328]) if (abs(a - 270) > 14) {                          // gauge ticks
    long = (a - 212) % 16 == 0;
    rotate(a) translate([long ? 22.8 : 23.8, -0.45]) square([long ? 5.0 : 3.2, 0.9]);
  }
  translate([0, -25.4]) battery2d();
}
module label3d(extra = 0) {
  translate([0, 0, -label_deep]) linear_extrude(label_deep + extra) accent2d();
}

// ================================================================== shell ===
module shell_body() {
  hull() {
    translate([0, 0, -1.6]) cylinder(r = R, h = 0.4);
    translate([0, 0, -0.01]) cylinder(r = R - 1.2, h = 0.01);
    translate([0, 0, -depth]) cylinder(r = R, h = 1);
  }
}
module shell() {
  difference() {
    shell_body();
    translate([0, 0, -depth - 1]) cylinder(r = Ri, h = depth + 1 - front_t);
    // window with a 45 degree bevel
    translate([0, 0, -front_t - 0.01])
      cylinder(d1 = win_d, d2 = win_d + 2 * front_t + 0.02, h = front_t + 0.02);
    // engraved label
    label3d(1);
    // twist-lock groove + keyed entry slots
    translate([0, 0, -depth + 2.4]) difference() {
      cylinder(r = Ri + 1.3, h = 1.8);
      translate([0, 0, -1]) cylinder(r = Ri - 0.1, h = 4);
    }
    for (k = [0:2]) rotate(lug_ang[k] + lock_rot)
      translate([Ri - 0.2, -(lug_w[k] + 1) / 2, -depth - 1]) cube([1.5, lug_w[k] + 1, 2.4 + 1.8 + 1]);
    // USB-C opening in the right wall, lined up with the ESP32 port
    translate([R - wall - 1, esp_yc, esp_comp_z - 1.6]) rotate([0, 90, 0])
      hull() for (y = [-3.2, 3.2]) translate([0, y, 0]) cylinder(d = 4.4, h = wall + 3);
  }
  // seat ring: the glass drops in, the PCB rests on its back face
  difference() {
    translate([0, 0, -front_t - glass_t]) cylinder(r = Ri + 0.1, h = glass_t);
    translate([0, 0, -front_t - glass_t - 1]) cylinder(d = glass_d + 2 * clr, h = glass_t + 2);
    translate([-8, glass_d / 2 - 2, -front_t - glass_t - 1]) cube([16, 8, glass_t + 2]);  // ribbon fold
  }
  // 4 snap bumps hold the retainer ring behind the PCB
  for (a = [45, 135, 225, 315]) rotate(a)
    translate([Ri - 0.7, -3, z_pcb_back - 2 - 1.2]) hull() {
      cube([0.8, 6, 0.01]);
      translate([0.7, 0, 1.2]) cube([0.1, 6, 0.01]);
    }
}

// ==================================================================== cap ===
module cap() {
  difference() {
    union() {
      translate([0, 0, -depth]) cylinder(r = Ri - clr, h = cap_t);
      for (k = [0:2]) rotate(lug_ang[k])                       // twist-lock lugs
        translate([Ri - 0.6, -lug_w[k] / 2, -depth + 2.6]) cube([1.6, lug_w[k], 1.4]);
      // ESP32 cradle
      h_board = esp_comp_z - z_cap_inner;
      //   slot that catches the antenna end of the board
      translate([esp_x0 - 2.2, esp_yc - 8, z_cap_inner]) difference() {
        cube([3.4, 16, h_board + esp_t + 1.2]);
        translate([2.2 - 0.01, -1, h_board - 0.15]) cube([1.3, 18, esp_t + 0.3]);
      }
      //   pad under the USB socket
      translate([esp_x1 - 6.5, esp_yc - 4, z_cap_inner]) cube([6, 8, h_board - 3.2]);
      //   low fences along both long edges (keep it from sliding sideways)
      for (s = [-1, 1]) translate([esp_x0 + 2, esp_yc + s * (esp_w / 2 + 0.3) + (s > 0 ? 0 : -1.4), z_cap_inner])
        cube([esp_l - 9, 1.4, h_board + esp_t + 0.6]);
      // button guide tubes
      for (p = [btn_a, btn_b]) translate([p[0], p[1], z_cap_inner]) cylinder(d = 6.4, h = 1.6);
    }
    // button holes: plunger in the BOOT one, the other is RESET (toothpick)
    for (p = [btn_a, btn_b]) translate([p[0], p[1], -depth - 5]) cylinder(d = 4.0, h = 12);
    // dovetail slot, open at the bottom edge
    translate([0, (slot_top - R - 5) / 2, -depth])
      dovetail(len = slot_top + R + 5, h = 3.2, grow = 0.2);
    // vent slots above the slot
    for (i = [-2:2]) translate([i * 5, 21.5 - abs(i) * 1.2, -depth - 5]) hull() {
      translate([0, -2.6, 0]) cylinder(d = 2.2, h = 12);
      translate([0, 2.6, 0]) cylinder(d = 2.2, h = 12);
    }
  }
}

// =============================================================== retainer ===
module retainer() {
  translate([0, 0, z_pcb_back - 2]) difference() {
    cylinder(r = Ri - 0.4, h = 2);
    translate([0, 0, -1]) cylinder(d = pcb_d - 7, h = 4);
    translate([-tab_w / 2 - 1, 8, -1]) cube([tab_w + 2, 30, 4]);   // header gap
  }
}

// ================================================================= button ===
// Shaft through the cap; the inner end is a 6 mm disc that presses the button
// and stops the plunger falling out.
module button(p = btn_a) {
  top = esp_comp_z - 1.5;   // underside of the board's button
  translate([p[0], p[1], 0]) {
    translate([0, 0, -depth - 1.4]) cylinder(d = 3.6, h = top - (-depth - 1.4));
    translate([0, 0, top - 0.8]) cylinder(d = 6.0, h = 0.8);
  }
}

// ================================================================= mounts ===
// Plate + rail that slides up into the cap's slot (pod coordinates).
module rail_plate(w = 26, bottom = -30, thick = 6) {
  translate([-w / 2, bottom, -depth - thick]) cube([w, slot_top - 0.3 - bottom, thick]);
  translate([0, (slot_top - 0.3 + bottom) / 2, -depth])
    dovetail(len = slot_top - 0.3 - bottom, h = 3.2);
}

// Stand: built in car coordinates, foot on z = 0; +y = towards the windshield,
// the screen faces -y (the seats), turned by `yaw` towards the driver.
ys  = driver == "left" ? yaw : -yaw;
Hc  = lift + depth * sin(tilt) + R * cos(tilt);    // pod axis height
module podT() {
  translate([0, 0, Hc]) rotate([0, 0, -ys]) rotate([-tilt, 0, 0]) rotate([90, 0, 0]) children();
}
// rear foot must stay behind the pod's back plane
thr  = (depth + 1 + (4 - Hc) * sin(tilt)) / cos(tilt);
yr0  = (thr + 13 * sin(abs(ys))) / cos(ys);
module stand() {
  podT() rail_plate();
  hull() {
    podT() translate([-13, -30, -depth - 6]) cube([26, 20, 6]);   // lower part of the plate
    translate([-13, yr0, 0]) cube([26, 16, 4]);
  }
  // foot: rounded slab under the pod (VHB tape or anti-slip pads underneath)
  hull() for (x = [-24, 24], y = [-24, yr0 + 12]) translate([x, y, 0]) cylinder(r = 4, h = 4);
}

// 17 mm ball for phone-mount bases (vent clip, dash suction). Needs supports.
module ballmount() {
  rail_plate(w = 22, bottom = -22, thick = 6);
  translate([0, -4, -depth - 6]) mirror([0, 0, 1]) {
    cylinder(d1 = 14, d2 = 9, h = 7);
    translate([0, 0, 5]) cylinder(d = 9, h = 6);
    translate([0, 0, 7 + 7.5]) sphere(d = 17);
  }
}

// ============================================================ electronics ===
module display_module() {
  color([0.02, 0.02, 0.03]) translate([0, 0, z_glass_front - glass_t]) cylinder(d = glass_d, h = glass_t);
  color([0.10, 0.30, 0.75]) translate([0, 0, z_pcb_back]) linear_extrude(pcb_t) hull() {
    circle(d = pcb_d);
    translate([-tab_w / 2, 0]) square([tab_w, tab_top - 1]);
  }
  for (i = [0:6]) translate([(i - 3) * 2.54, hdr_y, z_pcb_back]) {
    color("black") translate([-1.27, -1.27, -pin_spacer]) cube([2.54, 2.54, pin_spacer]);
    color([0.05, 0.05, 0.05]) translate([-1.25, -1.25, -pin_spacer - dupont_l]) cube([2.5, 2.5, dupont_l]);
  }
}
// used pins, counted from the USB end: row A (G, 3V3, 4, 3), row B (6, 7, 10)
function esp_pins() = [ for (k = [1:4]) [esp_x1 - 1.6 - k * 2.54, esp_yc - 7.6],
                        for (k = [1, 2, 5]) [esp_x1 - 1.6 - k * 2.54, esp_yc + 7.6] ];
module esp32() {
  translate([esp_x0, esp_yc - esp_w / 2, esp_comp_z]) {
    color([0.05, 0.05, 0.06]) cube([esp_l, esp_w, esp_t]);
    color("silver") translate([esp_l - 6.4, esp_w / 2 - 4.5, -3.2]) cube([7.4, 9, 3.2]);    // USB-C
    color([0.15, 0.15, 0.15]) translate([5, esp_w / 2 - 5, -1.2]) cube([10, 10, 1.2]);      // chip
  }
  for (p = [btn_a, btn_b]) color("white") translate([p[0] - 1.5, p[1] - 1.5, esp_comp_z - 1.5]) cube([3, 3, 1.5]);
  for (h = esp_pins()) translate([h[0], h[1], esp_comp_z + esp_t]) {
    color("black") translate([-1.27, -1.27, 0]) cube([2.54, 2.54, pin_spacer]);
    color([0.05, 0.05, 0.05]) translate([-1.25, -1.25, pin_spacer]) cube([2.5, 2.5, dupont_l]);
  }
}
WIRE_C = [[0.45, 0.28, 0.18], "red", "blue", "purple", [0.1, 0.6, 0.4], "orange", "yellow"];
function bez(p0, p1, p2, p3, t) = pow(1 - t, 3) * p0 + 3 * pow(1 - t, 2) * t * p1 + 3 * (1 - t) * t * t * p2 + pow(t, 3) * p3;
module wires() {
  ends = esp_pins();
  for (i = [0:6]) {
    a = [(i - 3) * 2.54, hdr_y, z_pcb_back - pin_spacer - dupont_l];
    b = [ends[i][0], ends[i][1], esp_comp_z + esp_t + pin_spacer + dupont_l];
    c1 = a + [0, 0, -8];
    c2 = [-14 + i * 2.0, 12 - i * 1.5, z_cap_inner + 7];   // loop through the upper middle
    c3 = b + [0, 0, 9];
    pts = concat([for (t = [0:0.05:1]) bez(a, c1, c2, c2, t)], [for (t = [0:0.05:1]) bez(c2, c2, c3, b, t)]);
    color(WIRE_C[i]) for (k = [0:len(pts) - 2]) hull() {
      translate(pts[k]) sphere(d = 1.5, $fn = 10);
      translate(pts[k + 1]) sphere(d = 1.5, $fn = 10);
    }
  }
}

// ------------------------------------------------ picture: the screen ------
module paint(c, lift = 0) {
  color(c) translate([0, 0, z_glass_front + 0.02 + lift]) linear_extrude(0.05) children();
}
module arc2d(r0, r1, ang) {
  intersection() {
    difference() { circle(r1); circle(r0); }
    polygon(concat([[0, 0]], [for (a = [0:3:ang]) (r1 + 1) * [cos(a), sin(a)]], [[0, 0]]));
  }
}
module screen_art() {
  s = active_d / 240;
  F = "Liberation Sans:style=Bold";
  paint([0.13, 0.13, 0.14]) { rotate(125) arc2d(106 * s, 118 * s, 110); rotate(305) arc2d(106 * s, 118 * s, 110); }
  paint([0.98, 0.27, 0.23], 0.06) rotate(235 - 0.58 * 110) arc2d(106 * s, 118 * s, 0.58 * 110);
  paint([0.21, 0.78, 0.35], 0.06) rotate(305) arc2d(106 * s, 118 * s, 0.98 * 110);
  paint([0.4, 0.82, 1], 0.06) translate([-45 * s, 52 * s]) text("CAR", size = 10 * s, font = "Liberation Sans", halign = "center");
  paint([0.75, 0.35, 0.95], 0.06) translate([40 * s, 52 * s]) text("STARTER", size = 10 * s, font = "Liberation Sans", halign = "center");
  paint("white", 0.06) translate([-48 * s, 20 * s]) text("12.50", size = 22 * s, font = F, halign = "center");
  paint("white", 0.06) translate([48 * s, 20 * s]) text("14.80", size = 22 * s, font = F, halign = "center");
  paint([0.98, 0.27, 0.23], 0.06) translate([-48 * s, -18 * s]) text("58%", size = 16 * s, font = F, halign = "center");
  paint([0.21, 0.78, 0.35], 0.06) translate([48 * s, -18 * s]) text("98%", size = 16 * s, font = F, halign = "center");
  paint([0.98, 0.27, 0.23], 0.06) translate([-48 * s, -36 * s]) text("LOW BATTERY", size = 6 * s, font = "Liberation Sans", halign = "center");
  paint([0.21, 0.78, 0.35], 0.06) translate([48 * s, -36 * s]) text("IDLE", size = 6 * s, font = "Liberation Sans", halign = "center");
  paint([0.62, 0.62, 0.62], 0.06) translate([0, -66 * s]) text("109°F", size = 15 * s, font = F, halign = "center");
  paint([0.21, 0.78, 0.35], 0.06) translate([0, -84 * s]) text("● LIVE", size = 7 * s, font = "DejaVu Sans", halign = "center");
  paint([0.15, 0.15, 0.17], 0.06) translate([-0.25, -45 * s]) square([0.5, 110 * s]);
}

// ================================================================= scenes ===
module pod_assembled(cut = false) {
  module maybe_cut() {
    if (cut) difference() { children(); translate([0, -60, -80]) cube([60, 120, 90]); }
    else children();
  }
  maybe_cut() color(C_PLA) shell();
  color(C_TEXT) label3d(0.02);
  maybe_cut() color(C_PLA2) cap();
  color(C_ACC) button();
  color([0.98, 0.98, 0.96]) retainer();
  display_module();
  screen_art();
  if (cut) { esp32(); wires(); }
}

rotate(view_rot)
if (part == "assembly") {
  pod_assembled();
} else if (part == "stand_view") {
  podT() pod_assembled();
  color(C_TEXT) stand();
} else if (part == "rear") {
  podT() { color(C_PLA) shell(); color(C_PLA2) cap(); color(C_ACC) button(); }
  color(C_TEXT) stand();
} else if (part == "xray") {
  pod_assembled(cut = true);
} else if (part == "exploded") {
  translate([0, 0, 62]) { color(C_PLA) shell(); color(C_TEXT) label3d(0.02); }
  display_module(); screen_art();
  translate([0, 0, -14]) color([0.98, 0.98, 0.96]) retainer();
  translate([0, 0, -12]) { esp32(); }
  translate([0, 0, -34]) { color(C_PLA2) cap(); color(C_ACC) button(); }
}
// ---- STLs in print orientation ----
else if (part == "shell") {
  rotate([180, 0, 0]) shell();                         // face down, no supports
} else if (part == "accent_inlay") {
  rotate([180, 0, 0]) label3d(0);                      // same position as the shell
} else if (part == "cap") {
  translate([0, 0, depth]) cap();                      // outside face down
} else if (part == "retainer") {
  translate([0, 0, -(z_pcb_back - 2)]) retainer();
} else if (part == "button") {
  translate([0, 0, esp_comp_z - 1.5]) rotate([180, 0, 0])
    translate([-btn_a[0], -btn_a[1], 0]) button();     // disc down
} else if (part == "stand") {
  stand();                                             // foot down
} else if (part == "ballmount") {
  translate([0, 0, slot_top - 0.3]) rotate([-90, 0, 0]) ballmount();   // on its side, use supports
} else if (part == "fittest") {
  // front 7 mm of the shell: checks the glass seat, window and label
  rotate([180, 0, 0]) intersection() {
    shell();
    translate([0, 0, -7]) cylinder(r = R + 1, h = 8);
  }
}
