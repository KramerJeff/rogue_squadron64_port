from pathlib import Path

from PIL import Image, ImageDraw, ImageFilter, ImageFont

SIZE = (1920, 1080)
WHITE = (255, 255, 255, 255)
AMBER = (255, 176, 46, 255)
SAND = (255, 214, 150, 255)
SILVER = (225, 225, 225, 255)
GREY = (200, 200, 200, 255)
FONTS = ('/mnt/c/Windows/Fonts/bahnschrift.ttf', 'C:/Windows/Fonts/bahnschrift.ttf',
         '/usr/share/fonts/truetype/dejavu/DejaVuSansCondensed-Bold.ttf')
WIDEST = 1700


def font(size, style='Bold SemiCondensed'):
    for path in FONTS:
        if Path(path).exists():
            found = ImageFont.truetype(path, size)
            if 'bahnschrift' in path:
                found.set_variation_by_name(style)
            return found
    raise SystemExit('no font for the captions: need Bahnschrift or DejaVu Sans')


def blank():
    image = Image.new('RGBA', SIZE, (0, 0, 0, 0))
    return image, ImageDraw.Draw(image)


def width(draw, text, face, gap):
    return sum(draw.textlength(c, font=face) + gap for c in text) - gap


def write(draw, x, y, text, face, colour, gap):
    for c in text:
        draw.text((x, y), c, font=face, fill=colour)
        x += draw.textlength(c, font=face) + gap


def fitted(draw, text, size, gap, most=WIDEST, style='Bold SemiCondensed'):
    while size > 20 and width(draw, text, font(size, style), gap) > most:
        size -= 2
    return font(size, style)


def centre(draw, y, text, size, colour, gap, style='Bold SemiCondensed', middle=960, most=WIDEST):
    face = fitted(draw, text, size, gap, most, style)
    write(draw, middle - width(draw, text, face, gap) / 2, y, text, face, colour, gap)


def shaded(text, path):
    alpha = text.split()[3]
    wide, near = (Image.new('RGBA', SIZE, (0, 0, 0, 0)) for _ in range(2))
    wide.putalpha(alpha.filter(ImageFilter.GaussianBlur(14)).point(lambda v: min(255, int(v * 1.5))))
    near.putalpha(alpha.filter(ImageFilter.GaussianBlur(3)))
    Image.alpha_composite(Image.alpha_composite(wide, near), text).save(path)


def caption(path, head, sub=''):
    image, draw = blank()
    draw.rectangle((110, 846, 118, 838 + (150 if sub else 88)), fill=AMBER)
    write(draw, 144, 832, head, fitted(draw, head, 84, 3), WHITE, 3)
    if sub:
        write(draw, 146, 940, sub, fitted(draw, sub, 36, 2, style='SemiBold'), SAND, 2)
    shaded(image, path)


def label(path, text, colour, right):
    image, draw = blank()
    face = fitted(draw, text, 40, 3, 850)
    write(draw, 1850 - width(draw, text, face, 3) if right else 70, 52, text, face, colour, 3)
    shaded(image, path)


def place(path, text):
    image, draw = blank()
    draw.rectangle((110, 960, 114, 1004), fill=AMBER)
    write(draw, 134, 956, text, fitted(draw, text, 44, 8, style='SemiBold'), WHITE, 8)
    shaded(image, path)


def before(path, text):
    image, draw = blank()
    centre(draw, 960, text, 58, WHITE, 10, 'Bold')
    shaded(image, path)


def title(path, head, sub=''):
    image, draw = blank()
    centre(draw, 790, head, 132, WHITE, 8)
    centre(draw, 938, sub, 50, AMBER, 14, 'SemiBold')
    shaded(image, path)


def card(path, head, sub, lines, notes):
    image, draw = blank()
    centre(draw, 330, head, 150, WHITE, 8)
    centre(draw, 500, sub, 54, AMBER, 16, 'SemiBold')
    for i, line in enumerate(lines):
        centre(draw, 640 + i * 60, line, 40, WHITE, 4, 'SemiBold')
    for i, note in enumerate(notes):
        centre(draw, 950 - 50 * (len(notes) - 1 - i), note, 29, SILVER, 1, 'Regular')
    shaded(image, path)


def side_by_side(path, name, old, new):
    image, draw = blank()
    for text, middle, colour in ((old, 480, SILVER), (new, 1440, AMBER)):
        centre(draw, 56, text, 42, colour, 4, middle=middle, most=880)
    if name:
        face = fitted(draw, name, 84, 6)
        half = width(draw, name, face, 6) / 2
        draw.rounded_rectangle((916 - half, 916, 1004 + half, 1032), 10, fill=(10, 11, 14, 235))
        draw.rectangle((916 - half, 1026, 1004 + half, 1032), fill=AMBER)
        write(draw, 960 - half, 922, name, face, WHITE, 6)
    shaded(image, path)


def two_screens(path, head, sub):
    image, draw = blank()
    draw.rectangle((110, 396, 118, 690), fill=AMBER)
    write(draw, 146, 386, head, fitted(draw, head, 92, 3, 660), WHITE, 3)
    row, y = '', 510
    face = font(36, 'SemiBold')
    for word in sub.split():
        if width(draw, f'{row} {word}', face, 2) > 640:
            write(draw, 148, y, row, face, SAND, 2)
            row, y = '', y + 50
        row = f'{row} {word}'.strip()
    write(draw, 148, y, row, face, SAND, 2)
    shaded(image, path)


def device(path):
    big = Image.new('RGBA', (SIZE[0] * 2, SIZE[1] * 2), (0, 0, 0, 0))
    draw = ImageDraw.Draw(big)

    def box(x0, y0, x1, y1, corner, **colours):
        draw.rounded_rectangle((x0 * 2, y0 * 2, x1 * 2, y1 * 2), corner * 2, **colours)

    def disc(x, y, radius, **colours):
        draw.ellipse(((x - radius) * 2, (y - radius) * 2, (x + radius) * 2, (y + radius) * 2), **colours)

    for top, foot in ((18, 546), (556, 1062)):
        box(850, top, 1826, foot, 34, fill=(28, 29, 33, 255), outline=(86, 88, 96, 255), width=4)
    box(960, 540, 1716, 562, 8, fill=(48, 50, 56, 255))
    for x, y in ((948, 690), (1728, 900)):
        disc(x, y, 46, fill=(44, 46, 52, 255), outline=(96, 98, 106, 255), width=4)
    for x, y in ((0, -34), (0, 34), (-34, 0), (34, 0)):
        disc(1728 + x, 690 + y, 15, fill=(70, 72, 80, 255))
    box(935, 862, 961, 938, 5, fill=(70, 72, 80, 255))
    box(910, 887, 986, 913, 5, fill=(70, 72, 80, 255))
    small = big.resize(SIZE, Image.LANCZOS)
    under = Image.new('RGBA', SIZE, (0, 0, 0, 0))
    under.putalpha(small.split()[3].filter(ImageFilter.GaussianBlur(26)))
    Image.alpha_composite(under, small).save(path)


def line(path):
    glow = Image.new('RGBA', (40, 1080), (0, 0, 0, 0))
    ImageDraw.Draw(glow).rectangle((14, 0, 26, 1080), fill=(255, 176, 46, 150))
    glow = glow.filter(ImageFilter.GaussianBlur(6))
    ImageDraw.Draw(glow).rectangle((18, 0, 21, 1080), fill=(255, 236, 200, 255))
    glow.save(path)


def shade(path):
    column = Image.new('L', (1, 1080))
    column.putdata([int(max(0, (y - 640) / 440) ** 1.1 * 205) for y in range(1080)])
    image = Image.new('RGBA', SIZE, (0, 0, 0, 0))
    image.putalpha(column.resize(SIZE))
    image.save(path)


def sheet(path, stills):
    across = 4
    cell = (480, 300)
    down = (len(stills) + across - 1) // across
    page = Image.new('RGB', (across * cell[0], down * cell[1]), (20, 20, 24))
    draw = ImageDraw.Draw(page)
    face = font(22, 'SemiBold')
    for i, (still, label) in enumerate(stills):
        x, y = i % across * cell[0], i // across * cell[1]
        with Image.open(still) as picture:
            page.paste(picture.convert('RGB').resize((480, 270)), (x, y))
        draw.text((x + 8, y + 272), label, font=face, fill=(235, 235, 235))
    page.save(path, quality=88)
