#!/usr/bin/env python3
"""Draws the app's icon in all its sizes from tools/icon.png, and with the folder of openauto-prodigy the signs in qml/icons/ and assets/turn*.png
from its Material Symbols font (which is too large to put on the unit).  python tools/make-icons.py [folder of openauto-prodigy]. Needs pillow."""
import math
import os
import sys
from PIL import Image, ImageDraw, ImageFont, ImageOps
HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SIZES = {"app_pane": (84, 56), "icon": (84, 56), "mini": (80, 54), "tile_icon": (176, 120)}      # canvas, drawing: 68 %, as Homebrew's
INK, ON = (227, 227, 227), (234, 232, 255)                                                      # of the signs on the pages, and of those in a coloured field
SIGNS = ["straight:eb95", "left:eba6", "right:ebab", "slight-left:eba4", "slight-right:eb9a", "sharp-left:eba7", "sharp-right:ebaa", "u-left:eba1", "u-right:eba2",
         "fork-left:eba0", "fork-right:ebac", "merge:eb98", "round-left:eb99", "round-right:eba3", "ferry:e532", "there:f06e"]      # the order of aa_sign, from 1
PLAIN = ["home:e88a", "android:e859", "settings:e8b8", "log:ef42", "previous:e045", "play:e037", "pause:e034", "next:e044", "full:e5d0"]


def fit(pic, canvas, size):
    """the picture without its empty edges, its longer side `size`, in the middle: the unit scales the whole canvas"""
    pic = pic.crop(pic.getchannel("A").getbbox())
    k = size / max(pic.size)
    pic = pic.resize((round(pic.width * k), round(pic.height * k)), Image.LANCZOS)
    im = Image.new("RGBA", (canvas, canvas), (0, 0, 0, 0))
    im.alpha_composite(pic, ((canvas - pic.width) // 2, (canvas - pic.height) // 2))
    return im


def app_icon():
    pic = Image.open(os.path.join(HERE, "tools", "icon.png")).convert("RGBA")
    for name, (canvas, size) in SIZES.items():
        fit(pic, canvas, size).save(os.path.join(HERE, "assets", name + ".png"))
    fit(pic, *SIZES["tile_icon"]).save(os.path.join(HERE, "qml", "icons", "app.png"))      # for the strip above the small view


def radio_icons():
    """the signs of the page with the radio and its bar, drawn with lines: each for the night and for the day"""
    k, out = 16, os.path.join(HERE, "qml", "icons")      # a field of 32 x 32, drawn 16 times as large
    looks = {"night": ("#f4f6f9", "#8ad6ff", "#a3b2c2"), "day": ("#152a38", "#005e8a", "#486073")}      # as plane.ice in qml/main.qml
    five = [(16 + r * math.sin(i * math.pi / 5), 16.8 - r * math.cos(i * math.pi / 5)) for i in range(10) for r in ((14.5,) if i % 2 == 0 else (6.1,))]
    for look, (ink, accent, soft) in looks.items():
        def draw(name, colour, size, lines=(), width=2.4, mirror=False, filled=None):
            im = Image.new("RGBA", (32 * k, 32 * k), colour + "00")
            d = ImageDraw.Draw(im)
            if filled: d.polygon([(x * k, y * k) for x, y in filled], colour)
            for line in lines:
                p = [(x * k, y * k) for x, y in line]
                d.line(p, colour, round(width * k))
                for x, y in p: d.ellipse([x - width * k / 2, y - width * k / 2, x + width * k / 2, y + width * k / 2], colour)
            if mirror: im = ImageOps.mirror(im)
            im.resize((size, size), Image.LANCZOS).save(os.path.join(out, "radio-%s-%s.png" % (name, look)), optimize=True)
        skip = [[(6, 5), (6, 27)], [(26, 6), (11.5, 16), (26, 26), (26, 6)]]
        draw("previous", ink, 32, skip)
        draw("next", ink, 32, skip, mirror=True)
        draw("back", accent, 32, [[(20, 5), (9, 16), (20, 27)]], 3)
        draw("star", accent, 40, [five + five[:1]], 1.6, filled=five)
        draw("nostar", soft, 40, [five + five[:1]], 2)
        draw("plays", accent, 28, [[(x, 16 - h), (x, 16 + h)] for x, h in ((3, 2), (9.5, 7), (16, 12), (22.5, 6), (29, 3))], 2.6)


def main(prodigy):
    font = ImageFont.truetype(os.path.join(prodigy, "resources", "fonts", "MaterialSymbolsOutlined.ttf"), 384)
    font.set_variation_by_axes([1, 0, 48, 500])
    out = os.path.join(HERE, "qml", "icons")
    os.makedirs(out, exist_ok=True)

    big = {}

    def sign(code, colour, size, name):
        mask = Image.new("L", (384, 384), 0)
        ImageDraw.Draw(mask).text((192, 384), chr(int(code, 16)), 255, font, "ms")
        im = Image.new("RGBA", (384, 384), colour + (0,))
        im.putalpha(mask)
        big[name] = im
        im.resize((size, size), Image.LANCZOS).save(os.path.join(out, name + ".png"))
    for i, s in enumerate(SIGNS): sign(s.split(":")[1], ON, 96, "sign%d" % (i + 1))
    for name, m in (("sign6", False), ("sign7", True)):      # the font's sharp turns look like a change of lanes: a corner with its arrow pointing back
        mask = Image.new("L", (384, 384), 0)
        d = ImageDraw.Draw(mask)
        d.line([(252, 336), (252, 92), (120, 224)], 255, 32, "curve")
        d.line([(104, 128), (104, 240), (216, 240)], 255, 32, "miter")
        d.rectangle([88, 224, 119, 255], 255)
        im = Image.new("RGBA", (384, 384), ON + (0,))
        im.putalpha(ImageOps.mirror(mask) if m else mask)
        big[name] = im
        im.resize((96, 96), Image.LANCZOS).save(os.path.join(out, name + ".png"))
    for i in range(len(SIGNS)):                              # for the driver display, in the place of a cover: a full square, as nothing says how it treats what is transparent
        im = Image.new("RGB", (200, 200), (80, 80, 248))
        pic = big["sign%d" % (i + 1)].resize((150, 150), Image.LANCZOS)
        im.paste(pic, (25, 25), pic)
        im.save(os.path.join(HERE, "assets", "turn%d.png" % (i + 1)), optimize=True)
    for s in PLAIN:
        name, code = s.split(":")
        if name != "android": sign(code, INK, 56, name)
        else: sign(code, ON, 96, name + "-on")


app_icon()
radio_icons()
if len(sys.argv) > 1: main(sys.argv[1])
