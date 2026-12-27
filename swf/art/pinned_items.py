"""Draw the Nexus image for Pinned items (4.0): the row as it starts, every kind it can count, and
what the number's colours mean. Colours, names and limits are read from the dll's own source.

    python swf/art/pinned_items.py

Writes Release/nexus/pinned_items.png. Run package.py first so swf/build is current.
"""

import concurrent.futures
import os
import re
import tempfile

from PIL import Image, ImageDraw, ImageFont

from icons_and_colours import ROOT, U, export, rgb

OUT = os.path.join(ROOT, "Release", "nexus", "pinned_items.png")
GEORGIA = r"C:/Windows/Fonts/georgia.ttf"
GEORGIA_B = r"C:/Windows/Fonts/georgiab.ttf"
W, K = 1920, 2
BG = (13, 13, 15, 255)

src = open(os.path.join(ROOT, "plugin", "src", "PinnedItems.cpp"), encoding="utf8").read()
KINDS = [(m[0], m[1], m[2], int(m[3], 16), m[4] == "true", int(m[5]), int(m[6])) for m in re.findall(
    r'\{ "(\w+)", "([^"]+)", (?:"[^"]*"|nullptr), "(pinned_\w+)", 0x([0-9A-F]{6}), (true|false), (\d+), (\d+) \}', src)]
assert len(KINDS) == 14, len(KINDS)
head = open(os.path.join(ROOT, "plugin", "src", "Settings.h"), encoding="utf8").read()
HIGH, MEDIUM, LOW, NONE = (int(x, 16) for x in re.search(
    r"stockColors\{ 0x(\w{6}), 0x(\w{6}), 0x(\w{6}), 0x(\w{6}) \}", head).groups())
ROW_LOW = int(re.search(r"int\s+low\{ (\d+) \};\s+// iLowUpTo", head).group(1))
ROW_MEDIUM = int(re.search(r"int\s+medium\{ (\d+) \};\s+// iMediumUpTo", head).group(1))


def stock(kind, n):
    low, medium = (kind[5], kind[6]) if kind[5] else (ROW_LOW, ROW_MEDIUM)
    return NONE if n == 0 else LOW if n <= low else MEDIUM if n <= medium else HIGH


def main():
    with tempfile.TemporaryDirectory() as tmp:
        with concurrent.futures.ThreadPoolExecutor(5) as pool:
            names = ["frame_ring"] + [k[2] for k in KINDS]
            art = dict(zip(names, pool.map(lambda n: export(tmp, n), names)))

    def item(kind, n, size):
        """One item at `size` pixels for its 64 units: ring, picture at 42, number in the corner."""
        big = Image.new("RGBA", (96 * U, 80 * U), (0, 0, 0, 0))
        fr = art["frame_ring"]
        big.alpha_composite(fr, (8 * U, 4 * U))
        a = art[kind[2]].resize((42 * U, 42 * U), Image.LANCZOS)
        r, g, b, al = a.split()
        c = rgb(kind[3])
        a = Image.merge("RGBA", (r.point(lambda v: v * c[0] // 255), g.point(lambda v: v * c[1] // 255),
                                 b.point(lambda v: v * c[2] // 255), al))
        big.alpha_composite(a, (19 * U, 15 * U))
        if n == 0:  # "Fade the picture at none", on by default
            big.putalpha(big.getchannel("A").point(lambda v: v * 40 // 100))
        d = ImageDraw.Draw(big)
        d.text((74 * U, 70 * U), f"{n:,}".replace(",", ""), font=ImageFont.truetype(GEORGIA_B, 21 * U),
               fill=rgb(stock(kind, n)), anchor="rs", stroke_width=int(1.4 * U), stroke_fill=(0, 0, 0))
        return big.resize((size * 96 // 64, size * 80 // 64), Image.LANCZOS)

    H = 1130
    sheet = Image.new("RGBA", (W * K, H * K), BG)
    d = ImageDraw.Draw(sheet)

    def text(x, y, t, size, fill=(255, 255, 255), anchor="lm", bold=False):
        d.text((x * K, y * K), t, font=ImageFont.truetype(GEORGIA_B if bold else GEORGIA, size * K), fill=fill, anchor=anchor)

    def put(kind, n, cx, cy, size):
        im = item(kind, n, size * K)
        # the ring's centre is at (40, 36) of the 96 x 80 units
        sheet.alpha_composite(im, (int(cx * K - size * K * 40 / 64), int(cy * K - size * K * 36 / 64)))

    text(W / 2, 62, "Pinned items", 52, anchor="mm")
    text(W / 2, 116, "How many you've got left, without opening your inventory", 26, (175, 175, 175), "mm")

    by = {k[0]: k for k in KINDS}
    start = [("Lockpicks", 14), ("Health", 8), ("Magicka", 3), ("Stamina", 0)]
    for i, (key, n) in enumerate(start):
        put(by[key], n, W / 2 + (i - 1.5) * 190, 240, 150)

    legend = [(HIGH, f"{ROW_MEDIUM + 1} or more"), (MEDIUM, f"{ROW_LOW + 1} to {ROW_MEDIUM}"), (LOW, f"1 to {ROW_LOW}"), (NONE, "none left")]
    for i, (c, t) in enumerate(legend):
        text(W / 2 + (i - 1.5) * 190, 352, t, 24, rgb(c), "mm")
    text(W / 2, 396, "You set what low, medium and high mean, for all of them or one at a time", 22, (175, 175, 175), "mm")

    text(90, 470, "Everything it can count", 30, bold=True, fill=(240, 236, 224))
    d.line((90 * K, 498 * K, (W - 90) * K, 498 * K), fill=(90, 90, 90), width=2 * K)
    counts = {"Lockpicks": 14, "Health": 8, "Magicka": 3, "Stamina": 5, "Blood": 2, "Poisons": 6, "Resist": 4, "Cures": 1,
              "Boosts": 12, "Invisibility": 2, "Arrows": 64, "SoulGems": 9, "Torches": 3, "Gold": 1250}
    note = {"Blood": "while you're a vampire", "Arrows": "the ones you've equipped"}
    step = (W - 180) / 7
    for i, k in enumerate(KINDS):
        cx, cy = 90 + step * (i % 7 + 0.5), 590 + (i // 7) * 270
        put(k, counts[k[0]], cx, cy, 124)
        text(cx, cy + 98, k[1], 23, anchor="mm")
        sub = note.get(k[0])
        if sub:
            text(cx, cy + 128, sub, 18, (160, 160, 160), "mm")
        text(cx, cy + (156 if sub else 128), "on from the start" if k[4] else "off until you turn it on", 18,
             (120, 190, 130) if k[4] else (140, 140, 140), "mm")
    text(W / 2, 1080, "Potions are counted by what they do, so modded and home-made ones count too", 24, (200, 200, 200), "mm")
    sheet.convert("RGB").resize((W, H), Image.LANCZOS).save(OUT)
    print(OUT)


if __name__ == "__main__":
    main()
