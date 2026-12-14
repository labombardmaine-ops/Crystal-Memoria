"""Draws an overhead of a tile map file (default Content/MapData/Tidewell.txt) with Python only.

  python Tools/render_tidewell_v2.py [--map PATH] [--out layout.png] [--px 10]
                                     [--side REFERENCE.jpg --side-out draft.jpg]

Coloured tiles shaded by height, building outlines with names (from [props] Building / Manor /
Watchtower / Stable lines), spawns as small markers, a grid line every 5 tiles. With --side the
reference picture and the layout are saved side by side as one JPEG (about 1920 wide).
"""
import argparse
import os
import shlex

from PIL import Image, ImageDraw, ImageFont

COLORS = {
    "R": (122, 116, 108), "G": (106, 170, 74), "g": (128, 182, 86), "T": (74, 134, 52),
    "S": (226, 204, 150), "D": (176, 138, 92), "W": (36, 92, 160), "w": (72, 150, 196),
    "E": (34, 96, 46), "O": (140, 140, 130), "X": (230, 60, 200), "N": (92, 70, 50),
    "H": (178, 70, 52), "P": (170, 170, 168), "F": (120, 84, 44), "K": (150, 106, 60),
    "Y": (90, 230, 250), "B": (196, 140, 80), "Z": (200, 150, 90), "U": (176, 138, 92),
    "Q": (88, 86, 92), "V": (110, 84, 50), "M": (120, 96, 140),
}
MARK = {"NPC": (255, 230, 60), "Lamp": (255, 170, 40), "Sign": (255, 255, 255), "Boat": (120, 60, 30),
        "Fish": (180, 220, 255), "Animal": (255, 120, 200), "Water": (200, 240, 255), "Other": (0, 0, 0)}


def load(path):
    sec, size, terr, hgt, spawns, props = None, None, [], [], [], []
    for line in open(path, encoding="utf-8"):
        line = line.rstrip("\n")
        if not line or line.startswith("#"):
            continue
        if line.startswith("["):
            sec = line[1:-1].lower()
            continue
        if sec == "size":
            size = tuple(int(v) for v in line.split()[:2])
        elif sec == "terrain":
            terr.append(line)
        elif sec == "height":
            hgt.append([int(c) if c.isdigit() else 0 for c in line])
        elif sec == "spawns":
            p = line.split()
            spawns.append((p[0], int(p[1]), int(p[2])))
        elif sec == "props":
            p = shlex.split(line, posix=True)
            kv = dict(a.split("=", 1) for a in p[5:] if "=" in a)
            props.append((p[0], int(p[1]), int(p[2]), int(p[3]), int(p[4]), kv))
    return size, terr, hgt, spawns, props


def font(sz, bold=False):
    for name in (("arialbd.ttf" if bold else "arial.ttf"), "DejaVuSans.ttf"):
        try:
            return ImageFont.truetype(name, sz)
        except OSError:
            pass
    return ImageFont.load_default()


def label(d, xy, text, f, fill=(255, 255, 255), bg=(0, 0, 0, 170), anchor="mm"):
    box = d.textbbox(xy, text, font=f, anchor=anchor)
    d.rectangle((box[0] - 3, box[1] - 2, box[2] + 3, box[3] + 2), fill=bg)
    d.text(xy, text, font=f, fill=fill, anchor=anchor)


def render(path, px):
    (w, h), terr, hgt, spawns, props = load(path)
    img = Image.new("RGB", (w * px, h * px))
    d = ImageDraw.Draw(img, "RGBA")
    for y in range(h):
        for x in range(w):
            t = terr[y][x]
            c = COLORS.get(t, (255, 0, 255))
            k = 1.0 + 0.06 * hgt[y][x] if t not in "Ww" else 1.0
            if t in "RQ":
                k = 0.8 + 0.05 * hgt[y][x]
            c = tuple(min(255, int(v * k)) for v in c)
            d.rectangle((x * px, y * px, x * px + px - 1, y * px + px - 1), fill=c)
            if t == "E":
                d.ellipse((x * px + 1, y * px + 1, x * px + px - 2, y * px + px - 2), fill=(20, 70, 30))
            elif t == "F":
                d.rectangle((x * px + px // 3, y * px + px // 3, x * px + 2 * px // 3, y * px + 2 * px // 3), fill=(70, 46, 20))
            elif t == "V":
                for i in range(1, px, 3):
                    d.line((x * px, y * px + i, x * px + px - 1, y * px + i), fill=(80, 150, 60))
            elif t == "Z":
                for i in range(0, px, 3):
                    d.line((x * px, y * px + i, x * px + px - 1, y * px + i), fill=(120, 80, 40))
            elif t == "Y":
                d.polygon([(x * px + px // 2, y * px), (x * px + px - 1, y * px + px // 2), (x * px + px // 2, y * px + px - 1), (x * px, y * px + px // 2)], fill=(40, 120, 255))
            # Cliff edges: dark line where height drops.
            if x + 1 < w and hgt[y][x] != hgt[y][x + 1]:
                d.line(((x + 1) * px, y * px, (x + 1) * px, y * px + px), fill=(40, 30, 20), width=1)
            if y + 1 < h and hgt[y][x] != hgt[y + 1][x]:
                d.line((x * px, (y + 1) * px, x * px + px, (y + 1) * px), fill=(40, 30, 20), width=1)
    # Grid every 5 tiles, numbers along the edges.
    fs = font(max(9, px), False)
    for t in range(0, max(w, h) + 1, 5):
        a = 70 if t % 10 else 130
        if t <= w:
            d.line((t * px, 0, t * px, h * px), fill=(255, 255, 255, a), width=1)
        if t <= h:
            d.line((0, t * px, w * px, t * px), fill=(255, 255, 255, a), width=1)
    for t in range(0, max(w, h), 10):
        if t < w:
            label(d, (t * px + 2, 2), str(t), fs, anchor="la", bg=(0, 0, 0, 120))
        if t < h and t:
            label(d, (2, t * px + 2), str(t), fs, anchor="la", bg=(0, 0, 0, 120))
    # Buildings and named props.
    fl = font(max(10, int(px * 1.05)), True)
    for typ, x0, y0, x1, y1, kv in props:
        if typ in ("Building", "Manor", "Watchtower", "Stable"):
            d.rectangle((x0 * px, y0 * px, (x1 + 1) * px - 1, (y1 + 1) * px - 1), outline=(255, 255, 255), width=2)
            name = kv.get("name", typ)
            label(d, ((x0 + x1 + 1) * px / 2, (y0 + y1 + 1) * px / 2), name.replace(" & ", " &\n") if len(name) > 16 else name, fl)
        elif typ in ("Ship", "Crane", "Well", "MarketStall", "GatehouseTower", "FallenTree", "Rockslide", "ArchBridge", "Footbridge", "Trough", "OutdoorTables"):
            d.rectangle((x0 * px, y0 * px, (x1 + 1) * px - 1, (y1 + 1) * px - 1), outline=(255, 220, 0), width=2)
            if typ in ("Ship", "Crane", "Well", "FallenTree", "Rockslide", "ArchBridge", "Footbridge"):
                txt = {"Ship": "Cargo Ship (prop)", "Well": "Well", "ArchBridge": "Arch Bridge", "FallenTree": "fallen tree",
                       "Rockslide": "rockslide", "Footbridge": "Footbridge", "Crane": "crane"}[typ]
                label(d, ((x0 + x1 + 1) * px / 2, y1 * px + px * 1.6), txt, fs, fill=(255, 230, 120))
    # Area labels.
    for txt, (tx, ty) in {"Crystal Plaza": (43, 63.5), "Market": (52, 65.5), "Cargo Deck": (42, 80), "L-shaped pier": (40, 90.5),
                          "West dock": (18, 63.6), "East Gate": (75.5, 67), "Eastern Meadow Trail": (86, 44),
                          "Tunnel to Meadow": (93, 58.6), "Stream": (21, 30), "Pond": (86, 20.5), "Paddock": (68.5, 51),
                          "Veg plots": (68, 56.5), "Observatory Ridge": (24, 14.5)}.items():
        label(d, (tx * px, ty * px), txt, fs, fill=(220, 255, 220), bg=(0, 0, 0, 140))
    # Spawns.
    for name, x, y in spawns:
        cx, cy = x * px + px / 2, y * px + px / 2
        r = max(2, px // 3)
        if name.startswith("NPC_"):
            c = MARK["NPC"]
            d.ellipse((cx - r - 1, cy - r - 1, cx + r + 1, cy + r + 1), fill=c, outline=(0, 0, 0))
            role = name[4:]
            label(d, (cx, cy - px), role, font(max(8, px - 1)), fill=(255, 240, 120), bg=(0, 0, 0, 150))
        elif name == "Lamp":
            d.ellipse((cx - r, cy - r, cx + r, cy + r), fill=MARK["Lamp"], outline=(0, 0, 0))
        elif name == "Sign":
            d.rectangle((cx - r, cy - r, cx + r, cy + r), fill=MARK["Sign"], outline=(0, 0, 0))
        elif name.startswith("Boat"):
            if name == "BoatEW":
                d.rectangle((cx - 1.5 * px, cy - 0.6 * px, cx + 1.5 * px, cy + 0.6 * px), fill=MARK["Boat"])
            else:
                d.rectangle((cx - 0.6 * px, cy - 1.5 * px, cx + 0.6 * px, cy + 1.5 * px), fill=MARK["Boat"])
        elif name in ("Start", "Entry_Meadow"):
            d.ellipse((cx - r - 2, cy - r - 2, cx + r + 2, cy + r + 2), outline=(255, 0, 0), width=3)
            label(d, (cx, cy + px * 1.2), name, font(max(8, px - 1)), fill=(255, 160, 160))
        elif name in ("Cat", "Dog", "Chicken"):
            d.ellipse((cx - r, cy - r, cx + r, cy + r), fill=MARK["Animal"])
        elif name == "ChestHidden":
            d.rectangle((cx - r, cy - r, cx + r, cy + r), fill=(255, 215, 0), outline=(0, 0, 0))
        elif name == "Waterfall":
            d.rectangle((cx - r, cy - r, cx + r, cy + r), fill=MARK["Water"])
    return img


def main():
    here = os.path.dirname(os.path.abspath(__file__))
    ap = argparse.ArgumentParser()
    ap.add_argument("--map", default=os.path.join(here, "..", "Content", "MapData", "Tidewell.txt"))
    ap.add_argument("--px", type=int, default=10)
    ap.add_argument("--out")
    ap.add_argument("--side")
    ap.add_argument("--side-out")
    a = ap.parse_args()
    img = render(a.map, a.px)
    if a.out:
        img.save(a.out)
    if a.side and a.side_out:
        ref = Image.open(a.side).convert("RGB")
        hh = 930
        ref = ref.resize((int(ref.width * hh / ref.height), hh), Image.LANCZOS)
        lay = img.resize((int(img.width * hh / img.height), hh), Image.LANCZOS)
        gap, top = 20, 50
        out = Image.new("RGB", (ref.width + lay.width + gap * 3, hh + top + gap), (24, 24, 28))
        out.paste(ref, (gap, top))
        out.paste(lay, (gap * 2 + ref.width, top))
        d = ImageDraw.Draw(out)
        f = font(22, True)
        d.text((gap, 14), "Matt's map: Tidewell.jpg (100 x 100 tiles)", font=f, fill=(255, 255, 255))
        d.text((gap * 2 + ref.width, 14), "Draft layout: Content/MapData/Tidewell.txt (gen_tidewell_v2.py)", font=f, fill=(255, 255, 255))
        q = 88
        while True:
            out.save(a.side_out, quality=q, optimize=True)
            if os.path.getsize(a.side_out) < 590_000 or q <= 50:
                break
            q -= 5
        print("saved", a.side_out, out.size, os.path.getsize(a.side_out), "bytes, quality", q)


if __name__ == "__main__":
    main()
