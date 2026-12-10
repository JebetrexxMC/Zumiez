# Zumiez - builds the HUD icon atlas (Game/assets/ui/icons.png): 10 x 10 cells of 96 px, white on black (alpha mask).
# Status icons have an outline cell and a fill cell; the game draws the outline and the fill clipped from the bottom
# by the current level (temperature, energy, food, blood, hydration, health), like the reference HUD.
# Glyphs: Material Symbols Outlined (Apache 2.0), https://github.com/google/material-design-icons
#   python3 make_icons.py MaterialSymbolsOutlined.ttf ../../Game/assets/ui/icons.png
import sys
from PIL import Image, ImageDraw, ImageFont, ImageFilter, ImageChops

FONT = sys.argv[1] if len(sys.argv) > 1 else "MaterialSymbolsOutlined.ttf"
OUT = sys.argv[2] if len(sys.argv) > 2 else "icons.png"
CELL, COLS = 96, 10
SS = 8                       # supersampling
BIG = CELL * SS

def glyph(cp, fill=0, weight=500, scale=0.92):
    f = ImageFont.truetype(FONT, int(BIG * scale))
    f.set_variation_by_axes([fill, 0, 48, weight])
    im = Image.new("L", (BIG, BIG), 0)
    d = ImageDraw.Draw(im)
    ch = chr(cp)
    l, t, r, b = d.textbbox((0, 0), ch, font=f)
    d.text(((BIG - (r - l)) / 2 - l, (BIG - (b - t)) / 2 - t), ch, font=f, fill=255)
    return im

def stroke_of(mask, w):
    inner = mask.filter(ImageFilter.MinFilter(w | 1))
    return ImageChops.subtract(mask, inner)

def shrink(mask, w):
    return mask.filter(ImageFilter.MinFilter(w | 1))

def cross_mask():
    im = Image.new("L", (BIG, BIG), 0); d = ImageDraw.Draw(im)
    a, t = BIG * 0.12, BIG * 0.34
    c0, c1 = (BIG - t) / 2, (BIG + t) / 2
    d.rounded_rectangle([a, c0, BIG - a, c1], radius=BIG * 0.04, fill=255)
    d.rounded_rectangle([c0, a, c1, BIG - a], radius=BIG * 0.04, fill=255)
    return im

def can_mask():
    im = Image.new("L", (BIG, BIG), 0); d = ImageDraw.Draw(im)
    x0, x1, y0, y1, e = BIG * 0.24, BIG * 0.76, BIG * 0.16, BIG * 0.84, BIG * 0.09
    d.rectangle([x0, y0 + e / 2, x1, y1 - e / 2], fill=255)
    d.ellipse([x0, y1 - e, x1, y1], fill=255)
    d.ellipse([x0, y0, x1, y0 + e], fill=255)
    # label band
    lab = Image.new("L", (BIG, BIG), 0); dl = ImageDraw.Draw(lab)
    dl.rectangle([x0 + BIG * 0.03, BIG * 0.38, x1 - BIG * 0.03, BIG * 0.62], fill=255)
    rim = Image.new("L", (BIG, BIG), 0); dr = ImageDraw.Draw(rim)
    dr.ellipse([x0 + BIG * 0.04, y0 + BIG * 0.012, x1 - BIG * 0.04, y0 + e - BIG * 0.012], fill=255)
    return ImageChops.subtract(ImageChops.subtract(im, lab.point(lambda v: v // 2)), rim.point(lambda v: v // 3))

def iceaxe_mask():             # mountaineering ice axe: diagonal shaft, pick + adze head, spike
    im = Image.new("L", (BIG, BIG), 0); d = ImageDraw.Draw(im)
    w = BIG * 0.075
    d.line([(BIG * 0.30, BIG * 0.24), (BIG * 0.80, BIG * 0.88)], fill=255, width=int(w))          # shaft
    d.polygon([(BIG * 0.80, BIG * 0.88), (BIG * 0.86, BIG * 0.96), (BIG * 0.75, BIG * 0.92)], fill=255)   # spike
    # head across the top of the shaft: long curved pick to the left, flat adze to the right
    d.polygon([(BIG * 0.30, BIG * 0.16), (BIG * 0.36, BIG * 0.30), (BIG * 0.10, BIG * 0.52), (BIG * 0.06, BIG * 0.50)], fill=255)
    d.polygon([(BIG * 0.27, BIG * 0.19), (BIG * 0.36, BIG * 0.13), (BIG * 0.56, BIG * 0.07), (BIG * 0.60, BIG * 0.17), (BIG * 0.38, BIG * 0.27)], fill=255)
    d.ellipse([BIG * 0.23, BIG * 0.13, BIG * 0.39, BIG * 0.29], fill=255)
    return im

def solid_of(mask):            # fill the holes: everything the outside cannot reach
    b = mask.point(lambda v: 255 if v > 100 else 0)
    big = Image.new("L", (BIG + 2, BIG + 2), 0); big.paste(b, (1, 1))
    ImageDraw.floodfill(big, (0, 0), 128)
    out = big.crop((1, 1, BIG + 1, BIG + 1)).point(lambda v: 0 if v == 128 else 255)
    return out.filter(ImageFilter.GaussianBlur(SS * 0.4))

STROKE = int(BIG * 0.06)
cells = []
def status(base):              # outline + solid silhouette (drawn clipped from the bottom by the level)
    solid = solid_of(base)
    cells.append(stroke_of(solid, STROKE))
    cells.append(solid)

def from_fill_glyph(cp):
    return glyph(cp, fill=1, weight=400)

status(from_fill_glyph(0xe846))        # 0,1 thermometer
status(from_fill_glyph(0xea0b))        # 2,3 bolt (energy 1)
status(from_fill_glyph(0xe110))        # 4,5 apple (energy 2 / food)
status(from_fill_glyph(0xe798))        # 6,7 blood drop
status(from_fill_glyph(0xf69d))        # 8,9 bottle (hydration)
status(cross_mask())                   # 10,11 health cross
for cp, fill in [(0xe566, 1), (0xe899, 0), (0xf19c, 0), (0xe034, 1), (0xe8f4, 0), (0xf0d3, 0), (0xea21, 0), (0xe55d, 1), (0xe5d2, 0), (0xe5cd, 0)]:
    cells.append(glyph(cp, fill=fill, weight=500))   # 12 run, 13 lock, 14 backpack, 15 pause, 16 eye, 17 person, 18 group, 19 arrow, 20 menu, 21 close
cells.append(glyph(0xf69d, fill=1, weight=500))      # 22 water bottle item
cells.append(glyph(0xe110, fill=1, weight=500))      # 23 apple item
cells.append(can_mask())                              # 24 canned beans
cells.append(glyph(0xe3f3, fill=1, weight=500))      # 25 bandage
cells.append(glyph(0xe316, fill=0, weight=700))      # 26 chevron up
cells.append(glyph(0xe313, fill=0, weight=700))      # 27 chevron down
cells.append(iceaxe_mask())                           # 28 ice axe item
cells.append(glyph(0xe925, fill=1, weight=500))      # 29 hand (take)
cells.append(glyph(0xf176, fill=0, weight=500))      # 30 rain

atlas = Image.new("L", (CELL * COLS, CELL * COLS), 0)
for i, c in enumerate(cells):
    small = c.resize((CELL - 8, CELL - 8), Image.LANCZOS)
    atlas.paste(small, ((i % COLS) * CELL + 4, (i // COLS) * CELL + 4))
atlas.save(OUT)
print("icons:", len(cells), "->", OUT)
