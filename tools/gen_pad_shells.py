"""Generate hardware-accurate controller shell PNGs and normalized layout header.

Produces:
  - installer/assets/pad_shell_nintendo.png     (Switch Pro style, asymmetric sticks)
  - installer/assets/pad_shell_xbox.png         (Xbox Series/One style, asymmetric sticks)
  - installer/assets/pad_shell_playstation.png  (DualSense style, symmetric lower sticks + touchpad)
  - installer/src/pad_shell_layout.h            (single source of truth for normalized 0..1 anchors)

Requires only Pillow and NumPy. All artwork is original, trademark-free, and deterministic.
"""

from __future__ import annotations

from pathlib import Path
import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parent.parent
ASSETS = ROOT / "installer" / "assets"
LAYOUT_H = ROOT / "installer" / "src" / "pad_shell_layout.h"

W, H = 800, 520


# ---- Signed distance primitives (vectorized over H x W float32 grids)

def clamp(x: np.ndarray, lo: float = 0.0, hi: float = 1.0) -> np.ndarray:
    return np.clip(x, lo, hi)


def smoothstep(e0: float, e1: float, x: np.ndarray) -> np.ndarray:
    t = clamp((x - e0) / (e1 - e0), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def smin(a: np.ndarray, b: np.ndarray, k: float) -> np.ndarray:
    h = clamp(0.5 + 0.5 * (b - a) / k, 0.0, 1.0)
    return b * (1.0 - h) + a * h - k * h * (1.0 - h)


def smax(a: np.ndarray, b: np.ndarray, k: float) -> np.ndarray:
    return -smin(-a, -b, k)


def sd_circle(x: np.ndarray, y: np.ndarray, cx: float, cy: float, r: float) -> np.ndarray:
    return np.hypot(x - cx, y - cy) - r


def sd_rrect(x: np.ndarray, y: np.ndarray, cx: float, cy: float, hw: float, hh: float, r: float) -> np.ndarray:
    qx = np.abs(x - cx) - (hw - r)
    qy = np.abs(y - cy) - (hh - r)
    return np.hypot(np.maximum(qx, 0.0), np.maximum(qy, 0.0)) + np.minimum(np.maximum(qx, qy), 0.0) - r


def sd_capsule(x: np.ndarray, y: np.ndarray, ax: float, ay: float, bx: float, by: float, r0: float, r1: float) -> np.ndarray:
    px = x - ax
    py = y - ay
    dx = bx - ax
    dy = by - ay
    denom = dx * dx + dy * dy + 1e-9
    t = clamp((px * dx + py * dy) / denom, 0.0, 1.0)
    r = r0 + (r1 - r0) * t
    return np.hypot(px - dx * t, py - dy * t) - r


def sd_ellipse(x: np.ndarray, y: np.ndarray, cx: float, cy: float, rx: float, ry: float) -> np.ndarray:
    nx = (x - cx) / rx
    ny = (y - cy) / ry
    k = np.hypot(nx, ny)
    return (k - 1.0) * min(rx, ry)


def cov(sd: np.ndarray, aa: float = 1.25) -> np.ndarray:
    return 1.0 - smoothstep(-aa, aa, sd)


def over(dst: np.ndarray, rgb: np.ndarray, alpha: np.ndarray) -> np.ndarray:
    a = clamp(alpha, 0.0, 1.0)[..., None]
    out_a = a + dst[..., 3:4] * (1.0 - a)
    safe_a = np.maximum(out_a, 1e-6)
    out_rgb = (rgb * a + dst[..., :3] * dst[..., 3:4] * (1.0 - a)) / safe_a
    return np.concatenate([out_rgb, out_a], axis=-1)


def paint_solid(dst: np.ndarray, sd: np.ndarray, col: tuple[float, float, float], alpha: float = 1.0, aa: float = 1.25) -> np.ndarray:
    c = cov(sd, aa) * alpha
    rgb = np.broadcast_to(np.array(col, dtype=np.float32), (H, W, 3))
    return over(dst, rgb, c)


def paint_rim(dst: np.ndarray, sd: np.ndarray, width: float, col: tuple[float, float, float], alpha: float = 1.0) -> np.ndarray:
    ring = np.abs(sd + width * 0.5) - width * 0.5
    return paint_solid(dst, ring, col, alpha, aa=1.1)


def shade_body(
    x: np.ndarray,
    y: np.ndarray,
    sd_body: np.ndarray,
    top_col: tuple[float, float, float],
    bot_col: tuple[float, float, float],
    rim_alpha: float = 0.22,
    seam_mask: np.ndarray | None = None,
    seam_col: tuple[float, float, float] | None = None,
) -> np.ndarray:
    img = np.zeros((H, W, 4), dtype=np.float32)

    # Soft grounded drop shadow
    sd_sh = np.roll(sd_body, 14, axis=0)
    sh_a = (1.0 - smoothstep(-6.0, 34.0, sd_sh)) * 0.46
    img = over(img, np.zeros((H, W, 3), dtype=np.float32), sh_a)

    # Vertical gradient + subtle bevel lighting from SDF gradient
    t = clamp((y - 95.0) / 365.0, 0.0, 1.0)[..., None]
    c_top = np.array(top_col, dtype=np.float32)
    c_bot = np.array(bot_col, dtype=np.float32)
    rgb = c_top * (1.0 - t) + c_bot * t

    if seam_mask is not None and seam_col is not None:
        sm = clamp(seam_mask, 0.0, 1.0)[..., None]
        sc = np.array(seam_col, dtype=np.float32)
        rgb = rgb * (1.0 - sm) + sc * sm

    # Soft interior bevel highlight near top-left edge and subtle darkening near lower rim
    gy, gx = np.gradient(sd_body)
    glen = np.hypot(gx, gy) + 1e-5
    nx = gx / glen
    ny = gy / glen
    edge_band = np.exp(-np.maximum(-sd_body, 0.0) / 22.0) * cov(sd_body, 1.2)
    key = clamp(-nx * 0.25 - ny * 0.92, 0.0, 1.0) * edge_band
    ao = clamp(ny * 0.85, 0.0, 1.0) * edge_band
    rgb = clamp(rgb + key[..., None] * 0.11 - ao[..., None] * 0.08, 0.0, 1.0)

    img = over(img, rgb, cov(sd_body, 1.25))

    # Crisp subtle outer rim highlight (stronger on top edge)
    top_weight = clamp(1.15 - (y - 80.0) / 340.0, 0.25, 1.0)
    ring = np.abs(sd_body + 1.0) - 0.85
    rim_c = cov(ring, 1.0) * rim_alpha * top_weight
    img = over(img, np.ones((H, W, 3), dtype=np.float32), rim_c)
    return img


def draw_recessed_well(img: np.ndarray, x: np.ndarray, y: np.ndarray, cx: float, cy: float, r: float) -> np.ndarray:
    # Outer subtle chamfer rim
    sd_outer = sd_circle(x, y, cx, cy, r + 4.5)
    img = paint_solid(img, sd_outer, (0.04, 0.06, 0.09), 0.72, aa=1.4)
    # Recessed inner cavity
    sd_in = sd_circle(x, y, cx, cy, r)
    t = clamp((y - (cy - r)) / (2.0 * r), 0.0, 1.0)[..., None]
    cav = np.array((0.035, 0.048, 0.075), dtype=np.float32) * (1.0 - t) + np.array((0.075, 0.098, 0.135), dtype=np.float32) * t
    img = over(img, cav, cov(sd_in, 1.2))
    # Subtle lower-edge specular lip
    ring = np.abs(sd_outer + 0.8) - 0.75
    lip = cov(ring, 1.0) * clamp((y - cy) / (r + 5.0) * 0.8 + 0.25, 0.0, 1.0) * 0.22
    img = over(img, np.ones((H, W, 3), dtype=np.float32), lip)
    return img


def draw_face_bezel(img: np.ndarray, x: np.ndarray, y: np.ndarray, cx: float, cy: float, off: float, r: float) -> np.ndarray:
    for dx, dy in ((0.0, -off), (0.0, off), (-off, 0.0), (off, 0.0)):
        bx, by = cx + dx, cy + dy
        img = paint_solid(img, sd_circle(x, y, bx, by, r + 2.8), (0.04, 0.055, 0.085), 0.78, aa=1.2)
        img = paint_solid(img, sd_circle(x, y, bx, by, r), (0.14, 0.175, 0.235), 0.95, aa=1.1)
        img = paint_rim(img, sd_circle(x, y, bx, by, r), 1.4, (1.0, 1.0, 1.0), 0.14)
    return img


def draw_shoulders(
    img: np.ndarray,
    x: np.ndarray,
    y: np.ndarray,
    sd_body: np.ndarray,
    lb_x: float,
    rb_x: float,
    by: float,
    bw: float,
    bh: float,
    ty_off: float,
    tw: float,
    th: float,
) -> np.ndarray:
    # Triggers behind the body
    sd_lt = sd_rrect(x, y, lb_x, by - ty_off, tw, th, th * 0.55)
    sd_rt = sd_rrect(x, y, rb_x, by - ty_off, tw, th, th * 0.55)
    sd_tr = np.minimum(sd_lt, sd_rt)
    outside_body = smoothstep(-2.0, 2.0, sd_body)
    img = over(img, np.broadcast_to(np.array((0.09, 0.115, 0.16), dtype=np.float32), (H, W, 3)), cov(sd_tr, 1.2) * outside_body * 0.94)
    ring_tr = np.abs(sd_tr + 0.9) - 0.75
    img = over(img, np.ones((H, W, 3), dtype=np.float32), cov(ring_tr, 1.0) * outside_body * 0.18)

    # Bumpers hugging the upper shoulders
    sd_lb = sd_rrect(x, y, lb_x, by, bw, bh, bh * 0.72)
    sd_rb = sd_rrect(x, y, rb_x, by, bw, bh, bh * 0.72)
    sd_bm = np.minimum(sd_lb, sd_rb)
    img = over(img, np.broadcast_to(np.array((0.155, 0.195, 0.265), dtype=np.float32), (H, W, 3)), cov(sd_bm, 1.2) * outside_body * 0.96)
    ring_bm = np.abs(sd_bm + 0.9) - 0.75
    img = over(img, np.ones((H, W, 3), dtype=np.float32), cov(ring_bm, 1.0) * outside_body * 0.24)
    return img


# ---- Controller 1: Nintendo Switch Pro

def build_nintendo(x: np.ndarray, y: np.ndarray) -> tuple[np.ndarray, dict]:
    # Compact rounded center + angled Pro grips
    center = sd_rrect(x, y, 400.0, 232.0, 198.0, 108.0, 82.0)
    grip_l = sd_capsule(x, y, 224.0, 238.0, 168.0, 412.0, 62.0, 42.0)
    grip_r = sd_capsule(x, y, 576.0, 238.0, 632.0, 412.0, 62.0, 42.0)
    body = smin(center, np.minimum(grip_l, grip_r), 34.0)
    # Subtle lower center arch cutout
    arch = sd_ellipse(x, y, 400.0, 422.0, 134.0, 70.0)
    body = smax(body, -arch, 24.0)

    # Distinct darker matte grip shells separated by angled seam
    grip_zone = smoothstep(-6.0, 6.0, np.abs(x - 400.0) - (168.0 + (y - 220.0) * 0.12))
    img = shade_body(
        x, y, body,
        top_col=(0.175, 0.215, 0.290),
        bot_col=(0.100, 0.128, 0.180),
        rim_alpha=0.22,
        seam_mask=grip_zone * 0.75,
        seam_col=(0.085, 0.108, 0.155),
    )
    img = draw_shoulders(img, x, y, body, 258.0, 542.0, 128.0, 54.0, 13.0, 18.0, 42.0, 10.0)

    # Recessed stick wells (asymmetric)
    ls = (232.0, 222.0, 44.0)
    rs = (500.0, 298.0, 44.0)
    img = draw_recessed_well(img, x, y, *ls)
    img = draw_recessed_well(img, x, y, *rs)

    # Classic Nintendo cross D-Pad recess (lower-left)
    dpx, dpy = 300.0, 298.0
    sd_dv = sd_rrect(x, y, dpx, dpy, 13.5, 40.0, 4.5)
    sd_dh = sd_rrect(x, y, dpx, dpy, 40.0, 13.5, 4.5)
    sd_dp = np.minimum(sd_dv, sd_dh)
    img = paint_solid(img, sd_dp - 3.0, (0.04, 0.055, 0.085), 0.80, aa=1.3)
    img = paint_solid(img, sd_dp, (0.11, 0.14, 0.195), 0.96, aa=1.1)
    img = paint_rim(img, sd_dp, 1.3, (1.0, 1.0, 1.0), 0.14)

    # Face button cluster (upper-right)
    fx, fy, foff, fr = 568.0, 224.0, 36.0, 18.0
    img = draw_face_bezel(img, x, y, fx, fy, foff, fr)

    # Center cluster: - / + / Capture / Home (neutral ring)
    img = paint_solid(img, sd_circle(x, y, 342.0, 194.0, 11.0), (0.12, 0.15, 0.21), 0.95)
    img = paint_solid(img, sd_circle(x, y, 458.0, 194.0, 11.0), (0.12, 0.15, 0.21), 0.95)
    img = paint_solid(img, sd_rrect(x, y, 364.0, 240.0, 9.5, 9.5, 3.0), (0.10, 0.13, 0.18), 0.92)
    img = paint_rim(img, sd_circle(x, y, 364.0, 240.0, 4.5), 1.3, (0.75, 0.82, 0.92), 0.35)
    img = paint_solid(img, sd_circle(x, y, 436.0, 240.0, 12.0), (0.10, 0.13, 0.18), 0.95)
    img = paint_rim(img, sd_circle(x, y, 436.0, 240.0, 8.5), 1.6, (0.70, 0.80, 0.92), 0.36)

    layout = {
        "ls": (ls[0] / W, ls[1] / H, ls[2] / H),
        "rs": (rs[0] / W, rs[1] / H, rs[2] / H),
        "dpad": (dpx / W, dpy / H, 40.0 / H),
        "face": (fx / W, fy / H, foff / H, fr / H),
        "back": (342.0 / W, 194.0 / H),
        "start": (458.0 / W, 194.0 / H),
        "guide": (436.0 / W, 240.0 / H),
        "lb": (258.0 / W, 118.0 / H, 108.0 / W, 24.0 / H),
        "rb": (542.0 / W, 118.0 / H, 108.0 / W, 24.0 / H),
        "lt": (258.0 / W, 84.0 / H, 96.0 / W, 20.0 / H),
        "rt": (542.0 / W, 84.0 / H, 96.0 / W, 20.0 / H),
        "touch": (0.0, 0.0, 0.0, 0.0),
    }
    return img, layout


# ---- Controller 2: Xbox Series / One

def build_xbox(x: np.ndarray, y: np.ndarray) -> tuple[np.ndarray, dict]:
    # Sculpted rounded top arch + fuller contoured grips
    center = sd_rrect(x, y, 400.0, 232.0, 196.0, 112.0, 88.0)
    top_crown = sd_ellipse(x, y, 400.0, 162.0, 150.0, 62.0)
    center = smin(center, top_crown, 26.0)
    grip_l = sd_capsule(x, y, 220.0, 236.0, 162.0, 418.0, 68.0, 46.0)
    grip_r = sd_capsule(x, y, 580.0, 236.0, 638.0, 418.0, 68.0, 46.0)
    body = smin(center, np.minimum(grip_l, grip_r), 38.0)
    arch = sd_ellipse(x, y, 400.0, 428.0, 140.0, 74.0)
    body = smax(body, -arch, 26.0)

    img = shade_body(
        x, y, body,
        top_col=(0.155, 0.195, 0.265),
        bot_col=(0.088, 0.112, 0.160),
        rim_alpha=0.22,
    )
    img = draw_shoulders(img, x, y, body, 260.0, 540.0, 124.0, 56.0, 13.0, 18.0, 44.0, 10.0)

    # Asymmetric sticks
    ls = (232.0, 224.0, 44.0)
    rs = (496.0, 300.0, 44.0)
    img = draw_recessed_well(img, x, y, *ls)
    img = draw_recessed_well(img, x, y, *rs)

    # Hybrid faceted circular D-Pad dish (lower-left)
    dpx, dpy = 304.0, 300.0
    img = paint_solid(img, sd_circle(x, y, dpx, dpy, 41.0), (0.04, 0.055, 0.085), 0.82, aa=1.3)
    img = paint_solid(img, sd_circle(x, y, dpx, dpy, 36.5), (0.105, 0.135, 0.188), 0.96, aa=1.2)
    sd_dv = sd_rrect(x, y, dpx, dpy, 11.0, 33.0, 4.0)
    sd_dh = sd_rrect(x, y, dpx, dpy, 33.0, 11.0, 4.0)
    img = paint_solid(img, np.minimum(sd_dv, sd_dh), (0.145, 0.182, 0.245), 0.95, aa=1.0)
    img = paint_rim(img, sd_circle(x, y, dpx, dpy, 36.5), 1.3, (1.0, 1.0, 1.0), 0.16)

    # Face buttons (upper-right)
    fx, fy, foff, fr = 568.0, 228.0, 36.0, 18.0
    img = draw_face_bezel(img, x, y, fx, fy, foff, fr)

    # Upper-center neutral Guide ring + View / Menu buttons
    img = paint_solid(img, sd_circle(x, y, 400.0, 174.0, 22.0), (0.06, 0.08, 0.12), 0.90)
    img = paint_solid(img, sd_circle(x, y, 400.0, 174.0, 18.5), (0.14, 0.175, 0.24), 0.96)
    img = paint_rim(img, sd_circle(x, y, 400.0, 174.0, 12.5), 2.2, (0.76, 0.85, 0.96), 0.42)
    img = paint_solid(img, sd_circle(x, y, 354.0, 232.0, 11.5), (0.12, 0.15, 0.21), 0.95)
    img = paint_solid(img, sd_circle(x, y, 446.0, 232.0, 11.5), (0.12, 0.15, 0.21), 0.95)

    layout = {
        "ls": (ls[0] / W, ls[1] / H, ls[2] / H),
        "rs": (rs[0] / W, rs[1] / H, rs[2] / H),
        "dpad": (dpx / W, dpy / H, 38.0 / H),
        "face": (fx / W, fy / H, foff / H, fr / H),
        "back": (354.0 / W, 232.0 / H),
        "start": (446.0 / W, 232.0 / H),
        "guide": (400.0 / W, 174.0 / H),
        "lb": (260.0 / W, 114.0 / H, 112.0 / W, 24.0 / H),
        "rb": (540.0 / W, 114.0 / H, 112.0 / W, 24.0 / H),
        "lt": (260.0 / W, 80.0 / H, 98.0 / W, 20.0 / H),
        "rt": (540.0 / W, 80.0 / H, 98.0 / W, 20.0 / H),
        "touch": (0.0, 0.0, 0.0, 0.0),
    }
    return img, layout


# ---- Controller 3: PlayStation DualSense-Style

def build_playstation(x: np.ndarray, y: np.ndarray) -> tuple[np.ndarray, dict]:
    # Sleek tapered grips + modern two-tone shell separation
    center = sd_rrect(x, y, 400.0, 236.0, 206.0, 104.0, 74.0)
    grip_l = sd_capsule(x, y, 214.0, 240.0, 154.0, 426.0, 58.0, 34.0)
    grip_r = sd_capsule(x, y, 586.0, 240.0, 646.0, 426.0, 58.0, 34.0)
    body = smin(center, np.minimum(grip_l, grip_r), 30.0)
    arch = sd_ellipse(x, y, 400.0, 436.0, 152.0, 82.0)
    body = smax(body, -arch, 22.0)

    # Distinctive two-tone lower center U-panel
    lower_panel = sd_rrect(x, y, 400.0, 312.0, 148.0, 74.0, 56.0)
    two_tone = cov(lower_panel, 4.0)
    img = shade_body(
        x, y, body,
        top_col=(0.195, 0.238, 0.318),
        bot_col=(0.125, 0.158, 0.220),
        rim_alpha=0.25,
        seam_mask=two_tone * 0.85,
        seam_col=(0.080, 0.104, 0.150),
    )
    img = draw_shoulders(img, x, y, body, 250.0, 550.0, 130.0, 52.0, 12.5, 17.5, 40.0, 9.5)

    # Prominent central rectangular touchpad + soft cyan/ice edge light-bar accents
    tx, ty, thw, thh = 400.0, 188.0, 96.0, 46.0
    sd_tp = sd_rrect(x, y, tx, ty, thw, thh, 12.0)
    img = paint_solid(img, sd_tp - 2.5, (0.04, 0.055, 0.085), 0.85, aa=1.3)
    img = paint_solid(img, sd_tp, (0.125, 0.158, 0.218), 0.96, aa=1.1)
    img = paint_rim(img, sd_tp, 1.4, (1.0, 1.0, 1.0), 0.18)
    # Subtle side light-bar accent strips flanking the touchpad
    lb_strip = sd_rrect(x, y, tx - thw - 4.5, ty, 1.8, thh - 8.0, 1.5)
    rb_strip = sd_rrect(x, y, tx + thw + 4.5, ty, 1.8, thh - 8.0, 1.5)
    img = paint_solid(img, np.minimum(lb_strip, rb_strip), (0.42, 0.78, 1.0), 0.52, aa=1.3)

    # Create / Options slim pill buttons flanking touchpad
    img = paint_solid(img, sd_rrect(x, y, 276.0, 166.0, 6.5, 13.0, 5.5), (0.12, 0.15, 0.21), 0.95)
    img = paint_solid(img, sd_rrect(x, y, 524.0, 166.0, 6.5, 13.0, 5.5), (0.12, 0.15, 0.21), 0.95)

    # Symmetric lower sticks
    ls = (296.0, 296.0, 43.0)
    rs = (504.0, 296.0, 43.0)
    img = draw_recessed_well(img, x, y, *ls)
    img = draw_recessed_well(img, x, y, *rs)

    # Neutral center button between the symmetric sticks
    img = paint_solid(img, sd_circle(x, y, 400.0, 294.0, 13.0), (0.09, 0.115, 0.165), 0.95)
    img = paint_rim(img, sd_circle(x, y, 400.0, 294.0, 8.5), 1.6, (0.72, 0.82, 0.94), 0.36)

    # Segmented 4-way D-Pad (upper-left)
    dpx, dpy = 216.0, 224.0
    for dx, dy, hw, hh in (
        (0.0, -23.0, 11.5, 15.0),
        (0.0, 23.0, 11.5, 15.0),
        (-23.0, 0.0, 15.0, 11.5),
        (23.0, 0.0, 15.0, 11.5),
    ):
        sd_seg = sd_rrect(x, y, dpx + dx, dpy + dy, hw, hh, 4.5)
        img = paint_solid(img, sd_seg - 2.0, (0.04, 0.055, 0.085), 0.78, aa=1.1)
        img = paint_solid(img, sd_seg, (0.135, 0.172, 0.232), 0.96, aa=1.0)
        img = paint_rim(img, sd_seg, 1.1, (1.0, 1.0, 1.0), 0.14)

    # Face buttons (upper-right)
    fx, fy, foff, fr = 584.0, 224.0, 36.0, 18.0
    img = draw_face_bezel(img, x, y, fx, fy, foff, fr)

    layout = {
        "ls": (ls[0] / W, ls[1] / H, ls[2] / H),
        "rs": (rs[0] / W, rs[1] / H, rs[2] / H),
        "dpad": (dpx / W, dpy / H, 38.0 / H),
        "face": (fx / W, fy / H, foff / H, fr / H),
        "back": (276.0 / W, 166.0 / H),
        "start": (524.0 / W, 166.0 / H),
        "guide": (400.0 / W, 294.0 / H),
        "lb": (250.0 / W, 120.0 / H, 104.0 / W, 23.0 / H),
        "rb": (550.0 / W, 120.0 / H, 104.0 / W, 23.0 / H),
        "lt": (250.0 / W, 86.0 / H, 92.0 / W, 19.0 / H),
        "rt": (550.0 / W, 86.0 / H, 92.0 / W, 19.0 / H),
        "touch": ((tx - thw) / W, (ty - thh) / H, (2.0 * thw) / W, (2.0 * thh) / H),
    }
    return img, layout


def save_png(img: np.ndarray, path: Path) -> int:
    rgba = np.clip(np.rint(img * 255.0), 0, 255).astype(np.uint8)
    im = Image.fromarray(rgba, mode="RGBA")
    im.save(path, format="PNG", optimize=True, compress_level=9)
    return path.stat().st_size


def write_layout_header(layouts: dict[str, dict]) -> None:
    def fmt_shell(name: str, d: dict) -> str:
        return (
            f"    [{name}] = {{\n"
            f"        .ls_x = {d['ls'][0]:.5f}f, .ls_y = {d['ls'][1]:.5f}f, .ls_r = {d['ls'][2]:.5f}f,\n"
            f"        .rs_x = {d['rs'][0]:.5f}f, .rs_y = {d['rs'][1]:.5f}f, .rs_r = {d['rs'][2]:.5f}f,\n"
            f"        .dpad_x = {d['dpad'][0]:.5f}f, .dpad_y = {d['dpad'][1]:.5f}f, .dpad_r = {d['dpad'][2]:.5f}f,\n"
            f"        .face_x = {d['face'][0]:.5f}f, .face_y = {d['face'][1]:.5f}f, .face_off = {d['face'][2]:.5f}f, .face_r = {d['face'][3]:.5f}f,\n"
            f"        .back_x = {d['back'][0]:.5f}f, .back_y = {d['back'][1]:.5f}f,\n"
            f"        .start_x = {d['start'][0]:.5f}f, .start_y = {d['start'][1]:.5f}f,\n"
            f"        .guide_x = {d['guide'][0]:.5f}f, .guide_y = {d['guide'][1]:.5f}f,\n"
            f"        .lb_x = {d['lb'][0]:.5f}f, .lb_y = {d['lb'][1]:.5f}f, .lb_w = {d['lb'][2]:.5f}f, .lb_h = {d['lb'][3]:.5f}f,\n"
            f"        .rb_x = {d['rb'][0]:.5f}f, .rb_y = {d['rb'][1]:.5f}f, .rb_w = {d['rb'][2]:.5f}f, .rb_h = {d['rb'][3]:.5f}f,\n"
            f"        .lt_x = {d['lt'][0]:.5f}f, .lt_y = {d['lt'][1]:.5f}f, .lt_w = {d['lt'][2]:.5f}f, .lt_h = {d['lt'][3]:.5f}f,\n"
            f"        .rt_x = {d['rt'][0]:.5f}f, .rt_y = {d['rt'][1]:.5f}f, .rt_w = {d['rt'][2]:.5f}f, .rt_h = {d['rt'][3]:.5f}f,\n"
            f"        .touch_x = {d['touch'][0]:.5f}f, .touch_y = {d['touch'][1]:.5f}f, .touch_w = {d['touch'][2]:.5f}f, .touch_h = {d['touch'][3]:.5f}f,\n"
            f"    }},"
        )

    header = (
        "// Auto-generated by tools/gen_pad_shells.py. Do not edit coordinates by hand.\n"
        "// Normalized anchor coordinates (0.0..1.0 relative to the shell texture rect; radii relative to shell height).\n"
        "#pragma once\n\n"
        f"#define PAD_SHELL_TEX_W {W}\n"
        f"#define PAD_SHELL_TEX_H {H}\n"
        f"#define PAD_SHELL_ASPECT ({W}.0f / {H}.0f)\n\n"
        "typedef enum {\n"
        "    PAD_SHELL_NINTENDO = 0,\n"
        "    PAD_SHELL_XBOX = 1,\n"
        "    PAD_SHELL_PLAYSTATION = 2,\n"
        "    PAD_SHELL_COUNT = 3,\n"
        "} PadShellKind;\n\n"
        "typedef struct {\n"
        "    float ls_x, ls_y, ls_r;\n"
        "    float rs_x, rs_y, rs_r;\n"
        "    float dpad_x, dpad_y, dpad_r;\n"
        "    float face_x, face_y, face_off, face_r;\n"
        "    float back_x, back_y;\n"
        "    float start_x, start_y;\n"
        "    float guide_x, guide_y;\n"
        "    float lb_x, lb_y, lb_w, lb_h;\n"
        "    float rb_x, rb_y, rb_w, rb_h;\n"
        "    float lt_x, lt_y, lt_w, lt_h;\n"
        "    float rt_x, rt_y, rt_w, rt_h;\n"
        "    float touch_x, touch_y, touch_w, touch_h;\n"
        "} PadShellLayout;\n\n"
        "static const PadShellLayout PAD_SHELL_LAYOUTS[PAD_SHELL_COUNT] = {\n"
        + fmt_shell("PAD_SHELL_NINTENDO", layouts["nintendo"]) + "\n"
        + fmt_shell("PAD_SHELL_XBOX", layouts["xbox"]) + "\n"
        + fmt_shell("PAD_SHELL_PLAYSTATION", layouts["playstation"]) + "\n"
        "};\n"
    )
    LAYOUT_H.write_text(header, encoding="utf-8", newline="\n")


def main() -> None:
    ASSETS.mkdir(parents=True, exist_ok=True)
    yy, xx = np.mgrid[0:H, 0:W].astype(np.float32)
    xx += 0.5
    yy += 0.5

    builders = [
        ("nintendo", "pad_shell_nintendo.png", build_nintendo),
        ("xbox", "pad_shell_xbox.png", build_xbox),
        ("playstation", "pad_shell_playstation.png", build_playstation),
    ]
    layouts: dict[str, dict] = {}
    total = 0
    for key, fname, fn in builders:
        img, layout = fn(xx, yy)
        sz = save_png(img, ASSETS / fname)
        total += sz
        layouts[key] = layout
        print(f"generated {fname}: {W}x{H} ({sz:,} bytes)")

    write_layout_header(layouts)
    print(f"generated {LAYOUT_H.relative_to(ROOT)} (total PNGs: {total:,} bytes)")


if __name__ == "__main__":
    main()
