import argparse
import ctypes
import ctypes.util
import pathlib
import struct
import sys

FIRST = 32
LAST = 126
EM = 48
LOAD_RENDER = 4
LOAD_NO_HINTING = 2

P = ctypes.c_void_p
L = ctypes.c_long


class Generic(ctypes.Structure):
    _fields_ = [("data", P), ("finalizer", P)]


class Bitmap(ctypes.Structure):
    _fields_ = [("rows", ctypes.c_uint), ("width", ctypes.c_uint), ("pitch", ctypes.c_int),
                ("buffer", ctypes.POINTER(ctypes.c_ubyte)), ("num_grays", ctypes.c_ushort),
                ("pixel_mode", ctypes.c_ubyte), ("palette_mode", ctypes.c_ubyte), ("palette", P)]


class Slot(ctypes.Structure):
    _fields_ = [("library", P), ("face", P), ("next", P), ("glyph_index", ctypes.c_uint), ("generic", Generic),
                ("metrics", L * 8), ("linear_hori_advance", L), ("linear_vert_advance", L), ("advance", L * 2),
                ("format", ctypes.c_int), ("bitmap", Bitmap), ("bitmap_left", ctypes.c_int),
                ("bitmap_top", ctypes.c_int)]


class Face(ctypes.Structure):
    _fields_ = [("num_faces", L), ("face_index", L), ("face_flags", L), ("style_flags", L), ("num_glyphs", L),
                ("family_name", ctypes.c_char_p), ("style_name", ctypes.c_char_p), ("num_fixed_sizes", ctypes.c_int),
                ("available_sizes", P), ("num_charmaps", ctypes.c_int), ("charmaps", P), ("generic", Generic),
                ("bbox", L * 4), ("units_per_em", ctypes.c_ushort), ("ascender", ctypes.c_short),
                ("descender", ctypes.c_short), ("height", ctypes.c_short), ("max_advance_width", ctypes.c_short),
                ("max_advance_height", ctypes.c_short), ("underline_position", ctypes.c_short),
                ("underline_thickness", ctypes.c_short), ("glyph", ctypes.POINTER(Slot))]


def ok(error, what):
    if error:
        sys.exit("%s failed: FreeType error %d" % (what, error))


def build(font, width, weight):
    ft = ctypes.CDLL(ctypes.util.find_library("freetype"))
    library = P()
    face = ctypes.POINTER(Face)()
    ok(ft.FT_Init_FreeType(ctypes.byref(library)), "FT_Init_FreeType")
    ok(ft.FT_New_Face(library, str(font).encode(), L(0), ctypes.byref(face)), "FT_New_Face")
    axes = (L * 2)(width * 65536, weight * 65536)
    ok(ft.FT_Set_Var_Design_Coordinates(face, 2, axes), "FT_Set_Var_Design_Coordinates")
    ok(ft.FT_Set_Pixel_Sizes(face, 0, EM), "FT_Set_Pixel_Sizes")
    table = b""
    pixels = b""
    for code in range(FIRST, LAST + 1):
        ok(ft.FT_Load_Char(face, ctypes.c_ulong(code), LOAD_RENDER | LOAD_NO_HINTING), "FT_Load_Char")
        slot = face.contents.glyph.contents
        bitmap = slot.bitmap
        table += struct.pack("<IhhHHI", len(pixels), slot.bitmap_left, slot.bitmap_top, bitmap.width, bitmap.rows,
                             slot.linear_hori_advance)
        for row in range(bitmap.rows):
            pixels += bytes(bitmap.buffer[row * bitmap.pitch:row * bitmap.pitch + bitmap.width])
    return table, pixels


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("font", type=pathlib.Path)
    parser.add_argument("licence", type=pathlib.Path)
    parser.add_argument("out", type=pathlib.Path)
    parser.add_argument("--width", type=int, default=85)
    parser.add_argument("--weight", type=int, default=600)
    args = parser.parse_args()
    table, pixels = build(args.font, args.width, args.weight)
    head = struct.pack("<4sHHII", b"RSUF", EM, LAST - FIRST + 1, 16 + len(table), len(pixels))
    args.out.write_bytes(head + table + pixels + b"\n" + args.licence.read_bytes())
    print("%s: %d glyphs, %d bytes of pixels" % (args.out, LAST - FIRST + 1, len(pixels)))


main()
