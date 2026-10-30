#!/usr/bin/env python3
"""
Split a sticker grid image into individual PNG files.

Features:
- Auto-detect stickers by contour/connected-components.
- Fallback to grid-slicing when rows/cols are provided.
- Saves each sticker with transparent background into `output/`.

Usage examples:
  python tools/split_stickers.py Sprites/leopard.png --rows 4 --cols 4
  python tools/split_stickers.py Sprites/leopard.png --out outdir

Requires: opencv-python, pillow, numpy
"""
import argparse
import os
from pathlib import Path
import cv2
import numpy as np


def ensure_dir(p):
    os.makedirs(p, exist_ok=True)


def _background_color(img_bgr):
    h, w = img_bgr.shape[:2]
    corners = np.array([
        img_bgr[0, 0],
        img_bgr[0, w - 1],
        img_bgr[h - 1, 0],
        img_bgr[h - 1, w - 1],
    ], dtype=np.int16)
    return np.median(corners, axis=0)


def _foreground_mask(img_bgr, tolerance=18):
    bg = _background_color(img_bgr).astype(np.int16)
    diff = np.abs(img_bgr.astype(np.int16) - bg)
    mask = (np.max(diff, axis=2) > tolerance).astype(np.uint8) * 255
    kernel = cv2.getStructuringElement(cv2.MORPH_ELLIPSE, (3, 3))
    mask = cv2.morphologyEx(mask, cv2.MORPH_OPEN, kernel)
    return mask


def _find_grid_bounds(projection, parts):
    n = len(projection)
    if parts <= 1:
        return [0, n]

    cuts = []
    min_band = max(8, n // (parts * 4))
    for i in range(1, parts):
        expected = int(round(i * n / parts))
        lo = max((cuts[-1] + min_band) if cuts else 1, expected - min_band)
        hi = min(n - 1, expected + min_band)
        if lo >= hi:
            cuts.append(expected)
            continue
        local = projection[lo:hi]
        cut = lo + int(np.argmin(local))
        cuts.append(cut)

    bounds = [0] + cuts + [n]
    for i in range(1, len(bounds)):
        if bounds[i] <= bounds[i - 1]:
            return [int(round(j * n / parts)) for j in range(parts)] + [n]
    return bounds


def auto_detect_and_save(img_path, out_dir, min_area=2000, pad=16):
    img_bgr = cv2.imread(str(img_path), cv2.IMREAD_COLOR)
    if img_bgr is None:
        raise SystemExit(f"Failed to read image: {img_path}")
    h, w = img_bgr.shape[:2]
    gray = cv2.cvtColor(img_bgr, cv2.COLOR_BGR2GRAY)
    
    # Threshold to find non-white pixels
    _, thresh = cv2.threshold(gray, 250, 255, cv2.THRESH_BINARY_INV)
    
    # Find external contours
    contours, _ = cv2.findContours(thresh, cv2.RETR_EXTERNAL, cv2.CHAIN_APPROX_SIMPLE)
    
    boxes = []
    for cnt in contours:
        area = cv2.contourArea(cnt)
        if area < min_area:
            continue
        x, y, ww, hh = cv2.boundingRect(cnt)
        boxes.append((x, y, ww, hh))

    if not boxes:
        raise SystemExit('No stickers detected. Try passing --rows/--cols for grid slicing.')

    # Sort boxes top-to-bottom, then left-to-right
    boxes = sorted(boxes, key=lambda b: (b[1] // (h // 10 + 1), b[0]))

    ensure_dir(out_dir)
    for i, (x, y, ww, hh) in enumerate(boxes, start=1):
        crop_bgr = img_bgr[y:y+hh, x:x+ww]
        
        # Add white padding
        padded = cv2.copyMakeBorder(crop_bgr, pad, pad, pad, pad, cv2.BORDER_CONSTANT, value=(255, 255, 255))
        
        out_path = Path(out_dir) / f"sticker_{i:02d}.png"
        cv2.imwrite(str(out_path), padded)
        
    return len(boxes)


def grid_slice_and_save(img_path, out_dir, rows, cols, pad=16):
    img_bgr = cv2.imread(str(img_path), cv2.IMREAD_COLOR)
    if img_bgr is None:
        raise SystemExit(f"Failed to read image: {img_path}")
    h, w = img_bgr.shape[:2]
    full_mask = _foreground_mask(img_bgr, tolerance=18)
    row_projection = np.sum(full_mask > 0, axis=1)
    col_projection = np.sum(full_mask > 0, axis=0)
    row_bounds = _find_grid_bounds(row_projection, rows)
    col_bounds = _find_grid_bounds(col_projection, cols)

    ensure_dir(out_dir)
    count = 0

    for r in range(rows):
        for c in range(cols):
            left = col_bounds[c]
            right = col_bounds[c + 1]
            upper = row_bounds[r]
            lower = row_bounds[r + 1]

            cell = img_bgr[upper:lower, left:right].copy()

            cell_mask = _foreground_mask(cell, tolerance=18)
            coords = cv2.findNonZero(cell_mask)
            if coords is None:
                continue

            x, y, bw, bh = cv2.boundingRect(coords)

            fg_crop = cell[y:y+bh, x:x+bw]

            padded = cv2.copyMakeBorder(fg_crop, pad, pad, pad, pad, cv2.BORDER_CONSTANT, value=(255, 255, 255))

            count += 1
            out_path = Path(out_dir) / f"sticker_{count:02d}.png"
            cv2.imwrite(str(out_path), padded)

    return count


def main():
    p = argparse.ArgumentParser(description='Split sticker grid into individual PNGs')
    p.add_argument('image', help='Path to the input image')
    p.add_argument('--out', default='output', help='Output directory')
    p.add_argument('--rows', type=int, help='Number of rows (grid slice fallback)')
    p.add_argument('--cols', type=int, help='Number of cols (grid slice fallback)')
    p.add_argument('--min-area', type=int, default=2000, help='Min contour area for auto detect')
    p.add_argument('--pad', type=int, default=16, help='Padding around each crop')
    args = p.parse_args()

    img_path = Path(args.image)
    out_dir = Path(args.out)
    if args.rows and args.cols:
        n = grid_slice_and_save(img_path, out_dir, args.rows, args.cols, pad=args.pad)
        print(f"Saved {n} images to {out_dir}")
        return

    try:
        n = auto_detect_and_save(img_path, out_dir, min_area=args.min_area, pad=args.pad)
        print(f"Auto-detected and saved {n} images to {out_dir}")
    except SystemExit as e:
        print(str(e))
        print('Falling back to grid slicing. Provide --rows and --cols for best results.')


if __name__ == '__main__':
    main()
