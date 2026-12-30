# /// script
# requires-python = ">=3.11"
# dependencies = ["pillow", "numpy"]
# ///
"""Remove solid chroma-green background with edge feathering and despill."""

from __future__ import annotations

import sys
from pathlib import Path

import numpy as np
from PIL import Image


def chroma_key_image(src: Path, dst: Path) -> None:
    """Convert chroma-green background pixels to clean alpha with despill."""
    img = Image.open(src).convert("RGBA")
    arr = np.array(img, dtype=np.float32)
    r = arr[:, :, 0]
    g = arr[:, :, 1]
    b = arr[:, :, 2]

    # Excess green relative to max(r, b)
    max_rb = np.maximum(r, b)
    green_dom = g - max_rb

    # Smooth alpha transition between background green and character edges
    lo = 28.0
    hi = 88.0
    bg_mask = np.clip((green_dom - lo) / (hi - lo), 0.0, 1.0)
    alpha = (1.0 - bg_mask) * 255.0

    # Also suppress dark-ish green halos near edges via despill
    spill_mask = np.clip((green_dom - 6.0) / 48.0, 0.0, 1.0)
    g_clean = np.minimum(g, max_rb + 6.0)
    arr[:, :, 1] = g * (1.0 - spill_mask) + g_clean * spill_mask
    arr[:, :, 3] = np.minimum(arr[:, :, 3], alpha)

    # Zero out RGB on completely transparent pixels to avoid bleeding in linear filter
    zero = arr[:, :, 3] < 2.0
    arr[zero, 0] = 0.0
    arr[zero, 1] = 0.0
    arr[zero, 2] = 0.0
    arr[zero, 3] = 0.0

    # Trim transparent horizontal/top border, keeping bottom flush for standing portraits
    ys, xs = np.where(arr[:, :, 3] > 16.0)
    if len(ys) > 0 and len(xs) > 0:
        pad = 12
        x0 = max(0, int(xs.min()) - pad)
        x1 = min(arr.shape[1], int(xs.max()) + pad)
        y0 = max(0, int(ys.min()) - pad)
        y1 = min(arr.shape[0], int(ys.max()) + 2)
        arr = arr[y0:y1, x0:x1]

    out = Image.fromarray(np.clip(arr, 0, 255).astype(np.uint8), mode="RGBA")
    dst.parent.mkdir(parents=True, exist_ok=True)
    out.save(dst, "PNG")


def main(argv: list[str]) -> int:
    if len(argv) != 3:
        print("usage: chroma_key.py <input> <output.png>", file=sys.stderr)
        return 2
    chroma_key_image(Path(argv[1]), Path(argv[2]))
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv))
