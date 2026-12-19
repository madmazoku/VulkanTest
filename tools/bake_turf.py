"""Bake a seamless short lawn and its mip chain into the application."""

import math
from pathlib import Path
import random
import sys


SIDE = 256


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
    detail = [0.13 * t + rng.uniform(-0.025, 0.025) for t in tufts]
    for _ in range(side * side // 36):
        x, y = rng.random() * side, rng.random() * side
        angle = direction[int(y) * side + int(x)] * math.pi + rng.uniform(-0.8, 0.8)
        for turn in (-0.48, 0.0, 0.52):
            blade(detail, side, x, y, angle + turn, rng.uniform(5, 12),
                  rng.uniform(1.4, 2.2), rng.uniform(-0.35, 0.24))

    def at(x, y):
        return detail[(y % side) * side + x % side]

    # Linear channels: blade value, patch value, signed X/Y slopes biased by 0.5.
    result = bytearray()
    for y in range(side):
        for x in range(side):
            sample = (at(x, y), 0.5 * broad[y * side + x],
                      at(x + 1, y) - at(x - 1, y), at(x, y + 1) - at(x, y - 1))
            result.extend(max(0, min(255, round(127.5 + 255 * v))) for v in sample)
    return result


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
    pixels = b''.join(mip_chain(bake(SIDE), SIDE))
    with path.open("w", encoding="ascii", newline="\n") as header:
        header.write("#pragma once\nnamespace vt::turf {\n")
        header.write(f"inline constexpr unsigned side = {SIDE}, levels = {SIDE.bit_length()};\n")
        header.write("inline constexpr unsigned char pixels[] = {\n")
        for i in range(0, len(pixels), 32):
            header.write(",".join(map(str, pixels[i:i + 32])) + ",\n")
        header.write("};\n}\n")


if __name__ == "__main__":
    write_header(Path(sys.argv[1]))
