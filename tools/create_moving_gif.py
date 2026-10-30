#!/usr/bin/env python3
import argparse
import math
from pathlib import Path

from PIL import Image, ImageOps


def make_frames(sprite, frame_count=24, amplitude=8, sway=4, scale_pulse=0.03):
    sprite = sprite.convert("RGBA")
    sw, sh = sprite.size
    canvas_w = sw + 40
    canvas_h = sh + 50
    cx = (canvas_w - sw) // 2
    cy = (canvas_h - sh) // 2

    frames = []
    for i in range(frame_count):
        t = (2 * math.pi * i) / frame_count
        y_off = int(round(math.sin(t) * amplitude))
        x_off = int(round(math.sin(t * 0.75) * sway))
        scale = 1.0 + math.sin(t * 2.0) * scale_pulse

        nw = max(1, int(round(sw * scale)))
        nh = max(1, int(round(sh * scale)))
        scaled = sprite.resize((nw, nh), Image.Resampling.LANCZOS)

        frame = Image.new("RGBA", (canvas_w, canvas_h), (255, 255, 255, 255))
        px = cx + x_off - (nw - sw) // 2
        py = cy + y_off - (nh - sh) // 2
        frame.alpha_composite(scaled, (px, py))

        frames.append(frame.convert("P", palette=Image.Palette.ADAPTIVE))

    return frames


def main():
    parser = argparse.ArgumentParser(description="Create a moving GIF from a sticker image")
    parser.add_argument("image", help="Input image path (PNG/JPG)")
    parser.add_argument("--out", default="assets/moods/sticker_move.gif", help="Output GIF path")
    parser.add_argument("--frames", type=int, default=24, help="Number of frames")
    parser.add_argument("--duration", type=int, default=45, help="Frame duration in ms")
    parser.add_argument("--amplitude", type=int, default=8, help="Vertical bob amplitude")
    parser.add_argument("--sway", type=int, default=4, help="Horizontal sway amplitude")
    parser.add_argument("--pulse", type=float, default=0.03, help="Scale pulse factor")
    args = parser.parse_args()

    input_path = Path(args.image)
    output_path = Path(args.out)
    output_path.parent.mkdir(parents=True, exist_ok=True)

    sprite = Image.open(input_path)
    frames = make_frames(
        sprite,
        frame_count=args.frames,
        amplitude=args.amplitude,
        sway=args.sway,
        scale_pulse=args.pulse,
    )

    frames[0].save(
        output_path,
        save_all=True,
        append_images=frames[1:],
        optimize=False,
        duration=args.duration,
        loop=0,
        disposal=2,
    )
    print(f"Saved GIF: {output_path}")


if __name__ == "__main__":
    main()
