import math
import unittest

import backdrop_pack as bp

COLUMNS = 8
COLUMN = bp.ORIGINAL / COLUMNS
SHAPES = [(96, 72, False), (128, 72, True)]
MILESTONE = 3.625
LONGEST_STEP = 1.75
FIRST = MILESTONE - 2 * LONGEST_STEP
LAST = MILESTONE + 3 * LONGEST_STEP
PROGRESS = (1.5, 3.625, 5.0, 6.75)


def wipe(width, height, wide, progress, direction, corner=False):
    pixels = bytearray()
    for y in range(height):
        for x in range(width):
            column, row = bp.picture_place(x, y, width, height, wide)
            place = (column - (bp.WIPE_WIDTH - bp.ORIGINAL) / 2) / COLUMN
            place = min(max(place, 0.0), COLUMNS - 0.001)
            along = place if direction == 0 else COLUMNS - place
            new = min(max(progress - along, 0.0), 1.0)
            tile = math.floor(progress - 1)
            if corner and tile - 1 <= math.floor(along) <= tile + 1 and new > 0:
                column, row = column % COLUMN, row % 32
            pixels += bytes((round(255 * new), min(max(round(255 * column / bp.WIPE_WIDTH), 0), 255),
                             min(max(round(255 * row / bp.HEIGHT), 0), 255), 255))
    return width, height, bytes(pixels)


class WipeFaultsTest(unittest.TestCase):
    def each(self, places=PROGRESS):
        for shape in SHAPES:
            for direction in (0, 1):
                for progress in places:
                    yield shape, progress, direction

    def test_right_parts_pass_wherever_the_shot_can_land(self):
        for shape, progress, direction in self.each((FIRST, *PROGRESS, LAST)):
            with self.subTest(shape=shape, progress=progress, direction=direction):
                self.assertEqual(bp.wipe_faults(wipe(*shape, progress, direction), shape[2]), [])

    def test_the_top_left_corner_fails(self):
        for shape, progress, direction in self.each():
            with self.subTest(shape=shape, progress=progress, direction=direction):
                self.assertIn("part", bp.wipe_faults(wipe(*shape, progress, direction, corner=True), shape[2]))

    def test_a_still_page_fails(self):
        for progress in (0.0, 9.0):
            with self.subTest(progress=progress):
                self.assertEqual(bp.wipe_faults(wipe(*SHAPES[0], progress, 0), False), ["band"])


if __name__ == "__main__":
    unittest.main()
