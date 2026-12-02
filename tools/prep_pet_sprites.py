#!/usr/bin/env python3
"""Convert the Nina mood stickers into CYD-ready pet sprites.

The source art lives in ``assets/moods/sticker_01.png`` ... ``sticker_16.png``.
Those files are RGB with a flat white background and a 16 px sticker pad.  This
tool:

  1. removes the WHITE BACKGROUND CONNECTED TO THE IMAGE BORDER (a flood fill,
     not a global colour key, so white eye highlights / belly colours survive),
  2. aligns every pose on one common canvas and scales it to the on-device pet
     box (PET_W x PET_H),
  3. re-hardens the alpha so no soft white fringe survives downscaling,
  4. keys the transparent background to MAGENTA (0xF81F) and writes an
     adaptive-palette PNG to ``data/pet/<name>.png`` for LittleFS.

The firmware decodes the PNGs with PNGdec and treats the magenta pixel as the
transparency key.  Run this whenever the mood art changes, then flash the
filesystem:

    python tools/prep_pet_sprites.py
    pio run -e esp32dev -t uploadfs

Requires Pillow (``python -m pip install pillow``).

The magenta key must not appear inside any pet silhouette.  Keep MAGENTA_RGB in
lockstep with RGB565 0xF81F in the firmware.
"""
from __future__ import annotations

import os
import sys
from collections import deque
from pathlib import Path

try:
    from PIL import Image
except ImportError:  # pragma: no cover - friendly message for a fresh machine
    sys.exit("Pillow is required: python -m pip install pillow")

# --- Output geometry (must match src/graphics/PetRenderer.h) -----------------
PET_W = 176              # sprite canvas width  (pixels)
PET_H = 216              # sprite canvas height (pixels)
BOTTOM_MARGIN = 2        # keep the contact shadow off the canvas edge

# --- Keying / scaling --------------------------------------------------------
WHITE_MIN = 205          # min(r,g,b) >= this is "paper white" (incl. antialias)
ALPHA_THRESHOLD = 110    # downscaled alpha >= this stays opaque
MAGENTA_RGB = (248, 0, 248)   # RGB888 for RGB565 0xF81F
PALETTE_COLORS = 128     # adaptive palette; plenty for the smooth shading

# Source file -> stable pose name used by the firmware.
POSES = {
    "sticker_01.png": "happy",
    "sticker_02.png": "excited",
    "sticker_03.png": "wink",
    "sticker_04.png": "cool",
    "sticker_05.png": "love",
    "sticker_06.png": "bored",
    "sticker_07.png": "sad",
    "sticker_08.png": "ko",
    "sticker_09.png": "peace",
    "sticker_10.png": "starstruck",
    "sticker_11.png": "kiss",
    "sticker_12.png": "shocked",
    "sticker_13.png": "angry",
    "sticker_14.png": "thinking",
    "sticker_15.png": "dizzy",
    "sticker_16.png": "sleepy",
}


def _background_mask(rgb: Image.Image) -> Image.Image:
    """Return an L mask: 0 = background connected to the border, 255 = art.

    A border-seeded 4-way flood fill over "paper white" pixels keeps interior
    white areas (eye highlights, the pale belly) opaque.
    """
    w, h = rgb.size
    px = rgb.load()
    white = bytearray(w * h)
    for y in range(h):
        row = y * w
        for x in range(w):
            r, g, b = px[x, y]
            if r >= WHITE_MIN and g >= WHITE_MIN and b >= WHITE_MIN:
                white[row + x] = 1

    seen = bytearray(w * h)
    dq: deque[tuple[int, int]] = deque()

    def seed(x: int, y: int) -> None:
        i = y * w + x
        if white[i] and not seen[i]:
            seen[i] = 1
            dq.append((x, y))

    for x in range(w):
        seed(x, 0)
        seed(x, h - 1)
    for y in range(h):
        seed(0, y)
        seed(w - 1, y)

    while dq:
        x, y = dq.popleft()
        if x > 0:
            seed(x - 1, y)
        if x + 1 < w:
            seed(x + 1, y)
        if y > 0:
            seed(x, y - 1)
        if y + 1 < h:
            seed(x, y + 1)

    # Remove enclosed "paper white" islands in the lower quarter.  Each pose has
    # a white wedge between the legs that the feet close off from the border; it
    # is paper, not fur.  Eye highlights / muzzle are higher up and stay opaque.
    cut = int(h * 0.75)
    visited = bytearray(w * h)
    for y0 in range(cut, h):
        for x0 in range(w):
            i0 = y0 * w + x0
            if not white[i0] or seen[i0] or visited[i0]:
                continue
            stack = [(x0, y0)]
            visited[i0] = 1
            while stack:
                cx, cy = stack.pop()
                seen[cy * w + cx] = 1          # treat as background
                for nx, ny in ((cx - 1, cy), (cx + 1, cy), (cx, cy - 1), (cx, cy + 1)):
                    if 0 <= nx < w and 0 <= ny < h:
                        ni = ny * w + nx
                        if white[ni] and not seen[ni] and not visited[ni]:
                            visited[ni] = 1
                            stack.append((nx, ny))

    mask = Image.new("L", (w, h), 255)
    mp = mask.load()
    for y in range(h):
        row = y * w
        for x in range(w):
            if seen[row + x]:
                mp[x, y] = 0
    return mask


def _largest_component(alpha: Image.Image) -> Image.Image:
    """Keep only the largest 8-connected blob.

    The sleepy pose carries detached "Zzz" glyphs.  For a blink frame we want
    the closed eyes without the sleep symbols, so the blink asset is the sleepy
    art with everything but the pet's body removed.
    """
    w, h = alpha.size
    src = alpha.load()
    seen = bytearray(w * h)
    best: list[tuple[int, int]] = []
    for y in range(h):
        for x in range(w):
            if src[x, y] < ALPHA_THRESHOLD or seen[y * w + x]:
                continue
            blob: list[tuple[int, int]] = []
            stack = [(x, y)]
            seen[y * w + x] = 1
            while stack:
                cx, cy = stack.pop()
                blob.append((cx, cy))
                for nx, ny in ((cx - 1, cy), (cx + 1, cy), (cx, cy - 1), (cx, cy + 1),
                               (cx - 1, cy - 1), (cx + 1, cy - 1),
                               (cx - 1, cy + 1), (cx + 1, cy + 1)):
                    if 0 <= nx < w and 0 <= ny < h and not seen[ny * w + nx] \
                            and src[nx, ny] >= ALPHA_THRESHOLD:
                        seen[ny * w + nx] = 1
                        stack.append((nx, ny))
            if len(blob) > len(best):
                best = blob

    out = Image.new("L", (w, h), 0)
    dst = out.load()
    for x, y in best:
        dst[x, y] = 255
    return out


def _keyed_canvas(crop: Image.Image) -> Image.Image:
    """Fit the cropped RGBA art into the fixed PET_W x PET_H magenta canvas."""
    fit_h = PET_H - BOTTOM_MARGIN
    scale = fit_h / crop.height
    nw = max(1, round(crop.width * scale))
    nh = fit_h
    if nw > PET_W:
        nw = PET_W
        nh = max(1, round(crop.height * (PET_W / crop.width)))

    small = crop.resize((nw, nh), Image.LANCZOS)
    small.putalpha(small.getchannel("A").point(
        lambda p: 255 if p >= ALPHA_THRESHOLD else 0))

    canvas = Image.new("RGB", (PET_W, PET_H), MAGENTA_RGB)
    x = (PET_W - nw) // 2
    y = PET_H - BOTTOM_MARGIN - nh
    canvas.paste(small, (x, y), small)
    return canvas


def _save_sprite(canvas: Image.Image, dst: Path) -> None:
    # Palette PNG is ~4x smaller than true-colour; PNGdec handles indexed PNGs.
    # dither=NONE is load-bearing: dithering scatters the magenta key.
    canvas.convert("P", palette=Image.ADAPTIVE, colors=PALETTE_COLORS,
                   dither=Image.NONE).save(dst, optimize=True)


def prep_one(src: Path, dst: Path, body_only: bool = False) -> tuple[int, int]:
    rgb = Image.open(src).convert("RGB")
    alpha = _background_mask(rgb)
    if body_only:
        alpha = _largest_component(alpha)
    rgba = rgb.convert("RGBA")
    rgba.putalpha(alpha)

    bbox = rgba.getchannel("A").getbbox()
    if bbox is None:
        raise SystemExit(f"{src} is empty after background removal")
    crop = rgba.crop(bbox)
    _save_sprite(_keyed_canvas(crop), dst)
    return crop.size


def main() -> None:
    root = Path(__file__).resolve().parent.parent
    src_dir = root / "assets" / "moods"
    out_dir = root / "data" / "pet"
    out_dir.mkdir(parents=True, exist_ok=True)

    total = 0
    print(f"Preparing pet sprites ({PET_W}x{PET_H}) -> {out_dir}")
    for filename, pose in POSES.items():
        src = src_dir / filename
        if not src.exists():
            print(f"  !! missing {src}")
            continue
        dst = out_dir / f"{pose}.png"
        crop_w, crop_h = prep_one(src, dst)
        size = dst.stat().st_size
        total += size
        print(f"  {pose:<10} {crop_w:>3}x{crop_h:<3} -> {dst.name:<12} {size:>7,} B")

    # Blink = sleepy without the detached Zzz glyphs.
    blink_src = src_dir / "sticker_16.png"
    if blink_src.exists():
        blink_dst = out_dir / "blink.png"
        prep_one(blink_src, blink_dst, body_only=True)
        size = blink_dst.stat().st_size
        total += size
        print(f"  {'blink':<10} {'':>7}      -> {blink_dst.name:<12} {size:>7,} B")

    print(f"  {'TOTAL':<10} {total:>7,} B")
    if total > 1_500_000:
        sys.exit("  !! over the default LittleFS budget")


if __name__ == "__main__":
    os.chdir(Path(__file__).resolve().parent.parent)
    main()
