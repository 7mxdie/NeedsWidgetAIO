"""Draw the Nexus images of every picture a player can pick (3.0), grouped and named exactly as
the Icons page's Picture list shows them (SettingsUI.cpp: GroupName, PictureShort), so the mod
page and the menu match.

    python swf/art/pictures_sheet.py

Exports each picture from the built swfs with FFDec, then writes Release/nexus/pictures-1.png,
pictures-2.png ... (split so no image gets too tall). Run package.py first so swf/build is current.
"""

import os
import subprocess
import tempfile

from PIL import Image, ImageDraw, ImageFont

import alternatives

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
FFDEC = r"C:\Program Files (x86)\FFDec\ffdec-cli.exe"
ICONS = os.path.join(ROOT, "swf", "build", "Interface", "NeedsWidget", "icons")
OUT = os.path.join(ROOT, "Release", "nexus")
GEORGIA = r"C:/Windows/Fonts/georgia.ttf"
GEORGIA_B = r"C:/Windows/Fonts/georgiab.ttf"
OWN = ["hunger", "cold", "fatigue", "stress", "dirt", "encumbrance", "thirst", "wetness", "vitality", "disease",
       "light", "lantern", "wounds", "injury", "vampire", "magicdebuffs", "lute", "flute", "drum", "strength", "agility",
       "intelligence", "temperature", "werewolf", "homesick", "teeth", "skooma", "drunk"]

# Kept the same as SettingsUI.cpp's GroupName and PictureShort.
NAMES = {"magicdebuffs": "Magic Debuffs", "drum": "Bard - Drum", "flute": "Bard - Flute", "lute": "Bard - Lute",
         "light": "Light Level", "lantern": "Lantern Fuel", "dirt": "Dirt and Blood"}
BETTER = {"agility_wingfoot": "Winged foot", "cold_thermometer-cold": "Cold thermometer",
          "cold_tension-snowflake": "Spiky snowflake", "dirt_empty-wood-bucket": "Empty bucket",
          "dirt_full-wood-bucket": "Full bucket", "disease_skull-with-syringe": "Skull and syringe",
          "encumbrance_weight-crush": "Crushed by a weight", "encumbrance_weight-scale": "Scales",
          "hunger_knife-fork": "Knife and fork", "intelligence_scroll-unfurled": "Open scroll",
          "light_candlebright": "Bright candle", "strength_muscle-up": "Flexed arm",
          "strength_weight-lifting-up": "Weight lifting", "temperature_thermometer-cold": "Cold thermometer",
          "temperature_thermometer-hot": "Hot thermometer", "thirst_mouth-watering": "Watering mouth",
          "thirst_round-bottom-flask": "Round flask", "vampire_fangs-circle": "Ring of fangs",
          "wetness_splash-2": "Splash (other)", "wounds_bloody-stash": "Bloody slash"}


def words(t):
    t = t.replace("_", " ").replace("-", " ")
    return t[:1].upper() + t[1:]


def group(f):
    g = f.split("_")[0]
    return NAMES.get(g, words(g))


def short(f):
    if "_" not in f:
        return "Original"
    if f in BETTER:
        return BETTER[f]
    o = words(f.split("_", 1)[1])
    return o[:-2] if len(o) > 2 and o.endswith(" 1") else o


def export(tmp, name):
    out = os.path.join(tmp, name)
    subprocess.run([FFDEC, "-format", "frame:png", "-zoom", "3", "-export", "frame", out, os.path.join(ICONS, name + ".swf")],
                   check=True, capture_output=True)
    return Image.open(os.path.join(out, "1.png")).convert("RGBA")


def wrap(d, text, font, width):
    lines, line = [], ""
    for w in text.split():
        trial = (line + " " + w).strip()
        if d.textlength(trial, font=font) <= width or not line:
            line = trial
        else:
            lines.append(line)
            line = w
    lines.append(line)
    return lines


def main():
    files = OWN + list(alternatives.ALTERNATIVES)
    files.sort(key=lambda f: (group(f).lower(), "_" in f, short(f).lower()))
    with tempfile.TemporaryDirectory() as tmp:
        art = {f: export(tmp, f) for f in files}
    groups = []
    for f in files:
        if not groups or groups[-1][0] != group(f):
            groups.append((group(f), []))
        groups[-1][1].append(f)

    W, COLS, CELL, GLYPH, MARGIN = 1920, 12, 152, 84, 60
    HEAD, ROWH = 64, 168
    head_font = ImageFont.truetype(GEORGIA_B, 30)
    name_font = ImageFont.truetype(GEORGIA, 18)
    note_font = ImageFont.truetype(GEORGIA, 22)

    def height(gs):
        return 120 + sum(HEAD + ROWH * ((len(fs) + COLS - 1) // COLS) for _, fs in gs) + 30

    # Split into images no taller than about 2600 px, at group boundaries.
    parts, cur = [], []
    for g in groups:
        if cur and height(cur + [g]) > 2600:
            parts.append(cur)
            cur = []
        cur.append(g)
    parts.append(cur)

    for pi, gs in enumerate(parts):
        img = Image.new("RGB", (W, height(gs)), (14, 14, 16))
        d = ImageDraw.Draw(img)
        d.text((MARGIN, 40), "Pictures you can pick for each icon (Icons page, Picture), as the menu names them  %d / %d" % (pi + 1, len(parts)),
               font=note_font, fill=(170, 170, 170))
        y = 110
        for title, fs in gs:
            d.text((MARGIN, y + 18), title, font=head_font, fill=(240, 236, 226))
            d.line([(MARGIN, y + HEAD - 6), (W - MARGIN, y + HEAD - 6)], fill=(70, 70, 76), width=2)
            y += HEAD
            for k, f in enumerate(fs):
                cx = MARGIN + (k % COLS) * CELL + CELL // 2
                cy = y + (k // COLS) * ROWH
                g = art[f].resize((GLYPH, GLYPH), Image.LANCZOS)
                img.paste(g, (cx - GLYPH // 2, cy + 8), g)
                for li, line in enumerate(wrap(d, short(f), name_font, CELL - 12)[:2]):
                    d.text((cx, cy + GLYPH + 22 + li * 22), line, font=name_font, fill=(200, 200, 205), anchor="mm")
            y += ROWH * ((len(fs) + COLS - 1) // COLS)
        path = os.path.join(OUT, "pictures-%d.png" % (pi + 1))
        img.save(path)
        print(path, img.size)


if __name__ == "__main__":
    main()
