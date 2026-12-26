"""
    Makes the fonts of the tests of @font-face (needs fonttools and brotli) : python3 make.py
    Every character is a box as wide as its advance, so that the width of a text says which font it has.
    weights : ASCII, 0.2em wide at the weight 100 and 1em at 900 (a variable font). half : ASCII and U+0430 to U+044F, 0.5em.
"""
import os

from fontTools.fontBuilder import FontBuilder
from fontTools.pens.ttGlyphPen import TTGlyphPen
from fontTools.ttLib import TTFont
from fontTools.ttLib.tables.TupleVariation import TupleVariation


def box(width):
    pen = TTGlyphPen(None)
    pen.moveTo((0, 0))
    pen.lineTo((0, 700))
    pen.lineTo((width, 700))
    pen.lineTo((width, 0))
    pen.closePath()

    return pen.glyph()


def make(path, family, characters, light, heavy=None):
    font = FontBuilder(1000, isTTF=True)
    names = [".notdef"] + ["g%04X" % c for c in characters]

    font.setupGlyphOrder(names)
    font.setupCharacterMap({c: "g%04X" % c for c in characters})
    font.setupGlyf({name: box(light) for name in names})
    font.setupHorizontalMetrics({name: (light, 0) for name in names})
    font.setupHorizontalHeader(ascent=800, descent=-200)
    font.setupNameTable({"familyName": family, "styleName": "Regular"})
    font.setupOS2(sTypoAscender=800, sTypoDescender=-200, usWinAscent=800, usWinDescent=200, usWeightClass=400)
    font.setupPost()

    if heavy:
        more = heavy - light
        # The four points of the box, then its four phantom points (the second one is the advance)
        moves = [(0, 0), (0, 0), (more, 0), (more, 0), (0, 0), (more, 0), (0, 0), (0, 0)]

        font.setupFvar([("wght", 100, 100, 900, "Weight")], [])
        font.setupGvar({name: [TupleVariation({"wght": (0, 1, 1)}, moves)] for name in names})

    font.save(path)


os.chdir(os.path.dirname(os.path.abspath(__file__)))

ascii = list(range(0x20, 0x7F))

make("weights.ttf", "Nidium Test Weights", ascii, 200, 1000)
make("half.ttf", "Nidium Test Half", ascii + list(range(0x430, 0x450)), 500)

packed = TTFont("weights.ttf")
packed.flavor = "woff2"
packed.save("weights.woff2")
