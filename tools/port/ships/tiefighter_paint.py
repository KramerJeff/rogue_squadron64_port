import math

import numpy as np

import tieinter_paint as base
from paint import Sheet, box, circle, draw, stain
from tieinter_paint import BLUE, DUST, PATCH, wear

PANEL = (0.012, 0.012, 0.013)
LINE = (0.20, 0.175, 0.13)


def cells():
    s = Sheet((-6.4, 6.4), (0, 9), 112, PANEL, seed=151)
    x, y = np.meshgrid((np.arange(s.wide) + 0.5) / s.density - 6.4, (np.arange(s.high) + 0.5) / s.density)
    fine = 0.5 + 0.5 * np.cos(math.tau * y / 0.075)
    s.colour *= (0.82 + 0.36 * fine)[..., None]
    for pitch, wide, strength in ((0.64, 0.017, 0.75),):
        across = (x + pitch / 2) % pitch - pitch / 2
        thread = np.clip(1.6 - np.abs(across) / wide, 0, 1)
        s.blend(thread * strength * (0.75 + 0.5 * s.noise(3)), LINE)
        s.height += thread * 0.6
    s.rough[:] = 0.36
    stain(s, box(-6.4, 0, 6.4, 9), (0.05, 0.043, 0.034), 0.22, 0.2)
    return s


def rim():
    s = Sheet((0, 15), (0, 0.40), 112, BLUE, seed=161)
    s.groove([(-1, 0.125), (16, 0.125)], [(-1, 0.275), (16, 0.275)], width=0.045, dark=0.75)
    return wear(s, flow=(5, 1))


def skin():
    s = Sheet((-9.2, 9.2), (-11.2, 11.2), 64, BLUE, seed=171)
    s.colour *= (0.90 + 0.2 * s.noise(0.5))[..., None]
    stain(s, box(-9.2, -11.2, 9.2, 11.2), DUST, 0.10, 0.2)
    s.soot(circle(0, 0, 3.5), 0.30, 0.25)
    stain(s, circle(0, 0, 3.3), DUST, 0.16, 0.3)
    return wear(s, flow=(1.0, 1.2), grime=0.20, streaks=0.10)


def belly():
    s = Sheet((-1.9, 1.9), (-1.9, 1.9), 170, BLUE, seed=193)

    def ray(angle, start, stop):
        c, d = math.sin(math.radians(angle)), math.cos(math.radians(angle))
        return [(c * start, d * start), (c * stop, d * stop)]

    s.groove(*[ray(a, 0.74, 1.66) for a in (90, 270, 132, 228, 162, 198)], width=0.045, dark=0.75)
    s.outline([(-0.26, -0.98), (0.26, -0.98), (0.36, -1.50), (-0.36, -1.50)], width=0.028, dark=0.5)
    s.groove([(-0.24, -1.08), (0.24, -1.08)], dark=0.6)
    for way in (1, -1):
        s.outline([(1.0 * way, -0.12), (1.52 * way, -0.12), (1.30 * way, -0.78), (1.16 * way, -0.78), (0.92 * way, -0.42)], width=0.028, dark=0.5)
        s.outline([(0.95 * way, 0.24), (1.40 * way, 0.24), (1.40 * way, 0.66), (1.12 * way, 0.66)], width=0.028, dark=0.5)
        s.hole(circle(0.16 * way, 0.88, 0.055), PATCH, 0.8)
        s.groove([(0.34 * way, 0.80), (0.0, 1.30)], dark=0.55)
    s.groove([(math.sin(math.tau * i / 48) * 0.715, math.cos(math.tau * i / 48) * 0.715) for i in range(49)], width=0.05, dark=0.85)
    s.groove([(math.sin(math.tau * i / 48) * 0.46, math.cos(math.tau * i / 48) * 0.46) for i in range(49)], dark=0.6)
    s.outline(box(-0.12, -0.06, 0.12, 0.0), box(-0.12, 0.12, 0.10, 0.18), dark=0.6)
    s.soot(box(-0.9, -0.9, 0.9, 0.9), 0.08, 0.4)
    return wear(s, flow=(0.6, 3))


SHEETS = {
    "front": base.front, "rear": base.rear, "hatch": base.hatch, "belly": belly, "window": base.window, "stern": base.stern, "cells": cells, "rim": rim, "skin": skin,
}


if __name__ == "__main__":
    draw(SHEETS)
