"""Bake a seamless lawn, blade tips and two tiers of flowering ground cover."""

import math
from pathlib import Path
import random
import struct
import sys


SIDE = 512
LAWN_UNITS = 256  # Keep stroke count and size independent of bake resolution.


def fade(t):
    """Quintic blend with zero slope and curvature at both ends."""
    return t ** 3 * (10 + t * (6 * t - 15))


def field(rng, side, count):
    grid = [rng.uniform(-1, 1) for _ in range(count * count)]

    def row(y, x, t):
        start = (y % count) * count
        return grid[start + x] * (1 - t) + grid[start + (x + 1) % count] * t

    axis = [divmod(i * count, side) for i in range(side)]
    axis = [(cell, fade(offset / side)) for cell, offset in axis]
    return [row(y, x, u) * (1 - v) + row(y + 1, x, u) * v
            for y, v in axis for x, u in axis]


def blade(values, side, x, y, angle, length, width, pigment):
    """Paint a tapered stroke. Wrap the covered texels, including tips across a corner."""
    c, s = math.cos(angle), math.sin(angle)
    for j in range(math.floor(y + min(0, length * s) - width),
                   math.ceil(y + max(0, length * s) + width)):
        for i in range(math.floor(x + min(0, length * c) - width),
                       math.ceil(x + max(0, length * c) + width)):
            t = ((i - x) * c + (j - y) * s) / length
            if not 0 < t < 1:
                continue
            across = abs((j - y) * c - (i - x) * s) / width
            radius = 1 - 0.85 * t * t
            if across < radius:
                # A lighter, tapered tip. Blending strokes avoids a deep pit at every shared root.
                mask = fade(1 - across / radius) * fade(min(t * 5, 1)) * fade(min((1 - t) * 8, 1))
                index = (j % side) * side + i % side
                values[index] += mask * (pigment + 0.18 * t - values[index])


def bake(side):
    rng = random.Random(0x1B01)
    broad = field(rng, side, 6)
    tufts = field(rng, side, 21)
    direction = field(rng, side, 10)
    scale = max(1, side // LAWN_UNITS)
    grain = random.Random(0x1B04)
    detail = [0.13 * t + grain.uniform(-0.013, 0.013) for t in tufts]
    for _ in range((side // scale) ** 2 // 36):
        x, y = rng.random() * side, rng.random() * side
        angle = direction[int(y) * side + int(x)] * math.pi + rng.uniform(-0.8, 0.8)
        for turn in (-0.48, 0.0, 0.52):
            blade(detail, side, x, y, angle + turn, rng.uniform(5, 12) * scale,
                  rng.uniform(1.25, 2.05) * scale, rng.uniform(-0.35, 0.24))

    def at(x, y):
        return detail[(y % side) * side + x % side]

    # Linear channels: blade value, patch value, signed X/Y slopes biased by 0.5.
    result = bytearray()
    for y in range(side):
        for x in range(side):
            sample = (at(x, y), 0.5 * broad[y * side + x],
                      at(x + scale, y) - at(x - scale, y), at(x, y + scale) - at(x, y - scale))
            result.extend(max(0, min(255, round(127.5 + 255 * v))) for v in sample)
    return result


def over(data, start, values, alpha):
    for k, value in enumerate(values, start):
        data[k] = round(data[k] + (value - data[k]) * alpha)


def tips():
    """Periodic fans of folded blades. RG encodes tilt, B tone, A coverage."""
    rng = random.Random(0x1B03)
    scale = SIDE / LAWN_UNITS
    pixels = bytearray((128, 128, 0, 0)) * (SIDE * SIDE)
    for _ in range(135):
        x, y = rng.random() * SIDE, rng.random() * SIDE
        angle = rng.random() * math.tau
        for tilt in (-0.9, -0.3, 0.3, 0.9):
            a = angle + tilt + rng.uniform(-0.2, 0.2)
            c, s = math.cos(a), math.sin(a)
            length, width = rng.uniform(6, 14) * scale, rng.uniform(1.3, 2.3) * scale
            bend = rng.uniform(-1.8, 1.8) * scale
            extent = width + abs(bend) + 1
            for j in range(math.floor(y + min(0, length*s) - extent),
                           math.ceil(y + max(0, length*s) + extent)):
                for i in range(math.floor(x + min(0, length*c) - extent),
                               math.ceil(x + max(0, length*c) + extent)):
                    t = ((i - x)*c + (j - y)*s) / length
                    if not 0 < t < 1:
                        continue
                    v = (j - y)*c - (i - x)*s - bend * t*t
                    half = width * (1 - t*t)
                    alpha = min(1, half - abs(v) + 0.5, t * 6)
                    if alpha <= 0:
                        continue
                    across = max(-1, min(1, v / half))
                    u, v = 0.58 * (t - 0.74), 0.64 * across
                    index = 4 * ((j % SIDE) * SIDE + i % SIDE)
                    over(pixels, index, (128 + 127*(u*c - v*s), 128 + 127*(u*s + v*c),
                                         35 + 199*t, 255), alpha)
    return pixels


def plants():
    """4x4 clover and 2x2 flower atlases. Colors and bends are premultiplied."""
    rng = random.Random(0x1B02)
    leaves = bytearray(SIDE * SIDE * 4)
    leaf_bends = bytearray([128]) * len(leaves)
    blooms = [bytearray(len(leaves)) for _ in range(2)]
    # Both flower atlases share one RGBA layer of signed XY slopes.
    curls = bytearray([128]) * len(leaves)
    tile = SIDE // 4
    scale = tile / 64

    def dab(target, x, y, a, b, angle, color, rise=0.0):
        # Elliptical strokes with a one-texel soft edge, oriented along the stem.
        layer, bends, offset = target
        c, s = math.cos(angle), math.sin(angle)
        extent = max(a, b) + 0.5
        for j in range(math.floor(y - extent), math.ceil(y + extent)):
            for i in range(math.floor(x - extent), math.ceil(x + extent)):
                dx, dy = i + 0.5 - x, j + 0.5 - y
                u, v = (dx * c + dy * s) / a, (dy * c - dx * s) / b
                edge = (1.0 - math.sqrt(u*u + v*v)) * min(a, b)
                if edge <= -0.5:
                    continue
                alpha = min(1, edge + 0.5)
                start = (j * SIDE + i) * 4
                # Each stroke is a curved petal, leaflet or raised centre. Rotate its
                # tangent-space bend into the atlas before blending overlapping strokes.
                along = 0.52*u - rise
                across = 0.76*v
                over(bends, start + offset, (128 + 105*(along*c - across*s),
                                             128 + 105*(along*s + across*c)), alpha)
                # Inner folds catch less skylight even in a wall's shadow.
                tone = 1 - 0.35 * max(0, min(1, -u)) if rise else 1
                over(layer, start, (*[v * tone for v in color], 255), alpha)

    def clover(x, y, r):
        angle = rng.random() * math.tau
        for leaf in range(3):
            t = angle + leaf * math.tau / 3
            c, s = math.cos(t) * r, math.sin(t) * r
            for side in (-1, 1):
                tint = (15, 83, 17) if side < 0 else (32, 118, 26)
                dab(foliage, x + .56*c - side*.15*s, y + .56*s + side*.15*c,
                    .46*r, .31*r, t + side*.32, tint, 0.36)
                dab(foliage, x + .55*c - side*.16*s, y + .55*s + side*.16*c,
                    .23*r, .09*r, t + side*1.04, (71, 145, 41), 0.22)

    def flower(target, x, y, r, tint, petals):
        angle = rng.random() * math.tau
        for petal in range(petals):
            t = angle + petal * math.tau / petals
            length = rng.uniform(.93, 1.07) * r
            dab(target, x + .57*length*math.cos(t), y + .57*length*math.sin(t),
                .46*length, 1.50*r/petals, t, tint, 0.4)
        dab(target, x, y, .34*r, .34*r, 0, (196, 84, 4))
        dab(target, x, y, .25*r, .25*r, 0, (255, 177, 12))

    foliage = leaves, leaf_bends, 0
    for group in range(16):
        # Scatter around an off-centre rosette. Leave a transparent gutter on all sides.
        x, y = (group % 4 + .5) * tile, (group // 4 + .5) * tile
        for i in range(4 + group % 5):
            angle = i * 2.4 + rng.uniform(-.4, .4)
            radius = rng.uniform(4, 18) * scale
            clover(x + radius*math.cos(angle), y + radius*math.sin(angle), rng.uniform(3.5, 6.4) * scale)
        # The first half is plain clover. Daisies dominate the flowering half.
        if group < 8:
            continue
        if group == 14:
            tint, petals = (250, 177, 24), 6
        elif group == 15:
            tint, petals = (110, 162, 245), 5
        else:
            tint, petals = (238, 239, 208), 8
        page, index = divmod(group - 8, 4)
        target = blooms[page], curls, 2 * page
        x, y = (index % 2 + .5) * 2 * tile, (index // 2 + .5) * 2 * tile
        for i in range(1 + group % 4):
            angle = (i + .35) * 2.4
            radius = (4 + i * 4) * 2 * scale
            flower(target, x + radius*math.cos(angle), y + radius*math.sin(angle),
                   rng.uniform(4.4, 6.5) * 2 * scale, tint, petals)
    return leaves, leaf_bends, *blooms, curls


def mip_chain(data, side):
    """Halve each periodic axis with a box filter centered between texels."""
    if side < 1 or side & (side - 1) or len(data) != 4 * side * side:
        raise ValueError("Expected a square power-of-two RGBA tile")
    while True:
        yield data
        if side == 1:
            return
        row = 4 * side
        data = bytearray(round((data[i] + data[i + 4] + data[i + row] + data[i + row + 4]) / 4)
                         for y in range(0, side, 2) for x in range(0, side, 2)
                         for i in range(y * row + 4 * x, y * row + 4 * x + 4))
        side //= 2


def write_header(path):
    layers = [mip_chain(layer, SIDE) for layer in (bake(SIDE), tips(), *plants())]
    # One tightly packed copy per mip, with all array layers next to each other.
    pixels = b''.join(data for level in zip(*layers, strict=True) for data in level)
    with path.open("w", encoding="ascii", newline="\n") as header:
        header.write("#pragma once\n#include <bit>\n#include <cstdint>\nnamespace vt::turf {\n")
        header.write(f"inline constexpr unsigned side = {SIDE}, levels = {SIDE.bit_length()}, "
                     f"layers = {len(layers)};\n")
        # One initializer per RGBA texel reduces compiler memory on Android.
        header.write("static_assert(std::endian::native == std::endian::little);\n")
        header.write("inline constexpr std::uint32_t pixels[] = {\n")
        for i in range(0, len(pixels), 64):
            header.write("".join(f"0x{v:08x}," for v, in struct.iter_unpack("<I", pixels[i:i + 64])) + "\n")
        header.write("};\n}\n")


if __name__ == "__main__":
    write_header(Path(sys.argv[1]))
