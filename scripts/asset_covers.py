"""Original 1024x1024 cover art for the RasterBeat demo songs.

Every cover is drawn procedurally with numpy gradients and Pillow line art:
no external images, photos, fonts or official game artwork are involved.
The three covers share a visual language (night-sky gradient, glowing
horizon, geometric raster elements) while each song gets its own palette and
motif: neon grid, glass currents, signal waves.
"""

from __future__ import annotations

import math

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

from asset_common import COVERS_DIR, song_by_id

SIZE = 1024
SS = 2048  # supersampling factor 2 for anti-aliased line art
SCALE = SS / SIZE


# ---------------------------------------------------------------------------
# Drawing helpers
# ---------------------------------------------------------------------------

def _rgb(color: tuple[int, int, int]) -> np.ndarray:
    return np.array(color, dtype=np.float32) / 255.0


def _hex(value: str) -> tuple[int, int, int]:
    value = value.lstrip("#")
    return (int(value[0:2], 16), int(value[2:4], 16), int(value[4:6], 16))


def vgrad(stops: list[tuple[float, tuple[int, int, int]]]) -> np.ndarray:
    """Vertical multi-stop gradient; stops are (position 0..1, rgb)."""
    y = np.linspace(0.0, 1.0, SIZE, dtype=np.float32)[:, None]
    out = np.zeros((SIZE, SIZE, 3), dtype=np.float32)
    for i in range(len(stops) - 1):
        p0, c0 = stops[i]
        p1, c1 = stops[i + 1]
        mask = (y >= p0) & (y <= p1)
        t = np.clip((y - p0) / max(p1 - p0, 1e-6), 0.0, 1.0)
        col = _rgb(c0)[None, None, :] * (1.0 - t[..., None]) + _rgb(c1)[None, None, :] * t[..., None]
        out = np.where(mask[..., None], col, out)
    return out


def glow(base: np.ndarray, cx: float, cy: float, radius: float, color: tuple[int, int, int],
         strength: float = 1.0, power: float = 2.0) -> None:
    """Additive radial glow (in place)."""
    yy, xx = np.mgrid[0:SIZE, 0:SIZE].astype(np.float32)
    dist = np.sqrt((xx - cx) ** 2 + (yy - cy) ** 2) / max(radius, 1e-6)
    g = np.exp(-((dist * 1.7) ** power))
    base += g[..., None] * _rgb(color)[None, None, :] * strength


def vignette(base: np.ndarray, strength: float = 0.42, inner: float = 0.45) -> None:
    yy, xx = np.mgrid[0:SIZE, 0:SIZE].astype(np.float32)
    nx = (xx - SIZE / 2) / (SIZE / 2)
    ny = (yy - SIZE / 2) / (SIZE / 2)
    r = np.sqrt(nx * nx + ny * ny) / 1.4142
    v = np.clip((r - inner) / (1.0 - inner), 0.0, 1.0) ** 1.8
    base *= (1.0 - v * strength)[..., None]


def finish(base: np.ndarray, path, grain: float = 0.022, seed: int = 1) -> None:
    rng = np.random.default_rng(seed)
    noise = rng.standard_normal((SIZE, SIZE, 1)).astype(np.float32) * grain
    base = np.clip(base + noise, 0.0, 1.0)
    # Soft shoulder to avoid harsh clipping.
    base = np.where(base > 0.88, 0.88 + (base - 0.88) * 0.6, base)
    img = Image.fromarray((np.clip(base, 0.0, 1.0) * 255.0 + 0.5).astype(np.uint8), "RGB")
    path.parent.mkdir(parents=True, exist_ok=True)
    img.save(path, "PNG", optimize=True)


class Pen:
    """Pillow drawing surface in 1024-space, rendered at 2048-space for AA."""

    def __init__(self) -> None:
        self.img = Image.new("RGBA", (SS, SS), (0, 0, 0, 0))
        self.d = ImageDraw.Draw(self.img)

    def _p(self, pts):
        return [(x * SCALE, y * SCALE) for x, y in pts]

    def line(self, pts, fill, width: float = 2.0, joint: str = "curve") -> None:
        self.d.line(self._p(pts), fill=fill, width=max(1, int(round(width * SCALE))), joint=joint)

    def circle(self, cx: float, cy: float, r: float, fill=None, outline=None, width: float = 2.0) -> None:
        box = [(cx - r) * SCALE, (cy - r) * SCALE, (cx + r) * SCALE, (cy + r) * SCALE]
        self.d.ellipse(box, fill=fill, outline=outline, width=max(1, int(round(width * SCALE))))

    def rect(self, x0: float, y0: float, x1: float, y1: float, fill=None, outline=None, width: float = 2.0) -> None:
        self.d.rectangle([x0 * SCALE, y0 * SCALE, x1 * SCALE, y1 * SCALE], fill=fill, outline=outline,
                         width=max(1, int(round(width * SCALE))))

    def polygon(self, pts, fill=None, outline=None) -> None:
        self.d.polygon(self._p(pts), fill=fill, outline=outline)


def composite(base: np.ndarray, pen: Pen, blur: float = 0.0, additive: float = 0.0, opacity: float = 1.0) -> np.ndarray:
    small = pen.img.resize((SIZE, SIZE), Image.LANCZOS)
    if blur > 0.0:
        small = small.filter(ImageFilter.GaussianBlur(blur))
    arr = np.asarray(small).astype(np.float32) / 255.0
    rgb = arr[..., :3]
    a = arr[..., 3:4] * opacity
    if additive > 0.0:
        return base + rgb * a * additive
    return base * (1.0 - a) + rgb * a


def starfield(base: np.ndarray, seed: int, count: int, y_max: float, colors: list[tuple[int, int, int]]) -> None:
    rng = np.random.default_rng(seed)
    pen = Pen()
    for _ in range(count):
        x = rng.uniform(0, SIZE)
        y = rng.uniform(0, y_max)
        r = rng.uniform(0.6, 2.6) if rng.random() > 0.08 else rng.uniform(2.6, 4.0)
        color = colors[int(rng.integers(0, len(colors)))]
        alpha = int(rng.uniform(90, 235))
        pen.circle(x, y, r, fill=(*color, alpha))
    pen_glow = Pen()
    rng = np.random.default_rng(seed + 7)
    for _ in range(max(6, count // 12)):
        x = rng.uniform(0, SIZE)
        y = rng.uniform(0, y_max)
        r = rng.uniform(3.0, 6.0)
        color = colors[int(rng.integers(0, len(colors)))]
        pen_glow.circle(x, y, r, fill=(*color, 160))
    base = composite(base, pen_glow, blur=7.0, additive=0.85)
    return composite(base, pen, opacity=0.95)


# ---------------------------------------------------------------------------
# Cover 1: Neon Raster
# ---------------------------------------------------------------------------

def draw_neon_raster(path) -> None:
    horizon = 656.0
    base = vgrad(
        [
            (0.00, (6, 3, 20)),
            (0.34, (15, 6, 42)),
            (0.55, (34, 10, 64)),
            (0.63, (72, 16, 86)),
            (0.70, (28, 8, 46)),
            (1.00, (6, 3, 18)),
        ]
    )
    # Sky glows: magenta sun halo, cyan side wash, violet top.
    glow(base, 512, 490, 430, (255, 64, 150), 0.34)
    glow(base, 512, 500, 250, (255, 170, 90), 0.28)
    glow(base, 150, 380, 360, (60, 120, 255), 0.16)
    glow(base, 880, 420, 340, (170, 70, 255), 0.16)

    # Sun disc with retro horizontal cuts.
    yy, xx = np.mgrid[0:SIZE, 0:SIZE].astype(np.float32)
    sx, sy, sr = 512.0, 520.0, 178.0
    dist = np.sqrt((xx - sx) ** 2 + (yy - sy) ** 2)
    inside = np.clip((sr - dist) / 2.2, 0.0, 1.0)
    t = np.clip((yy - (sy - sr)) / (2 * sr), 0.0, 1.0)
    top = _rgb((255, 236, 150))
    mid = _rgb((255, 150, 86))
    bot = _rgb((255, 46, 130))
    sun = np.where(t[..., None] < 0.52, top * (1 - t[..., None] / 0.52) + mid * (t[..., None] / 0.52),
                  mid * (1 - (t[..., None] - 0.52) / 0.48) + bot * ((t[..., None] - 0.52) / 0.48))
    # Horizontal cut bands across the lower half of the disc.
    cut = np.zeros_like(yy)
    for i in range(8):
        cy = 548.0 + i * 15.0 + i * i * 0.9
        h = 3.0 + i * 0.8
        cut = np.maximum(cut, np.clip(1.0 - np.abs(yy - cy) / h, 0.0, 1.0))
    sun = sun * (1.0 - cut[..., None] * 0.92)
    base = base * (1.0 - inside[..., None]) + sun * inside[..., None]

    # Sun rim / halo ring.
    pen_ring = Pen()
    pen_ring.circle(sx, sy, sr + 9.0, outline=(255, 190, 150, 110), width=2.2)
    base = composite(base, pen_ring, blur=3.0, additive=0.9)

    stars = starfield(base, 1201, 150, horizon - 40, [(255, 255, 255), (150, 235, 255), (255, 150, 230)])

    # Foreground: perspective grid below the horizon.
    grid = Pen()
    vpx, vpy = 512.0, horizon
    for k in range(-11, 12):
        x_bottom = vpx + k * 108.0
        grid.line([(vpx + k * 4.5, vpy + 3.0), (x_bottom, 1040.0)], fill=(86, 236, 255, 165), width=2.4)
    for i in range(9):
        y = horizon + 15.0 + 18.0 * (1.58 ** i)
        if y > 1035:
            break
        grid.line([(0, y), (SIZE, y)], fill=(255, 90, 220, 150), width=2.2)
    base = composite(stars, grid, opacity=0.95)
    glow_grid = Pen()
    glow_grid.img = grid.img.copy()
    base = composite(base, glow_grid, blur=7.0, additive=0.75)

    # Horizon line: magenta core with cyan fringe.
    hz = Pen()
    hz.line([(0, horizon), (SIZE, horizon)], fill=(255, 170, 240, 230), width=3.0)
    hz.line([(0, horizon + 5), (SIZE, horizon + 5)], fill=(90, 235, 255, 150), width=1.6)
    base = composite(base, hz, blur=5.0, additive=1.1)
    base = composite(base, hz, additive=0.9)

    # Raster bars: short glowing equalizer strips floating above the grid.
    bars = Pen()
    rng = np.random.default_rng(77)
    for i in range(13):
        x = 96 + i * 66
        if 380 < x < 650:
            continue
        h = 26 + i * 2.0
        bars.rect(x - 8, horizon - 100 - h, x + 8, horizon - 100, fill=(255, 120, 230, 150))
    base = composite(base, bars, blur=6.0, additive=1.0)
    base = composite(base, bars, opacity=0.75)

    # Scanlines + vignette + grain.
    scan = (np.arange(SIZE) % 4 < 2).astype(np.float32)[:, None]
    base *= (1.0 - 0.055 * scan[:, :, None])
    vignette(base, 0.46, 0.42)
    finish(base, path, grain=0.02, seed=11)


# ---------------------------------------------------------------------------
# Cover 2: Glass Current
# ---------------------------------------------------------------------------

def draw_glass_current(path) -> None:
    base = vgrad(
        [
            (0.00, (3, 12, 24)),
            (0.35, (6, 30, 46)),
            (0.62, (8, 44, 60)),
            (0.82, (5, 26, 40)),
            (1.00, (2, 10, 20)),
        ]
    )
    glow(base, 640, 430, 460, (40, 200, 210), 0.34)
    glow(base, 240, 780, 360, (110, 90, 255), 0.24)
    glow(base, 820, 180, 300, (120, 240, 255), 0.18)

    stars = starfield(base, 2202, 60, 420, [(200, 255, 255), (255, 255, 255), (160, 200, 255)])

    # Fine dot grid in the upper-left quadrant.
    dots = Pen()
    for gy in range(60, 470, 42):
        for gx in range(56, 520, 42):
            dots.circle(gx, gy, 1.3, fill=(150, 240, 255, 55))
    base = composite(stars, dots, opacity=0.8)

    # Flowing "current" ribbons: layered sine curves with different phases.
    def ribbon_pts(y0: float, amp1: float, amp2: float, k1: float, k2: float, phase: float, tilt: float):
        pts = []
        for x in range(-20, SIZE + 21, 8):
            y = (y0 + tilt * (x - SIZE / 2) + amp1 * math.sin(k1 * x + phase)
                 + amp2 * math.sin(k2 * x + phase * 1.7))
            pts.append((float(x), float(y)))
        return pts

    ribbons = [
        # (y0, amp1, amp2, k1, k2, phase, tilt, color, width, alpha)
        (250, 46, 18, 0.0062, 0.0155, 0.4, 0.10, (120, 245, 240), 7.0, 150),
        (330, 60, 22, 0.0055, 0.0132, 1.9, -0.06, (170, 230, 255), 9.0, 140),
        (420, 70, 26, 0.0048, 0.0118, 3.1, 0.08, (90, 235, 225), 12.0, 130),
        (505, 78, 30, 0.0040, 0.0105, 4.4, -0.05, (140, 150, 255), 10.0, 130),
        (590, 64, 26, 0.0052, 0.0125, 5.8, 0.06, (120, 250, 235), 8.0, 120),
        (675, 52, 22, 0.0060, 0.0148, 0.9, -0.07, (200, 245, 255), 6.0, 110),
        (760, 40, 16, 0.0068, 0.0170, 2.6, 0.05, (150, 140, 255), 5.0, 100),
    ]
    for (y0, a1, a2, k1, k2, ph, tilt, color, width, alpha) in ribbons:
        pen = Pen()
        pen.line(ribbon_pts(y0, a1, a2, k1, k2, ph, tilt), fill=(*color, alpha), width=width)
        base = composite(base, pen, blur=9.0, additive=0.9)
        base = composite(base, pen, opacity=0.9)

    # Thin bright filaments riding the peaks.
    fil = Pen()
    for y0, a1, a2, k1, k2, ph, tilt in [
        (250, 46, 18, 0.0062, 0.0155, 0.4, 0.10),
        (420, 70, 26, 0.0048, 0.0118, 3.1, 0.08),
        (590, 64, 26, 0.0052, 0.0125, 5.8, 0.06),
    ]:
        fil.line(ribbon_pts(y0, a1, a2, k1, k2, ph, tilt), fill=(235, 255, 255, 120), width=1.8)
    base = composite(base, fil, blur=1.6, additive=0.8)

    # Glass lens: large translucent orb with rim light and inner caustic.
    orb = Pen()
    orb.circle(700, 392, 168, fill=(130, 245, 240, 42))
    orb.circle(700, 392, 168, outline=(215, 255, 255, 170), width=3.2)
    orb.circle(700, 392, 138, outline=(150, 230, 255, 60), width=1.6)
    orb.circle(646, 334, 52, fill=(255, 255, 255, 34))
    base = composite(base, orb, blur=10.0, additive=0.55)
    base = composite(base, orb, opacity=0.95)
    rim = Pen()
    rim.circle(700, 392, 169, outline=(230, 255, 255, 220), width=2.0)
    base = composite(base, rim, blur=4.0, additive=1.0)

    # Ripple rings radiating from the lower right.
    ripples = Pen()
    for i, r in enumerate((46, 86, 128, 172, 218, 266)):
        alpha = int(110 - i * 13)
        ripples.circle(812, 690, r, outline=(160, 250, 245, max(alpha, 20)), width=2.2 - i * 0.2)
    base = composite(base, ripples, blur=5.0, additive=0.8)
    base = composite(base, ripples, opacity=0.7)

    # Glass shards: translucent rounded quads catching the light.
    rng = np.random.default_rng(99)
    shards = Pen()
    shard_glow = Pen()
    for _ in range(9):
        cx = rng.uniform(120, 900)
        cy = rng.uniform(140, 860)
        r = rng.uniform(16, 42)
        ang = rng.uniform(0, math.pi)
        pts = []
        for k in range(4):
            a = ang + k * math.pi / 2 + rng.uniform(-0.25, 0.25)
            rr = r * rng.uniform(0.7, 1.2)
            pts.append((cx + math.cos(a) * rr * 1.5, cy + math.sin(a) * rr))
        shards.polygon(pts, fill=(170, 250, 250, 26), outline=(210, 255, 255, 80))
        shard_glow.polygon(pts, fill=(170, 250, 250, 40))
    base = composite(base, shard_glow, blur=12.0, additive=0.8)
    base = composite(base, shards, opacity=0.8)

    # Floating droplets.
    drops = Pen()
    for _ in range(26):
        x = rng.uniform(60, 960)
        y = rng.uniform(80, 940)
        r = rng.uniform(1.4, 4.6)
        drops.circle(x, y, r, fill=(220, 255, 255, int(rng.uniform(70, 170))))
    base = composite(base, drops, blur=2.0, additive=0.8)

    vignette(base, 0.48, 0.40)
    finish(base, path, grain=0.018, seed=22)


# ---------------------------------------------------------------------------
# Cover 3: Signal Horizon
# ---------------------------------------------------------------------------

def draw_signal_horizon(path) -> None:
    horizon = 700.0
    base = vgrad(
        [
            (0.00, (12, 5, 28)),
            (0.22, (32, 9, 48)),
            (0.42, (78, 20, 74)),
            (0.56, (150, 42, 84)),
            (0.64, (224, 88, 70)),
            (0.69, (255, 146, 74)),
            (0.72, (64, 22, 54)),
            (0.86, (26, 10, 36)),
            (1.00, (8, 4, 18)),
        ]
    )
    glow(base, 512, 610, 500, (255, 130, 70), 0.36)
    glow(base, 512, 640, 300, (255, 70, 110), 0.34)
    glow(base, 180, 300, 300, (120, 80, 255), 0.18)
    glow(base, 860, 300, 300, (255, 70, 160), 0.18)

    stars = starfield(base, 3203, 130, 470, [(255, 255, 255), (255, 210, 170), (190, 200, 255)])

    # Sun sitting on the horizon, cut by thin dark bands.
    yy, xx = np.mgrid[0:SIZE, 0:SIZE].astype(np.float32)
    sx, sy, sr = 512.0, 616.0, 186.0
    dist = np.sqrt((xx - sx) ** 2 + (yy - sy) ** 2)
    inside = np.clip((sr - dist) / 2.4, 0.0, 1.0)
    t = np.clip((yy - (sy - sr)) / (2 * sr), 0.0, 1.0)
    top = _rgb((255, 244, 176))
    mid = _rgb((255, 158, 78))
    bot = _rgb((255, 70, 104))
    sun = np.where(t[..., None] < 0.5, top * (1 - t[..., None] / 0.5) + mid * (t[..., None] / 0.5),
                  mid * (1 - (t[..., None] - 0.5) / 0.5) + bot * ((t[..., None] - 0.5) / 0.5))
    cut = np.zeros_like(yy)
    for i in range(9):
        cy = 640.0 + i * 13.0 + i * i * 0.7
        h = 2.6 + i * 0.7
        cut = np.maximum(cut, np.clip(1.0 - np.abs(yy - cy) / h, 0.0, 1.0))
    sun = sun * (1.0 - cut[..., None] * 0.9)
    base = stars * (1.0 - inside[..., None]) + sun * inside[..., None]

    # Signal rings emanating from the sun.
    rings = Pen()
    for i, r in enumerate((226, 276, 332, 394, 462)):
        alpha = int(120 - i * 18)
        # Upper arcs only (above the horizon).
        pts = []
        for deg in range(180, 361, 3):
            a = math.radians(deg)
            x = sx + math.cos(a) * r
            y = sy + math.sin(a) * r
            if y < horizon + 2:
                pts.append((x, y))
        if len(pts) > 2:
            rings.line(pts, fill=(255, 205, 170, max(alpha, 18)), width=2.4)
    base = composite(base, rings, blur=6.0, additive=0.8)
    base = composite(base, rings, opacity=0.6)

    # Ground silhouette below the horizon.
    ground_y = np.clip((yy - horizon) / 24.0, 0.0, 1.0)
    ground = np.zeros_like(base)
    ground[..., 0] = 18.0 / 255.0
    ground[..., 1] = 8.0 / 255.0
    ground[..., 2] = 32.0 / 255.0
    base = base * (1.0 - ground_y[..., None] * 0.88) + ground * (ground_y[..., None] * 0.88)

    # Waveform bars straddling the horizon: upper half bright, reflection below.
    rng = np.random.default_rng(4242)
    bars = Pen()
    bars_glow = Pen()
    n_bars = 45
    for i in range(n_bars):
        x = 64.0 + i * 20.0
        if 360 < x < 664:
            continue
        env = math.sin(math.pi * i / (n_bars - 1))
        h = 18.0 + env * 96.0 + 34.0 * abs(math.sin(i * 0.73 + 0.4)) + rng.uniform(-8, 12)
        hue = i / (n_bars - 1)
        # cyan -> pink -> orange along the row
        if hue < 0.5:
            u = hue / 0.5
            color = (int(90 + (255 - 90) * u), int(230 + (80 - 230) * u), int(255 + (150 - 255) * u))
        else:
            u = (hue - 0.5) / 0.5
            color = (int(255), int(80 + (150 - 80) * u), int(150 + (70 - 150) * u))
        bars.rect(x - 5.5, horizon - h * 0.62, x + 5.5, horizon + 3.0, fill=(*color, 210))
        bars_glow.rect(x - 5.5, horizon - h * 0.62, x + 5.5, horizon + 3.0, fill=(*color, 190))
        bars.rect(x - 5.5, horizon + 8.0, x + 5.5, horizon + 8.0 + h * 0.34, fill=(*color, 70))
    base = composite(base, bars_glow, blur=8.0, additive=1.0)
    base = composite(base, bars, opacity=0.92)

    # Horizon line + hot core under the sun.
    hz = Pen()
    hz.line([(0, horizon), (SIZE, horizon)], fill=(255, 236, 210, 220), width=2.6)
    hz.rect(300, horizon - 1.6, 724, horizon + 1.6, fill=(255, 250, 235, 240))
    base = composite(base, hz, blur=6.0, additive=1.2)
    base = composite(base, hz, additive=0.9)

    # Signal dots: bright points at a few bar tips and scattered in the sky.
    dots = Pen()
    rng = np.random.default_rng(505)
    for _ in range(24):
        ang = rng.uniform(math.pi * 1.06, math.pi * 1.94)
        rr = rng.uniform(240, 520)
        x = sx + math.cos(ang) * rr
        y = sy + math.sin(ang) * rr
        if 20 < x < 1004 and 20 < y < horizon:
            dots.circle(x, y, rng.uniform(1.6, 3.4), fill=(255, 235, 210, int(rng.uniform(90, 200))))
    base = composite(base, dots, blur=2.0, additive=0.9)

    # Dark ridge layers in the foreground for depth.
    ridge = Pen()
    for layer, (y0, amp, phase, color) in enumerate(
        [
            (780, 26, 0.9, (22, 10, 40, 255)),
            (856, 34, 2.4, (12, 6, 26, 255)),
            (930, 26, 4.2, (6, 3, 14, 255)),
        ]
    ):
        pts = [(0, SIZE)]
        for x in range(0, SIZE + 1, 16):
            y = y0 + amp * math.sin(x * 0.006 + phase) + amp * 0.45 * math.sin(x * 0.017 + phase * 2.0)
            pts.append((float(x), float(y)))
        pts.append((SIZE, SIZE))
        ridge.polygon(pts, fill=color)
    base = composite(base, ridge, opacity=1.0)

    vignette(base, 0.5, 0.40)
    finish(base, path, grain=0.02, seed=33)


_DRAWERS = {
    "neon-raster": draw_neon_raster,
    "glass-current": draw_glass_current,
    "signal-horizon": draw_signal_horizon,
}


def draw_cover(song_id: str) -> None:
    song = song_by_id(song_id)
    path = COVERS_DIR / f"{song_id}.png"
    _DRAWERS[song_id](path)


def write_covers() -> None:
    for song in ("neon-raster", "glass-current", "signal-horizon"):
        draw_cover(song)


if __name__ == "__main__":
    write_covers()
    print("covers written to", COVERS_DIR)
