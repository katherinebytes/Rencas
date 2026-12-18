"""Build the RNU1 interface at the end of an otherwise unchanged RNG3 pack."""
import struct

import numpy as np
from PIL import Image, ImageDraw, ImageFont

from pixels import GLYPHS, cell

SCREEN = (384, 216)
FOOTER = struct.Struct(">4s5I")


def rgb565(image):
    pixels = np.asarray(image.convert("RGB"), dtype=np.uint16)
    r, g, b = pixels.transpose(2, 0, 1)
    return (((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)).astype(">u2").tobytes()


def menus(gui):
    base = Image.open(gui / "main_menu.png").convert("RGBA")
    overlay = Image.open(gui / "overlay/main_menu.png").convert("RGBA")
    # Rescale the subtitle separately so the lettering survives at 384px.
    subtitle = overlay.crop((316, 193, 949, 223)).resize((240, 12), Image.Resampling.LANCZOS)
    ImageDraw.Draw(overlay).rectangle((305, 185, 1000, 225), fill=(0, 0, 0, 0))
    title = Image.alpha_composite(base, overlay).resize(SCREEN, Image.Resampling.LANCZOS)
    subtitle.putalpha(subtitle.getchannel("A").point(lambda a: min(255, a * 2)))
    shadow = Image.new("RGBA", subtitle.size)
    shadow.putalpha(subtitle.getchannel("A").point(lambda a: a * 3 // 5))
    title.alpha_composite(shadow, (96, 59))
    title.alpha_composite(subtitle, (95, 58))

    game = Image.open(gui / "game_menu.png").convert("RGBA")
    game.alpha_composite(Image.open(gui / "overlay/game_menu.png").convert("RGBA"))
    game = game.convert("RGB").resize(SCREEN, Image.Resampling.LANCZOS)
    # Match the original calculator palette, expanded here for a direct VRAM read.
    game = game.quantize(256, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE)
    return rgb565(title), rgb565(game)


def fonts(path):
    font = ImageFont.truetype(str(path), 12)
    normal, compact = bytearray(), bytearray()
    for code in sorted(GLYPHS):
        glyph = Image.new("1", (8, 14))
        ImageDraw.Draw(glyph).text((0, -1), chr(code), font=font, fill=1)
        normal.extend(glyph.tobytes())
        compact.extend(cell(GLYPHS[code]))
    return bytes(normal + compact)


def snow(root):
    def mask(name, scale=1):
        image = Image.open(root / (name + ".png")).convert("RGBA")
        size = max(1, round(27 * .3 * scale))
        image = image.resize((size, size), Image.Resampling.LANCZOS)
        alpha = image.getchannel("A").point(lambda v: round(v * scale))
        canvas = Image.new("L", (8, 8))
        canvas.paste(alpha, ((8 - size) // 2, (8 - size) // 2))
        return canvas.crop((2, 2, 6, 6)).tobytes()

    names = ("snow1", "snow2", "snowpink1", "redsnow1", "redsnow2")
    return (b"".join(mask(name) for name in names)
            + b"".join(mask("snow2", 1 - i * .1) for i in range(10)))


def checksum(data):
    value = 2166136261
    for byte in data:
        value = ((value ^ byte) * 16777619) & 0xffffffff
    return value


def append_interface(pack, data):
    images = data / "images"
    title, game = menus(images / "gui")
    tables = fonts(data / "ZATO_arch/cour.ttf") + snow(images / "images/sprites/snow")
    # The 509 image offsets, IDs, encoded streams and the legacy index stay intact.
    # Both full-screen reads start on a word boundary, even for odd-sized archives.
    with pack.open("ab") as out:
        out.write(bytes(-out.tell() % 4))
        offset = out.tell()
        for block in (title, game, tables):
            out.write(block)
        out.write(FOOTER.pack(b"RNU1", offset, len(GLYPHS),
                              checksum(title), checksum(game), checksum(tables)))
