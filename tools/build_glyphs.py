#!/usr/bin/env python3
"""Clean-room controller button glyph artwork generator for CraftedRecomp.

Regenerates, deterministically and with no external art or fonts:
  runtime/assets/glyphs/<style>/<action>.png   (64x64 RGBA, white RGB + coverage alpha)
  runtime/vk_glyphs_data.h                     (the same coverage masks as C arrays)

The script is the source of truth: edit the vector shapes and mapping below and run
  python tools/build_glyphs.py            (system Python 3 + Pillow only)
  python tools/build_glyphs.py --sheet C:/research/p9/s2/glyph_contact_sheet.png
--sheet writes a preview sheet outside the repo; the repo keeps only the masks/header.

Every mask is authored on a 4x supersampled canvas (256x256) with Pillow vector primitives and
LANCZOS-downsampled to 64x64, so edges are anti-aliased and alpha is plain coverage (255 = ink,
0 = transparent, never inverted). Artwork stays inside a ~6% margin so no stroke touches the
cell border; runtime scales the 64x64 master into the destination atlas cell with a box filter.

The masks are coverage only: the game's font atlas is R8 (one channel) tinted by the UI, so the
colour of an icon on screen comes from the game's text tint. "Neutral gray badges" for generic
is therefore expressed by badge shape (keycap) rather than by RGB.

Mapping is position based, keyed by the logical Switch button the game draws (the action):
  Switch     A=east, B=south, X=north, Y=west   -> action A->A, B->B, X->X, Y->Y
  Xbox/Deck/ A=south, B=east, X=west, Y=north   -> action A->B, B->A, X->Y, Y->X
  Generic/
  Legion Go
  DualSense  Cross=south, Circle=east, Square=west, Triangle=north
                                                -> action A->Circle, B->Cross, X->Triangle, Y->Square
Shoulders/triggers/plus/minus keep their labels per pad family (see STYLE_SPECS).
Legion Go shares the Xbox face-button layout (A south, B east, X west, Y north) and LB/RB/LT/RT labels, drawn
as its own clean-room set (ringed disc face buttons) so it can be told apart from Xbox in captures and the UI.
"""
import argparse
import sys
from pathlib import Path

try:
    from PIL import Image, ImageDraw
except ImportError:  # pragma: no cover
    sys.exit("tools/build_glyphs.py needs Pillow (pip install pillow)")

MASTER = 64
SS = 4
CANVAS = MASTER * SS
INK = 255

STYLES = ["xbox", "dualsense", "switch", "steamdeck", "generic", "legiongo"]  # rows of vk_glyph_masks
ACTIONS = [
    "A", "B", "X", "Y",
    "L", "R", "ZL", "ZR",
    "PLUS", "MINUS",
    "DPAD", "DPAD_UP", "DPAD_DOWN", "DPAD_LEFT", "DPAD_RIGHT",
    "STICK_L", "STICK_R",
]

# ---- vector stroke font (cap height 1.0, y down) --------------------------------------------
CHARS = {
    "A": (0.78, [[(0, 1), (0, 0.24), (0.22, 0), (0.56, 0), (0.78, 0.24), (0.78, 1)], [(0, 0.64), (0.78, 0.64)]]),
    "B": (0.74, [[(0, 0), (0, 1)], [(0, 0), (0.52, 0), (0.72, 0.18), (0.72, 0.32), (0.54, 0.47), (0, 0.47)],
                [(0.54, 0.47), (0.76, 0.63), (0.76, 0.84), (0.58, 1), (0, 1)]]),
    "X": (0.74, [[(0, 0), (0.74, 1)], [(0.74, 0), (0, 1)]]),
    "Y": (0.76, [[(0, 0), (0.38, 0.5), (0.76, 0)], [(0.38, 0.5), (0.38, 1)]]),
    "L": (0.60, [[(0, 0), (0, 1), (0.60, 1)]]),
    "R": (0.74, [[(0, 0), (0, 1)], [(0, 0), (0.52, 0), (0.72, 0.18), (0.72, 0.34), (0.54, 0.5), (0, 0.5)],
                [(0.44, 0.5), (0.76, 1)]]),
    "Z": (0.70, [[(0, 0), (0.70, 0), (0, 1), (0.70, 1)]]),
    "T": (0.74, [[(0, 0), (0.74, 0)], [(0.37, 0), (0.37, 1)]]),
    "1": (0.46, [[(0.06, 0.22), (0.30, 0), (0.30, 1)], [(0.04, 1), (0.46, 1)]]),
    "2": (0.72, [[(0, 0.22), (0.20, 0), (0.52, 0), (0.72, 0.20), (0.72, 0.36), (0, 1), (0.74, 1)]]),
    "3": (0.72, [[(0.04, 0), (0.60, 0), (0.36, 0.42), (0.60, 0.46), (0.74, 0.64), (0.74, 0.84), (0.54, 1), (0, 1)]]),
}


def _pt(p):
    return (p[0] * CANVAS, p[1] * CANVAS)


def stroke(d, pts, width, fill=INK, closed=False):
    w = max(1, int(round(width)))
    seq = list(pts) + ([pts[0]] if closed else [])
    pp = [_pt(p) for p in seq]
    for a, b in zip(pp, pp[1:]):
        d.line([a, b], fill=fill, width=w)
    r = w / 2.0
    for x, y in pp:
        d.ellipse([x - r, y - r, x + r, y + r], fill=fill)


def stroke_mask(pts, width, fill=INK, closed=False):
    im = Image.new("L", (CANVAS, CANVAS), 0)
    stroke(ImageDraw.Draw(im), pts, width, fill, closed)
    return im


def text_width(text, h, weight):
    ws = [CHARS[c][0] for c in text]
    gap = 0.16
    return (sum(ws) + gap * (len(text) - 1)) * h, weight


def text_mask(text, cx, cy, h, weight):
    """Stroke text centered at (cx, cy) in normalized canvas coordinates; returns L mask."""
    im = Image.new("L", (CANVAS, CANVAS), 0)
    d = ImageDraw.Draw(im)
    ws = [CHARS[c][0] for c in text]
    gap = 0.16
    total = (sum(ws) + gap * (len(text) - 1)) * h
    x = cx - total / 2.0
    y = cy - h / 2.0
    sw = max(1.0, h * weight)
    for c, cw in zip(text, ws):
        for line in CHARS[c][1]:
            stroke(d, [(x + lx * h, y + ly * h) for lx, ly in line], sw)
        x += (cw + gap) * h
    return im


def ring_mask(cx, cy, r, w, fill=INK):
    im = Image.new("L", (CANVAS, CANVAS), 0)
    d = ImageDraw.Draw(im)
    ww = max(1, int(round(w * CANVAS)))
    d.ellipse([(cx - r) * CANVAS, (cy - r) * CANVAS, (cx + r) * CANVAS, (cy + r) * CANVAS], outline=fill, width=ww)
    return im


def filled_circle_mask(cx, cy, r, fill=INK):
    im = Image.new("L", (CANVAS, CANVAS), 0)
    d = ImageDraw.Draw(im)
    d.ellipse([(cx - r) * CANVAS, (cy - r) * CANVAS, (cx + r) * CANVAS, (cy + r) * CANVAS], fill=fill)
    return im


def rrect_mask(x0, y0, x1, y1, r, w=0, fill=INK):
    im = Image.new("L", (CANVAS, CANVAS), 0)
    d = ImageDraw.Draw(im)
    box = [x0 * CANVAS, y0 * CANVAS, x1 * CANVAS, y1 * CANVAS]
    rad = r * CANVAS
    if w:
        d.rounded_rectangle(box, radius=rad, outline=fill, width=max(1, int(round(w * CANVAS))))
    else:
        d.rounded_rectangle(box, radius=rad, fill=fill)
    return im


def union(*masks):
    out = Image.new("L", (CANVAS, CANVAS), 0)
    for m in masks:
        out = Image.composite(Image.new("L", (CANVAS, CANVAS), INK), out, m)
    return out


def subtract(a, b):
    out = a.copy()
    px_o, px_b = out.load(), b.load()
    for y in range(CANVAS):
        for x in range(CANVAS):
            if px_b[x, y]:
                px_o[x, y] = 0
    return out


# ---- icon builders (all return an L mask at CANVAS resolution) -------------------------------
def badge_ring_letter(letter, ring_w=0.086, r=0.41, h=0.48, dy=0.0):
    m = ring_mask(0.5, 0.5, r, ring_w)
    return union(m, text_mask(letter, 0.5, 0.5 + dy, h, 0.20))


def badge_fill_letter(letter, filled="circle", r=0.42, h=0.50, dy=0.0):
    if filled == "circle":
        disc = filled_circle_mask(0.5, 0.5, r)
    else:
        disc = rrect_mask(0.5 - r, 0.5 - r, 0.5 + r, 0.5 + r, r * 0.42)
    t = text_mask(letter, 0.5, 0.5 + dy, h, 0.27)
    return subtract(disc, t)


def badge_legion_letter(letter, r=0.41, ring_w=0.062, disc_r=0.315, h=0.40):
    # Legion Go face button: outer bezel ring around a filled disc with the letter knocked out.
    ring = ring_mask(0.5, 0.5, r, ring_w)
    body = subtract(filled_circle_mask(0.5, 0.5, disc_r), text_mask(letter, 0.5, 0.5, h, 0.27))
    return union(ring, body)


def badge_outline_letter(letter, box=True, half=0.41, w=0.086, h=0.48, dy=0.0, rad=0.17):
    if box:
        m = rrect_mask(0.5 - half, 0.5 - half, 0.5 + half, 0.5 + half, rad, w=w)
    else:
        m = ring_mask(0.5, 0.5, half, w)
    return union(m, text_mask(letter, 0.5, 0.5 + dy, h, 0.20))


def badge_ring_symbol(sym):
    m = ring_mask(0.5, 0.5, 0.42, 0.090)
    sw = 0.098
    if sym == "circle":
        s = ring_mask(0.5, 0.5, 0.175, sw)
    elif sym == "cross":
        s = union(stroke_mask([(0.5 - 0.155, 0.5 - 0.155), (0.5 + 0.155, 0.5 + 0.155)], CANVAS * sw),
                  stroke_mask([(0.5 + 0.155, 0.5 - 0.155), (0.5 - 0.155, 0.5 + 0.155)], CANVAS * sw))
    elif sym == "square":
        s = rrect_mask(0.5 - 0.155, 0.5 - 0.155, 0.5 + 0.155, 0.5 + 0.155, 0.03, w=sw)
    elif sym == "triangle":
        pts = [(0.5, 0.5 - 0.18), (0.5 + 0.20, 0.5 + 0.15), (0.5 - 0.20, 0.5 + 0.15)]
        s = stroke_mask(pts, CANVAS * sw, closed=True)
    else:
        raise ValueError(sym)
    return union(m, s)


def pill_label(text, outline=True, pad=0.0):
    h = 0.27 if len(text) <= 1 else 0.255
    if outline:
        return union(rrect_mask(0.05, 0.18, 0.95, 0.82, 0.22, w=0.070), text_mask(text, 0.5, 0.5, h, 0.23))
    badge = rrect_mask(0.05, 0.18, 0.95, 0.82, 0.22)
    return subtract(badge, text_mask(text, 0.5, 0.5, h, 0.27))


def sym_plusminus(plus):
    r = 0.42
    ring = ring_mask(0.5, 0.5, r, 0.090)
    l = 0.19
    w = CANVAS * 0.085
    if plus:
        s = union(stroke_mask([(0.5 - l, 0.5), (0.5 + l, 0.5)], w), stroke_mask([(0.5, 0.5 - l), (0.5, 0.5 + l)], w))
    else:
        s = stroke_mask([(0.5 - l, 0.5), (0.5 + l, 0.5)], w)
    return union(ring, s)


def sym_menu():
    w = CANVAS * 0.075
    bars = [stroke_mask([(0.24, y), (0.76, y)], w) for y in (0.32, 0.5, 0.68)]
    return union(*bars)


def sym_view():
    # two overlapping rounded rectangles (view / select)
    back = rrect_mask(0.20, 0.24, 0.58, 0.62, 0.07, w=0.062)
    front = rrect_mask(0.42, 0.38, 0.80, 0.76, 0.07, w=0.062)
    return union(back, front)


def sym_options():
    w = CANVAS * 0.072
    bars = [stroke_mask([(0.26, 0.34), (0.74, 0.34)], w), stroke_mask([(0.26, 0.50), (0.74, 0.50)], w),
            stroke_mask([(0.26, 0.66), (0.74, 0.66)], w)]
    return union(*bars)


def sym_share():
    w = CANVAS * 0.058
    a, b, c = (0.68, 0.30), (0.32, 0.50), (0.68, 0.70)
    lines = union(stroke_mask([a, b], w), stroke_mask([b, c], w))
    dots = union(filled_circle_mask(*a, 0.095), filled_circle_mask(*b, 0.095), filled_circle_mask(*c, 0.095))
    return union(lines, dots)


def sym_back():
    w = CANVAS * 0.078
    shaft = stroke_mask([(0.26, 0.5), (0.76, 0.5)], w)
    head = stroke_mask([(0.42, 0.32), (0.24, 0.5), (0.42, 0.68)], w)
    return union(shaft, head)


def sym_dpad():
    # plus-shaped D-pad: cross made of two rounded bars, knock-out centre dot
    w = CANVAS * 0.26
    a = stroke_mask([(0.5, 0.20), (0.5, 0.80)], w)
    b = stroke_mask([(0.20, 0.5), (0.80, 0.5)], w)
    cross = union(a, b)
    return subtract(cross, filled_circle_mask(0.5, 0.5, 0.075))


def sym_arrow(direction):
    w = CANVAS * 0.10
    c = 0.5
    if direction == "UP":
        pts = [(c, 0.20), (c, 0.80)]
        head = [(0.27, 0.48), (c, 0.20), (0.73, 0.48)]
    elif direction == "DOWN":
        pts = [(c, 0.20), (c, 0.80)]
        head = [(0.27, 0.52), (c, 0.80), (0.73, 0.52)]
    elif direction == "LEFT":
        pts = [(0.20, c), (0.80, c)]
        head = [(0.48, 0.27), (0.20, c), (0.48, 0.73)]
    else:
        pts = [(0.20, c), (0.80, c)]
        head = [(0.52, 0.27), (0.80, c), (0.52, 0.73)]
    return union(stroke_mask(pts, w), stroke_mask(head, w))


def stick_badge(text, switch_style=False):
    r, rw = 0.42, 0.088
    ring = ring_mask(0.5, 0.5, r, rw)
    if switch_style:
        # ring + letter + small press-in chevron below it
        t = text_mask(text, 0.5, 0.44, 0.36, 0.18)
        chev = stroke_mask([(0.41, 0.63), (0.5, 0.72), (0.59, 0.63)], CANVAS * 0.062)
        return union(ring, t, chev)
    t = text_mask(text, 0.5, 0.5, 0.33, 0.19)
    return union(ring, t)


# ---- per-style specs -------------------------------------------------------------------------
# Action -> (builder, args). Action names are the logical Switch buttons the game draws.
STYLE_SPECS = {
    "switch": {
        "A": (badge_ring_letter, ("A",)), "B": (badge_ring_letter, ("B",)),
        "X": (badge_ring_letter, ("X",)), "Y": (badge_ring_letter, ("Y",)),
        "L": (pill_label, ("L", True)), "R": (pill_label, ("R", True)),
        "ZL": (pill_label, ("ZL", False)), "ZR": (pill_label, ("ZR", False)),
        "PLUS": (sym_plusminus, (True,)), "MINUS": (sym_plusminus, (False,)),
        "DPAD": (sym_dpad, ()), "DPAD_UP": (sym_arrow, ("UP",)), "DPAD_DOWN": (sym_arrow, ("DOWN",)),
        "DPAD_LEFT": (sym_arrow, ("LEFT",)), "DPAD_RIGHT": (sym_arrow, ("RIGHT",)),
        "STICK_L": (stick_badge, ("L", True)), "STICK_R": (stick_badge, ("R", True)),
    },
    # Xbox: position-based swap of the face letters, action A (east) shows B, B shows A, X shows Y, Y shows X
    "xbox": {
        "A": (badge_fill_letter, ("B", "circle")), "B": (badge_fill_letter, ("A", "circle")),
        "X": (badge_fill_letter, ("Y", "circle")), "Y": (badge_fill_letter, ("X", "circle")),
        "L": (pill_label, ("LB", True)), "R": (pill_label, ("RB", True)),
        "ZL": (pill_label, ("LT", False)), "ZR": (pill_label, ("RT", False)),
        "PLUS": (sym_menu, ()), "MINUS": (sym_view, ()),
        "DPAD": (sym_dpad, ()), "DPAD_UP": (sym_arrow, ("UP",)), "DPAD_DOWN": (sym_arrow, ("DOWN",)),
        "DPAD_LEFT": (sym_arrow, ("LEFT",)), "DPAD_RIGHT": (sym_arrow, ("RIGHT",)),
        "STICK_L": (stick_badge, ("L3",)), "STICK_R": (stick_badge, ("R3",)),
    },
    # DualSense: Cross=south, Circle=east, Square=west, Triangle=north
    "dualsense": {
        "A": (badge_ring_symbol, ("circle",)), "B": (badge_ring_symbol, ("cross",)),
        "X": (badge_ring_symbol, ("triangle",)), "Y": (badge_ring_symbol, ("square",)),
        "L": (pill_label, ("L1", True)), "R": (pill_label, ("R1", True)),
        "ZL": (pill_label, ("L2", False)), "ZR": (pill_label, ("R2", False)),
        "PLUS": (sym_options, ()), "MINUS": (sym_share, ()),
        "DPAD": (sym_dpad, ()), "DPAD_UP": (sym_arrow, ("UP",)), "DPAD_DOWN": (sym_arrow, ("DOWN",)),
        "DPAD_LEFT": (sym_arrow, ("LEFT",)), "DPAD_RIGHT": (sym_arrow, ("RIGHT",)),
        "STICK_L": (stick_badge, ("L3",)), "STICK_R": (stick_badge, ("R3",)),
    },
    "steamdeck": {
        "A": (badge_fill_letter, ("B", "squircle")), "B": (badge_fill_letter, ("A", "squircle")),
        "X": (badge_fill_letter, ("Y", "squircle")), "Y": (badge_fill_letter, ("X", "squircle")),
        "L": (pill_label, ("L1", True)), "R": (pill_label, ("R1", True)),
        "ZL": (pill_label, ("L2", False)), "ZR": (pill_label, ("R2", False)),
        "PLUS": (sym_menu, ()), "MINUS": (sym_view, ()),
        "DPAD": (sym_dpad, ()), "DPAD_UP": (sym_arrow, ("UP",)), "DPAD_DOWN": (sym_arrow, ("DOWN",)),
        "DPAD_LEFT": (sym_arrow, ("LEFT",)), "DPAD_RIGHT": (sym_arrow, ("RIGHT",)),
        "STICK_L": (stick_badge, ("L3",)), "STICK_R": (stick_badge, ("R3",)),
    },
    "generic": {
        "A": (badge_outline_letter, ("B",)), "B": (badge_outline_letter, ("A",)),
        "X": (badge_outline_letter, ("Y",)), "Y": (badge_outline_letter, ("X",)),
        "L": (pill_label, ("L", True)), "R": (pill_label, ("R", True)),
        "ZL": (pill_label, ("LT", False)), "ZR": (pill_label, ("RT", False)),
        "PLUS": (sym_menu, ()), "MINUS": (sym_back, ()),
        "DPAD": (sym_dpad, ()), "DPAD_UP": (sym_arrow, ("UP",)), "DPAD_DOWN": (sym_arrow, ("DOWN",)),
        "DPAD_LEFT": (sym_arrow, ("LEFT",)), "DPAD_RIGHT": (sym_arrow, ("RIGHT",)),
        "STICK_L": (stick_badge, ("L3",)), "STICK_R": (stick_badge, ("R3",)),
    },
    # Legion Go: Xbox face-button layout and Xbox shoulder/trigger labels, own ringed-disc face buttons
    "legiongo": {
        "A": (badge_legion_letter, ("B",)), "B": (badge_legion_letter, ("A",)),
        "X": (badge_legion_letter, ("Y",)), "Y": (badge_legion_letter, ("X",)),
        "L": (pill_label, ("LB", True)), "R": (pill_label, ("RB", True)),
        "ZL": (pill_label, ("LT", False)), "ZR": (pill_label, ("RT", False)),
        "PLUS": (sym_menu, ()), "MINUS": (sym_view, ()),
        "DPAD": (sym_dpad, ()), "DPAD_UP": (sym_arrow, ("UP",)), "DPAD_DOWN": (sym_arrow, ("DOWN",)),
        "DPAD_LEFT": (sym_arrow, ("LEFT",)), "DPAD_RIGHT": (sym_arrow, ("RIGHT",)),
        "STICK_L": (stick_badge, ("L3",)), "STICK_R": (stick_badge, ("R3",)),
    },
}


def render_mask(style, action):
    # every icon is drawn on the same canvas: builder -> L mask at CANVAS, downsample to MASTER
    fn, args = STYLE_SPECS[style][action]
    m = fn(*args)
    small = m.resize((MASTER, MASTER), Image.LANCZOS)
    return small


def build_all():
    out = {}
    for st in STYLES:
        for act in ACTIONS:
            out[(st, act)] = render_mask(st, act)
    return out


def write_pngs(masks, assets_dir):
    for (st, act), m in masks.items():
        d = assets_dir / st
        d.mkdir(parents=True, exist_ok=True)
        rgba = Image.merge("RGBA", (Image.new("L", (MASTER, MASTER), 255),) * 3 + (m,))
        rgba.save(d / (act + ".png"), optimize=False)


def c_array_name(st, act):
    return f"vk_glyph_{st}_{act.lower()}"


def write_header(masks, header_path):
    lines = []
    lines.append("// Generated by tools/build_glyphs.py. Do not edit by hand: change the vector shapes and mapping in")
    lines.append("// the script and run `python tools/build_glyphs.py` to regenerate this file and runtime/assets/glyphs/.")
    lines.append("// Clean-room artwork: monochrome coverage masks (0 transparent, 255 ink), 64x64 master per icon,")
    lines.append("// ordered [style][action] as below. Rows follow vk_glyph_style_names: xbox, dualsense, switch, steamdeck,")
    lines.append("// generic and legiongo (the dedicated Legion Go set; the switch row exists for completeness/preview only")
    lines.append("// because the runtime keeps native Switch glyphs untouched).")
    lines.append("#pragma once")
    lines.append("#include <stdint.h>")
    lines.append("")
    lines.append("#define VK_GLYPH_MASTER 64")
    lines.append(f"#define VK_GLYPH_STYLES {len(STYLES)}")
    lines.append(f"#define VK_GLYPH_ACTIONS {len(ACTIONS)}")
    lines.append("")
    lines.append("enum {")
    for i, a in enumerate(ACTIONS):
        lines.append(f"    VK_GLYPH_ACT_{a} = {i},")
    lines.append("};")
    lines.append("")
    lines.append("static const char *const vk_glyph_style_names[VK_GLYPH_STYLES] = {" +
                 ", ".join(f'"{s}"' for s in STYLES) + "};")
    lines.append("static const char *const vk_glyph_action_names[VK_GLYPH_ACTIONS] = {" +
                 ", ".join(f'"{a}"' for a in ACTIONS) + "};")
    lines.append("")
    for st in STYLES:
        for act in ACTIONS:
            b = masks[(st, act)].tobytes()
            assert len(b) == MASTER * MASTER
            end = len(b)
            while end > 1 and b[end - 1] == 0:
                end -= 1
            lines.append(f"static const uint8_t {c_array_name(st, act)}[{MASTER * MASTER}] = {{")
            for i in range(0, end, 64):
                lines.append(",".join(str(v) for v in b[i:min(i + 64, end)]) + ",")
            lines.append("};")
    lines.append("")
    lines.append("static const uint8_t *const vk_glyph_masks[VK_GLYPH_STYLES][VK_GLYPH_ACTIONS] = {")
    for st in STYLES:
        lines.append("    { " + ", ".join(c_array_name(st, a) for a in ACTIONS) + " },")
    lines.append("};")
    lines.append("")
    header_path.parent.mkdir(parents=True, exist_ok=True)
    header_path.write_text("\n".join(lines) + "\n", encoding="utf-8", newline="\n")


def write_sheet(masks, sheet_path):
    # preview: each style as a row, tinted per palette so the coverage masks read like in-game icons
    tint = {"xbox": (150, 240, 110), "dualsense": (130, 185, 255), "switch": (255, 130, 105),
            "steamdeck": (160, 205, 255), "generic": (235, 235, 235), "legiongo": (200, 170, 255)}
    cell, padx, pady, label_w = 72, 8, 26, 96
    cols = len(ACTIONS)
    rows = len(STYLES) + 1  # + header row of action names
    W = label_w + cols * cell + padx
    H = pady + rows * (cell + 10) + 10
    sheet = Image.new("RGB", (W, H), (26, 28, 32))
    d = ImageDraw.Draw(sheet)
    for ci, a in enumerate(ACTIONS):
        d.text((label_w + ci * cell + 8, 8), a, fill=(230, 230, 180))
    for ri, st in enumerate(STYLES):
        y = pady + (ri + 1) * (cell + 10)
        d.text((10, y + 28), st, fill=(235, 235, 235))
        for ci, a in enumerate(ACTIONS):
            m = masks[(st, a)]
            x = label_w + ci * cell
            badge = Image.new("RGBA", (MASTER, MASTER), (48, 54, 64, 255))
            col = Image.new("RGBA", (MASTER, MASTER), tint[st] + (255,))
            col.putalpha(m)
            badge.alpha_composite(col)
            sheet.paste(badge.convert("RGB"), (x + 4, y))
            d.rectangle([x + 3, y - 1, x + 4 + MASTER, y + MASTER], outline=(70, 74, 82))
    sheet_path.parent.mkdir(parents=True, exist_ok=True)
    sheet.save(sheet_path)


def main():
    ap = argparse.ArgumentParser(description="Generate clean-room controller button glyph masks and header.")
    ap.add_argument("--sheet", help="optional path for a contact sheet PNG (keep it outside the repo)")
    ap.add_argument("--check", action="store_true", help="verify committed outputs are up to date, write nothing")
    args = ap.parse_args()
    root = Path(__file__).resolve().parents[1]
    assets_dir = root / "runtime" / "assets" / "glyphs"
    header_path = root / "runtime" / "vk_glyphs_data.h"
    masks = build_all()
    if args.check:
        import io
        ok = True
        hdr = header_path.read_text(encoding="utf-8") if header_path.is_file() else ""
        lines = []
        # cheap deterministic comparison: regenerate into a temp buffer
        tmp_hdr = Path(__file__).with_name("_check_header.tmp")
        try:
            write_header(masks, tmp_hdr)
            ok = tmp_hdr.read_text(encoding="utf-8") == hdr
        finally:
            if tmp_hdr.exists():
                tmp_hdr.unlink()
        for (st, act), m in masks.items():
            p = assets_dir / st / (act + ".png")
            if not p.is_file():
                ok = False
                continue
            rgba = Image.merge("RGBA", (Image.new("L", (MASTER, MASTER), 255),) * 3 + (m,))
            buf = io.BytesIO()
            rgba.save(buf, format="PNG", optimize=False)
            if buf.getvalue() != p.read_bytes():
                ok = False
        if not ok:
            sys.exit("glyph assets out of date: run python tools/build_glyphs.py")
        print("glyphs up to date:", len(masks), "masks")
        return
    write_pngs(masks, assets_dir)
    write_header(masks, header_path)
    if args.sheet:
        write_sheet(masks, Path(args.sheet))
    print(f"wrote {len(masks)} masks ({len(STYLES)} styles x {len(ACTIONS)} actions) to {assets_dir} and {header_path}")


if __name__ == "__main__":
    main()
