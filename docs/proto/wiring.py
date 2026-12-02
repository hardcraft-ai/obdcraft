#!/usr/bin/env python3
# SPDX-License-Identifier: CC-BY-4.0
"""Wiring drawing for the first ObdCraft prototype: a Raspberry Pi Pico, one CAN transceiver, a 5 V regulator and the
diagnostic connector, joined by wires. Not to scale; pin numbers are the ones printed on the parts.

    python3 docs/proto/wiring.py docs/proto/pico-can-wiring.svg
"""
import sys

W, H = 1180, 782
C = {"pwr": "#c62828", "5v": "#e07b10", "gnd": "#555", "canh": "#1a9a5a", "canl": "#2f6fdf", "tx": "#8e24aa",
     "rx": "#00838f", "box": "#222", "dim": "#999"}
out = []


def line(points, colour, width=3, dash=None):
    d = " ".join(f"{x},{y}" for x, y in points)
    out.append(f'<polyline points="{d}" fill="none" stroke="{colour}" stroke-width="{width}" stroke-linejoin="round"'
               + (f' stroke-dasharray="{dash}"' if dash else "") + "/>")


def text(x, y, s, size=15, anchor="start", colour="#111", weight="normal"):
    out.append(f'<text x="{x}" y="{y}" font-size="{size}" text-anchor="{anchor}" fill="{colour}" font-weight="{weight}">{s}</text>')


def box(x, y, w, h, title, sub=""):
    out.append(f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="6" fill="#fafafa" stroke="{C["box"]}" stroke-width="2"/>')
    text(x + w / 2, y + 24, title, 17, "middle", weight="bold")
    if sub:
        text(x + w / 2, y + 43, sub, 12, "middle", "#555")


def pin(x, y, number, name, side, colour="#111"):
    """A terminal on the edge of a box: number outside, name inside."""
    out.append(f'<circle cx="{x}" cy="{y}" r="5" fill="#fff" stroke="{C["box"]}" stroke-width="2"/>')
    dx = 12 if side == "right" else -12
    text(x + dx, y - 7, str(number), 12, "start" if side == "right" else "end", "#555")
    text(x - dx, y + 5, name, 14, "end" if side == "right" else "start", colour)


def ground(x, y, down=True):
    """Ground symbol hanging from (x, y)."""
    line([(x, y), (x, y + 18)], C["gnd"])
    for i, half in enumerate((14, 9, 4)):
        line([(x - half, y + 18 + 6 * i), (x + half, y + 18 + 6 * i)], C["gnd"], 2.5)


def flag(x, y, label, colour):
    """Supply label above a wire."""
    line([(x, y), (x, y - 16)], colour)
    line([(x - 12, y - 16), (x + 12, y - 16)], colour)
    text(x, y - 22, label, 13, "middle", colour, "bold")


def resistor(x, y, vertical, label, value):
    if vertical:
        out.append(f'<rect x="{x - 8}" y="{y}" width="16" height="44" fill="#fff" stroke="{C["box"]}" stroke-width="2"/>')
        text(x + 16, y + 20, label, 13)
        text(x + 16, y + 36, value, 12, colour="#555")
    else:
        out.append(f'<rect x="{x}" y="{y - 8}" width="44" height="16" fill="#fff" stroke="{C["box"]}" stroke-width="2"/>')
        text(x + 22, y + 26, f"{label} {value}", 13, "middle")


def diode(x, y, label, note, colour, to_left):
    """Diode on a horizontal wire, 30 px long from x; the arrow points the way the current flows."""
    a, b = (x + 30, x) if to_left else (x, x + 30)
    out.append(f'<polygon points="{a},{y - 11} {a},{y + 11} {b},{y}" fill="#fff" stroke="{C["box"]}" stroke-width="2"/>')
    line([(b, y - 12), (b, y + 12)], C["box"], 2.5)
    text(x + 15, y - 18, label, 13, "middle")
    text(x + 15, y + 28, note, 11, "middle", "#555")


def capacitor(x, y, label, value):
    """Capacitor from the wire at (x, y) down to a ground symbol."""
    line([(x, y), (x, y + 22)], C["box"], 2)
    line([(x - 12, y + 22), (x + 12, y + 22)], C["box"], 2.5)
    line([(x - 12, y + 30), (x + 12, y + 30)], C["box"], 2.5)
    ground(x, y + 30)
    text(x + 18, y + 24, label, 13)
    text(x + 18, y + 40, value, 12, colour="#555")


def dot(x, y, colour):
    out.append(f'<circle cx="{x}" cy="{y}" r="4.5" fill="{colour}"/>')


text(40, 30, "ObdCraft prototype wiring", 22, weight="bold")
text(40, 52, "Not to scale. Pin numbers are those printed on the parts.", 13, colour="#555")
text(40, 70, "Drawn for a 5 V transceiver; see the notes for a 3.3 V one.", 13, colour="#555")

# ---- Pico ----
box(40, 110, 210, 450, "Raspberry Pi Pico", "W or 2 W; pins 1-40")
pin(250, 190, 39, "VSYS", "right", C["5v"])
pin(250, 240, 38, "GND", "right", C["gnd"])
pin(250, 280, 36, "3V3 OUT", "right", C["dim"])
pin(250, 320, 4, "GP2  CAN TX", "right", C["tx"])
pin(250, 410, 5, "GP3  CAN RX", "right", C["rx"])
text(60, 470, "Reserved for later:", 12, colour="#777")
text(60, 488, "GP4, GP5 (pins 6, 7): second CAN", 12, colour="#777")
text(60, 506, "GP8, GP9 (pins 11, 12): K-line", 12, colour="#777")
ground(290, 240)
line([(255, 240), (290, 240)], C["gnd"])

# ---- 5 V regulator ----
box(560, 34, 120, 96, "7805", "5 V regulator")
pin(560, 105, 3, "OUT", "left")
pin(680, 105, 1, "IN", "right")
out.append(f'<circle cx="620" cy="130" r="5" fill="#fff" stroke="{C["box"]}" stroke-width="2"/>')
text(632, 148, "2 GND", 12, colour="#555")
ground(620, 135)
# OUT -> +5V -> D2 -> VSYS
line([(555, 105), (430, 105)], C["5v"])
line([(400, 105), (300, 105), (300, 190), (255, 190)], C["5v"])
diode(400, 105, "D2 Schottky", "e.g. 1N5817", C["5v"], to_left=True)
dot(510, 105, C["5v"])
capacitor(510, 105, "C2", "0.1 µF")
flag(470, 105, "+5V", C["5v"])
# IN <- D1 <- pin 16
line([(685, 105), (805, 105)], C["pwr"])
line([(835, 105), (860, 105), (860, 190), (895, 190)], C["pwr"])
diode(805, 105, "D1", "e.g. 1N4007", C["pwr"], to_left=True)
dot(715, 105, C["pwr"])
capacitor(715, 105, "C1", "0.33 µF")

# ---- CAN transceiver, top view ----
box(480, 236, 160, 214, "CAN transceiver", "8 pins, top view")
pin(480, 320, 1, "TXD", "left", C["tx"])
pin(480, 350, 2, "GND", "left", C["gnd"])
pin(480, 380, 3, "VCC", "left", C["5v"])
pin(480, 410, 4, "RXD", "left", C["rx"])
pin(640, 320, 8, "RS / S", "right", C["gnd"])
pin(640, 350, 7, "CANH", "right", C["canh"])
pin(640, 380, 6, "CANL", "right", C["canl"])
pin(640, 410, 5, "(Vref / VIO)", "right", C["dim"])
# TXD straight to GP2
line([(255, 320), (475, 320)], C["tx"])
# RXD through the divider to GP3
line([(475, 410), (434, 410)], C["rx"])
resistor(390, 410, False, "R1", "1 kΩ")
line([(390, 410), (255, 410)], C["rx"])
dot(340, 410, C["rx"])
line([(340, 410), (340, 432)], C["rx"])
resistor(340, 432, True, "R2", "2 kΩ")
ground(340, 476)
# supply and ground of the chip as symbols
line([(475, 350), (452, 350)], C["gnd"])
out.append(f'<text x="447" y="355" font-size="13" text-anchor="end" fill="{C["gnd"]}" font-weight="bold">GND</text>')
line([(475, 380), (452, 380)], C["5v"])
out.append(f'<text x="447" y="385" font-size="13" text-anchor="end" fill="{C["5v"]}" font-weight="bold">+5V</text>')
line([(645, 320), (668, 320)], C["gnd"])
out.append(f'<text x="673" y="325" font-size="13" fill="{C["gnd"]}" font-weight="bold">GND</text>')
text(652, 428, "see note 2", 11, colour="#777")

# ---- Diagnostic connector ----
box(900, 110, 240, 450, "Diagnostic connector", "16 pins (SAE J1962)")
pin(900, 190, 16, "+12 V battery, always live", "left", C["pwr"])
pin(900, 350, 6, "CAN high", "left", C["canh"])
pin(900, 380, 14, "CAN low", "left", C["canl"])
pin(900, 440, 5, "signal ground", "left", C["gnd"])
pin(900, 470, 4, "chassis ground", "left", C["gnd"])
line([(645, 350), (895, 350)], C["canh"])
line([(645, 380), (895, 380)], C["canl"])
line([(895, 440), (850, 440)], C["gnd"])
line([(895, 470), (850, 470), (850, 440)], C["gnd"])
dot(850, 440, C["gnd"])
ground(850, 470)
# pin map: the numbers as they are printed, two rows
text(1020, 250, "Other pins stay unconnected.", 12, "middle", "#777")
text(1020, 268, "Some makes use more of them", 12, "middle", "#777")
text(1020, 286, "(a second bus, K-line on older cars).", 12, "middle", "#777")
for row, first in enumerate((1, 9)):
    for i in range(8):
        n = first + i
        used = {16: C["pwr"], 6: C["canh"], 14: C["canl"], 5: C["gnd"], 4: C["gnd"]}.get(n)
        x, y = 924 + i * 25, 500 + row * 26
        out.append(f'<rect x="{x}" y="{y}" width="21" height="21" rx="3" fill="{used or "#fff"}" stroke="#888"/>')
        text(x + 10.5, y + 15, str(n), 11, "middle", "#fff" if used else "#777")

# ---- Notes ----
notes = [
    "5 V transceiver (as drawn): VCC from +5V. R1 and R2 bring RXD down to 3.3 V for the Pico; a Pico 2 tolerates 5 V and does not need them.",
    "5 V transceiver with a logic supply pin (pin 5 = VIO, e.g. MCP2562): VCC from +5V, pin 5 to Pico pin 36 (3V3 OUT), RXD straight to GP3, no R1 and R2.",
    "3.3 V transceiver: VCC from Pico pin 36 (3V3 OUT), RXD straight to GP3, no R1 and R2.",
    "Pin 8 is called RS, S or STB depending on the part: to ground for normal operation. Pin 5 without a VIO function stays open.",
    "No 120 Ω terminating resistor: the car's bus is terminated already, and the reader is a short stub on it.",
    "D1 guards against reversed polarity. D2 lets USB stay connected while the car powers the board.",
]
out.append(f'<rect x="40" y="590" width="1100" height="{26 + 22 * len(notes)}" rx="6" fill="#fffbea" stroke="#d6c36a"/>')
for i, n in enumerate(notes):
    text(56, 616 + 22 * i, f"{i + 1}.  {n}", 13)

svg = (f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {W} {H}" width="{W}" height="{H}" '
       f'font-family="Helvetica, Arial, sans-serif"><rect width="{W}" height="{H}" fill="#fff"/>' + "\n".join(out) + "</svg>\n")
open(sys.argv[1] if len(sys.argv) > 1 else "pico-can-wiring.svg", "w").write(svg)
