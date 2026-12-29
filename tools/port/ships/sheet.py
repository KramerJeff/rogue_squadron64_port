import sys

from PIL import Image


def sheet(out, columns, names):
    pictures = [Image.open(n).convert("RGB") for n in names]
    wide, high = pictures[0].size
    rows = -(-len(pictures) // columns)
    page = Image.new("RGB", (wide * columns, high * rows))
    for i, picture in enumerate(pictures):
        page.paste(picture, (i % columns * wide, i // columns * high))
    page.save(out)


if __name__ == "__main__":
    sheet(sys.argv[1], int(sys.argv[2]), sys.argv[3:])
