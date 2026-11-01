#!/usr/bin/env python3
"""Lifts the darks of a texture (keeping hues): out luminance = in ** gamma, colours scaled to match.

    python3 tools/regrade_texture.py <in.png> <out.png> [gamma]

Used on the S600's interior, which the model ships almost black (median pixel 0.04).
Needs ffmpeg and numpy.
"""
import subprocess
import sys

import numpy as np


def read(path):
    probe = subprocess.run(["ffprobe", "-v", "error", "-select_streams", "v:0", "-show_entries", "stream=width,height",
                            "-of", "csv=p=0", path], capture_output=True, text=True, check=True).stdout.strip().split(",")
    w, h = int(probe[0]), int(probe[1])
    raw = subprocess.run(["ffmpeg", "-v", "quiet", "-i", path, "-f", "rawvideo", "-pix_fmt", "rgba", "-"], capture_output=True, check=True).stdout
    return np.frombuffer(raw, np.uint8).reshape(h, w, 4).astype(np.float64) / 255.0, w, h


def write(path, image, w, h):
    data = (np.clip(image, 0, 1) * 255 + 0.5).astype(np.uint8).tobytes()
    subprocess.run(["ffmpeg", "-v", "quiet", "-y", "-f", "rawvideo", "-pix_fmt", "rgba", "-s", f"{w}x{h}", "-i", "-", path], input=data, check=True)


if __name__ == "__main__":
    source, target = sys.argv[1], sys.argv[2]
    gamma = float(sys.argv[3]) if len(sys.argv) > 3 else 0.65
    image, w, h = read(source)
    rgb = image[..., :3]
    luminance = rgb @ np.array([0.2126, 0.7152, 0.0722])
    scale = np.where(luminance > 1e-4, luminance ** gamma / np.maximum(luminance, 1e-4), 1.0)
    image[..., :3] = rgb * scale[..., None]
    write(target, image, w, h)
    print(f"median luminance {np.median(luminance):.3f} -> {np.median(luminance ** gamma):.3f}")
