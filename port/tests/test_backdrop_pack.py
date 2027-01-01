import math
import unittest

import backdrop_pack as bp

COLUMNS = 8
COLUMN = bp.ORIGINAL / COLUMNS
SHAPES = [(80, 60, False), (106, 60, True)]
MILESTONE = 3.625
STEP = 0.35
FIRST = MILESTONE - 2 * STEP
LAST = MILESTONE + 3 * STEP
EARLIEST, LATEST = 0.125, 8.875
PROGRESS = (EARLIEST, 1.5, FIRST, MILESTONE, LAST, 6.75, LATEST)


def wipe(width, height, wide, progress, direction, corner=False, gap=0.0, black_sides=False):
    pixels = bytearray()
    for y in range(height):
        for x in range(width):
            column, row = bp.picture_place(x, y, width, height, wide)
            if black_sides and not (bp.WIPE_WIDTH - bp.ORIGINAL) / 2 <= column < (bp.WIPE_WIDTH + bp.ORIGINAL) / 2:
                pixels += bytes((0, 0, 0, 255))
                continue
            place = (column - (bp.WIPE_WIDTH - bp.ORIGINAL) / 2) / COLUMN
            along = place if direction == 0 else COLUMNS - place
            if not wide or black_sides:
                if progress - 2 < along < 0 and progress < 1:
                    column += (COLUMNS - 1) * COLUMN * (1 if direction == 0 else -1)
                along = min(max(along, 0.0), COLUMNS - 0.001)
            new = min(max(progress - along, 0.0), 1.0)
            tile = math.floor(progress - 1)
            if tile - gap <= along < tile:
                new = 0.0
            if corner and tile - 1 <= math.floor(along) <= tile + 1 and new > 0:
                column, row = column % COLUMN, row % 32
            pixels += bytes((round(255 * new), min(max(round(255 * column / bp.WIPE_WIDTH), 0), 255),
                             min(max(round(255 * row / bp.HEIGHT), 0), 255), 255))
    return width, height, bytes(pixels)


class WipeFaultsTest(unittest.TestCase):
    def each(self):
        for shape in SHAPES:
            for direction in (0, 1):
                for progress in PROGRESS:
                    yield shape, progress, direction

    def test_right_parts_pass_wherever_the_shot_can_land(self):
        for shape, progress, direction in self.each():
            with self.subTest(shape=shape, progress=progress, direction=direction):
                self.assertEqual(bp.wipe_faults(wipe(*shape, progress, direction), shape[2]), [])

    def test_the_top_left_corner_fails(self):
        for shape, progress, direction in self.each():
            with self.subTest(shape=shape, progress=progress, direction=direction):
                self.assertIn("part", bp.wipe_faults(wipe(*shape, progress, direction, corner=True), shape[2]))

    def test_a_line_of_the_old_picture_fails(self):
        for shape in ((160, 120, False), (213, 120, True)):
            for direction in (0, 1):
                with self.subTest(shape=shape, direction=direction):
                    self.assertIn("line", bp.wipe_faults(wipe(*shape, LAST, direction, gap=4 / COLUMN), shape[2]))

    def test_a_side_that_changes_in_one_step_fails(self):
        for direction in (0, 1):
            with self.subTest(direction=direction):
                width, height, pixels = wipe(213, 120, True, 1.5, direction)
                pixels = bytearray(pixels)
                for i in range(width * height):
                    column = bp.picture_place(i % width, 0, width, height, True)[0]
                    if not (bp.WIPE_WIDTH - bp.ORIGINAL) / 2 <= column < (bp.WIPE_WIDTH + bp.ORIGINAL) / 2:
                        pixels[i * 4] = 0
                self.assertEqual(bp.wipe_faults((width, height, bytes(pixels)), True), ["line"])

    def test_a_still_page_fails(self):
        for progress in (0.0, 9.0):
            with self.subTest(progress=progress):
                self.assertEqual(bp.wipe_faults(wipe(*SHAPES[0], progress, 0), False), ["band"])

    def test_lit_sides_fail_only_when_they_should_be_black(self):
        shape = SHAPES[1]
        lit = wipe(*shape, MILESTONE, 1)
        self.assertEqual(bp.wipe_faults(lit, True), [])
        self.assertEqual(bp.wipe_faults(lit, True, black_sides=True), ["side"])
        self.assertEqual(bp.wipe_faults(wipe(*shape, MILESTONE, 1, black_sides=True), True, black_sides=True), [])


if __name__ == "__main__":
    unittest.main()
