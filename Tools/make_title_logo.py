"""Cuts the game logo (Docs/Images/logo.jpg) out of its dark background for the title screen.

Writes Docs/Images/logo_title.png with transparency; cm_setup.py imports it as /Game/UI/T_Logo.
Usage: python Tools/make_title_logo.py
"""
import os
import numpy as np
from PIL import Image, ImageFilter

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
src = Image.open(os.path.join(ROOT, "Docs", "Images", "logo.jpg")).convert("RGB")
a = np.asarray(src).astype(np.float32) / 255.0

# The background is a soft navy vignette: estimate it per pixel by heavily blurring a version
# with the bright logo replaced by the border color.
border = np.concatenate([a[:8].reshape(-1, 3), a[-8:].reshape(-1, 3), a[:, :8].reshape(-1, 3), a[:, -8:].reshape(-1, 3)])
bg_color = np.median(border, axis=0)
bright = a.max(axis=2)
masked = a.copy()
masked[bright > bg_color.max() + 0.08] = bg_color
bg = np.asarray(Image.fromarray((masked * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(40))).astype(np.float32) / 255.0

# Alpha from how far a pixel is from the background; un-premultiply the color against it.
diff = np.abs(a - bg).max(axis=2)
alpha = np.clip((diff - 0.035) / 0.22, 0.0, 1.0)
alpha = alpha ** 0.8
safe = np.maximum(alpha, 1e-3)[..., None]
rgb = np.clip((a - bg * (1.0 - alpha[..., None])) / safe, 0.0, 1.0)
# Faint pixels: un-premultiplying amplifies JPEG noise, so fade back to the original color there.
k = np.clip(alpha / 0.35, 0.0, 1.0)[..., None]
rgb = rgb * k + np.clip(a * 1.6, 0.0, 1.0) * (1.0 - k)
out = np.dstack([rgb, alpha])
img = Image.fromarray((out * 255).astype(np.uint8), "RGBA")
box = img.getchannel("A").point(lambda v: 255 if v > 24 else 0).getbbox()
if box:
    pad = 16
    img = img.crop((max(0, box[0] - pad), max(0, box[1] - pad), min(img.width, box[2] + pad), min(img.height, box[3] + pad)))
img.save(os.path.join(ROOT, "Docs", "Images", "logo_title.png"))
print("wrote Docs/Images/logo_title.png", img.size)
