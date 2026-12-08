// Booster display pod: round gauge-style enclosure for
//   1.28" GC9A01 round TFT module + ESP32-C3 Super Mini + 7 dupont wires.
// Printer: Bambu Lab P1S. Material: PETG or ASA (car interiors exceed PLA's ~55 C).
//
// Axis: z = pod axis, front face at z = 0, body extends to -z. Screen "up" = +y.
// The display is mounted with its pin header at the TOP (firmware uses
// rotation 2 for that), and the ESP32 sits at the BOTTOM with its USB-C port
// facing down through the shell wall, so the two connector stacks don't collide.
//
// part = "assembly" | "exploded" | "xray" | "rear"         (pictures)
//        "shell" | "cap" | "retainer" | "button" | "ballmount"  (STL export)
part = "assembly";
view_rot = [0, 0, 0];   // pictures use [90, 0, 0]: face towards the camera, header up
$fn = 96;

// ---------------------------------------------------------------- measure! --
// Defaults are typical for the blue "1.28 TFT VER1.0" module and the Super Mini.
// Measure your parts with calipers and adjust before printing.
glass_d   = 37.8;   // round glass diameter
glass_t   = 1.8;    // glass + LCD stack thickness
pcb_d     = 39.8;   // round PCB diameter
pcb_t     = 1.6;
tab_w     = 30.0;   // width of the PCB tab that carries the 7-pin header
tab_top   = 25.0;   // from screen centre to the tab's far edge
hdr_y     = 22.6;   // pin row position (from screen centre)
active_d  = 32.4;   // visible display area

esp_w = 18.0;  esp_l = 22.6;  esp_t = 1.0;    // Super Mini board
pin_spacer = 2.5;   // black plastic strip on male headers
dupont_l   = 14.0;  // female dupont housing length

// ------------------------------------------------------------------ shell ----
OD = 66;  wall = 2.4;  R = OD / 2;  Ri = R - wall;
depth   = 46;         // overall shell length
front_t = 2.4;        // front plate
win_d   = 34.6;       // window at the glass (shows the whole active area)
cap_t   = 3.0;
clr     = 0.25;       // fit clearance

z_glass_front = -front_t;
z_pcb_back    = -(front_t + glass_t + pcb_t);
z_cap_inner   = -depth + cap_t;
esp_comp_z    = z_cap_inner + 4.0;     // ESP32 component side (faces the cap)
esp_y0        = -(Ri - 2.6);           // ESP32 USB edge
boot_xy       = [ 5.2, esp_y0 + 3.6];  // BOOT button (near the USB end)
rst_xy        = [-5.2, esp_y0 + 3.6];  // RESET button

C_SHELL = [0.42, 0.44, 0.48];   // picture colours (print in black PETG/ASA)
C_CAP   = [0.52, 0.54, 0.58];
C_ACC   = [0.95, 0.45, 0.10];

// ================================================================ parts =====
module shell() {
  difference() {
    union() {
      // body with rounded front edge
      hull() {
        translate([0, 0, -1.6]) cylinder(r = R, h = 1.6 - 1.2);
        translate([0, 0, -0.01]) cylinder(r = R - 1.2, h = 0.01);
        translate([0, 0, -depth]) cylinder(r = R, h = 1);
      }
    }
    // cavity
    translate([0, 0, -depth - 1]) cylinder(r = Ri, h = depth + 1 - front_t);
    // window with a 45 degree bevel
    translate([0, 0, -front_t - 0.01])
      cylinder(d1 = win_d, d2 = win_d + 2 * front_t + 0.02, h = front_t + 0.02);
    // twist-lock groove + 3 entry slots for the rear cap
    translate([0, 0, -depth + 1.4]) difference() {
      cylinder(r = Ri + 1.3, h = 1.8);
      translate([0, 0, -1]) cylinder(r = Ri - 0.1, h = 4);
    }
    for (a = [0, 120, 240]) rotate(a + 90)
      translate([Ri - 0.2, -4.5, -depth - 1]) cube([1.5, 9, 1.4 + 1.8 + 1]);
    // USB-C opening (bottom wall), lined up with the ESP32 port
    translate([0, -R, esp_comp_z - 1.6])
      rotate([-90, 0, 0]) hull() for (x = [-3.2, 3.2]) translate([x, 0, -1]) cylinder(d = 4.4, h = wall + 3);
  }
  // seat ring: the glass drops into it, the PCB rests on its back face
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

// Rear cap: twist-lock lugs, ESP32 cradle, BOOT button guide, RESET pinhole,
// vents and a dovetail for interchangeable mounts.
module cap() {
  difference() {
    union() {
      translate([0, 0, -depth]) cylinder(r = Ri - clr, h = cap_t);           // plug
      for (a = [0, 120, 240]) rotate(a + 90)                                 // lugs
        translate([Ri - 0.6, -4, -depth + 1.55]) cube([1.6, 8, 1.4]);
      // ESP32 cradle: corner pads, a slot for the antenna end, hooks at the USB end
      for (sx = [-1, 1], yy = [esp_y0 + 0.2, esp_y0 + esp_l - 2.2])
        translate([sx * 8 - 1, yy, z_cap_inner]) cube([2, 2, esp_comp_z - z_cap_inner]);
      translate([-8, esp_y0 + esp_l - 1.2, z_cap_inner]) difference() {
        cube([16, 3.4, esp_comp_z - z_cap_inner + esp_t + 1.2]);
        translate([-1, -0.01, esp_comp_z - z_cap_inner - 0.15]) cube([18, 1.4, esp_t + 0.3]);
      }
      for (sx = [-1, 1]) translate([sx * (esp_w / 2 + 0.4) - (sx > 0 ? 0 : 1.6), esp_y0 - 0.2, z_cap_inner]) {
        cube([1.6, 2.2, esp_comp_z - z_cap_inner + esp_t + 1.0]);
        translate([sx > 0 ? -1.0 : 1.6, 0, esp_comp_z - z_cap_inner + esp_t + 0.1]) cube([1.0, 2.2, 0.9]);
      }
      // button guide tube
      translate([boot_xy[0], boot_xy[1], z_cap_inner]) cylinder(d = 6.4, h = 1.6);
      // dovetail rail on the back
      translate([0, -3, -depth]) mirror([0, 0, 1]) dovetail(len = 28, h = 3.2);
    }
    translate([boot_xy[0], boot_xy[1], -depth - 5]) cylinder(d = 4.0, h = 12);
    translate([rst_xy[0], rst_xy[1], -depth - 5]) cylinder(d = 1.6, h = 12);
    // vent slots above the mount adapter
    for (i = [-2:2]) translate([i * 5, 22.5 - abs(i) * 1.2, -depth - 5]) hull() {
      translate([0, -2.6, 0]) cylinder(d = 2.2, h = 12);
      translate([0, 2.6, 0]) cylinder(d = 2.2, h = 12);
    }
  }
}

module dovetail(len = 34, h = 3.2, grow = 0) {
  // trapezoid along y: 12 mm wide at the base, 16 mm at the top
  translate([0, 0, 0]) rotate([90, 0, 0]) translate([0, 0, -len / 2])
    linear_extrude(len) polygon([[-6 - grow, 0], [6 + grow, 0], [8 + grow, h + grow], [-8 - grow, h + grow]]);
}

// Retainer: C-ring that presses the display PCB against the ledges/front.
module retainer() {
  color(C_ACC) translate([0, 0, z_pcb_back - 2]) difference() {
    cylinder(r = Ri - 0.4, h = 2);
    translate([0, 0, -1]) cylinder(d = pcb_d - 7, h = 4);
    translate([-tab_w / 2 - 1, 8, -1]) cube([tab_w + 2, 30, 4]);   // header gap
  }
}

// BOOT plunger: flange inside the cap so it can't fall out.
module button() {
  color(C_ACC) translate([boot_xy[0], boot_xy[1], 0]) {
    translate([0, 0, -depth - 1.4]) cylinder(d = 3.6, h = esp_comp_z - 1.5 - (-depth - 1.4));
    translate([0, 0, z_cap_inner + 1.7]) cylinder(d = 6.0, h = 0.6);
  }
}

// Mount adapter: slides onto the dovetail, 17 mm ball (common car phone-holder joint).
module ballmount() {
  difference() {
    translate([0, 0, -depth - 3.2 - 4]) hull() {
      translate([-11, -17, 0]) cube([22, 32, 4 + 3.2]);
    }
    translate([0, 2, -depth]) mirror([0, 0, 1]) dovetail(len = 40, h = 3.2, grow = 0.2);
  }
  translate([0, 0, -depth - 7.2]) mirror([0, 0, 1]) {
    cylinder(d1 = 14, d2 = 9, h = 7);
    translate([0, 0, 7 + 7.5]) sphere(d = 17);
    translate([0, 0, 5]) cylinder(d = 9, h = 6);
  }
}

// ======================================================= electronics (ref) ==
module display_module() {
  // glass + bezel
  color([0.02, 0.02, 0.03]) translate([0, 0, z_glass_front - glass_t]) cylinder(d = glass_d, h = glass_t);
  // blue PCB with tab
  color([0.10, 0.30, 0.75]) translate([0, 0, z_pcb_back]) linear_extrude(pcb_t) hull() {
    circle(d = pcb_d);
    translate([-tab_w / 2, 0]) square([tab_w, tab_top - 1]);
  }
  // 7 pins + plastic strip + dupont housings pointing back
  for (i = [0:6]) translate([(i - 3) * 2.54, hdr_y, z_pcb_back]) {
    color("black") translate([-1.27, -1.27, -pin_spacer]) cube([2.54, 2.54, pin_spacer]);
    color([0.05, 0.05, 0.05]) translate([-1.25, -1.25, -pin_spacer - dupont_l]) cube([2.5, 2.5, dupont_l]);
  }
}

module esp32() {
  translate([-esp_w / 2, esp_y0, esp_comp_z]) {
    color([0.05, 0.05, 0.06]) cube([esp_w, esp_l, esp_t]);
    color("silver") translate([esp_w / 2 - 4.5, -1.0, -3.2]) cube([9, 7.4, 3.2]);   // USB-C
    color([0.15, 0.15, 0.15]) translate([esp_w / 2 - 5, 7, -1.2]) cube([10, 10, 1.2]); // chip
    for (p = [boot_xy, rst_xy]) color("white")
      translate([p[0] + esp_w / 2 - 1.5, p[1] - esp_y0 - 1.5, -1.5]) cube([3, 3, 1.5]);
  }
  // header strips + dupont housings pointing forward (7 used pins)
  for (h = esp_pins()) translate([h[0], h[1], esp_comp_z + esp_t]) {
    color("black") translate([-1.27, -1.27, 0]) cube([2.54, 2.54, pin_spacer]);
    color([0.05, 0.05, 0.05]) translate([-1.25, -1.25, pin_spacer]) cube([2.5, 2.5, dupont_l]);
  }
}
function esp_pins() = [ for (k = [0:3]) [-7.6, esp_y0 + 2.6 + k * 2.54] ,
                        for (k = [0:2]) [ 7.6, esp_y0 + 2.6 + k * 2.54] ];

// Wires: bezier tubes from the display housings to the ESP32 housings.
WIRE_C = ["red", [0.45, 0.28, 0.18], "blue", [0.1, 0.6, 0.4], "purple", "orange", "yellow"];
function bez(p0, p1, p2, p3, t) = pow(1 - t, 3) * p0 + 3 * pow(1 - t, 2) * t * p1 + 3 * (1 - t) * t * t * p2 + pow(t, 3) * p3;
module wires() {
  ends = esp_pins();
  for (i = [0:6]) {
    a = [(i - 3) * 2.54, hdr_y, z_pcb_back - pin_spacer - dupont_l];
    b = [ends[i][0], ends[i][1], esp_comp_z + esp_t + pin_spacer + dupont_l];
    side = ends[i][0] > 0 ? 1 : -1;
    c1 = a + [0, 0, -9];
    c2 = [side * (Ri - 4), 4 - i, z_cap_inner + 4 + i * 0.6];
    c3 = b + [side * 2, 0, 10];
    pts = concat([for (t = [0:0.05:1]) bez(a, c1, c2, c2, t)], [for (t = [0:0.05:1]) bez(c2, c2, c3, b, t)]);
    color(WIRE_C[i]) for (k = [0:len(pts) - 2]) hull() {
      translate(pts[k]) sphere(d = 1.5, $fn = 10);
      translate(pts[k + 1]) sphere(d = 1.5, $fn = 10);
    }
  }
}

// Picture-only: a simplified copy of the v1.3.0 screen on the glass.
module paint(c, lift = 0) {
  color(c) translate([0, 0, z_glass_front + 0.02 + lift]) linear_extrude(0.05) children();
}
module screen_art() {
  s = active_d / 240;   // mm per pixel
  F = "Liberation Sans:style=Bold";
  // gauges (math angles): car 125..235 fills from 235 up, starter 305..415 from 305 up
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
module arc2d(r0, r1, ang) {
  intersection() {
    difference() { circle(r1); circle(r0); }
    polygon(concat([[0, 0]], [for (a = [0:3:ang]) (r1 + 1) * [cos(a), sin(a)]], [[0, 0]]));
  }
}

// ================================================================ scenes ====
module electronics() { display_module(); esp32(); wires(); }
C_MOUNT = [0.27, 0.28, 0.31];
module mount_assembled() { color(C_MOUNT) translate([0, -2, 0]) ballmount(); }

rotate(view_rot)
if (part == "assembly") {
  color(C_SHELL) shell(); color(C_CAP) cap(); retainer(); button(); mount_assembled();
  display_module(); screen_art();
} else if (part == "rear") {
  color(C_SHELL) shell(); color(C_CAP) cap(); button(); mount_assembled();
} else if (part == "xray") {
  // cut-away: right half of the shell and cap removed to show the wiring
  difference() { color(C_SHELL) shell(); color(C_SHELL) translate([0, -60, -80]) cube([60, 120, 90]); }
  difference() { color(C_CAP) cap(); color(C_CAP) translate([0, -60, -80]) cube([60, 120, 90]); }
  retainer(); button(); mount_assembled();
  electronics(); screen_art();
} else if (part == "exploded") {
  translate([0, 0, 62]) color(C_SHELL) shell();
  display_module(); screen_art();
  translate([0, 0, -14]) retainer();
  translate([0, 0, -12]) esp32();
  translate([0, 0, -34]) { color(C_CAP) cap(); button(); }
  translate([0, -2, -56]) color(C_CAP) ballmount();
} else if (part == "shell") {
  shell();
} else if (part == "cap") {
  cap();
} else if (part == "retainer") {
  retainer();
} else if (part == "button") {
  button();
} else if (part == "ballmount") {
  ballmount();
}
