"""Periodic gravel, crushed stone and masonry materials."""

import math
import random

if __package__:
    from .bake_common import fade, field, over, write_slopes
else:
    from bake_common import fade, field, over, write_slopes

def pebble_layout(side):
    """Pack larger stones first, then fill their gaps. The tile is a torus."""
    rng = random.Random(0x1B40)
    # Each bin spans at least the largest diameter. Check the eight neighbours too.
    bins = side // 32
    cells = [[] for _ in range(bins * bins)]
    stones = []
    for size, attempts in ((14, 500), (10, 1500), (7, 3000), (4, 6000)):
        for _ in range(attempts):
            x, y = rng.random() * side, rng.random() * side
            r = rng.uniform(.76, 1.06) * size
            col, row = int(x * bins / side), int(y * bins / side)
            nearby = (stone for j in range(row - 1, row + 2) for i in range(col - 1, col + 2)
                      for stone in cells[(j % bins) * bins + i % bins])
            if any(math.remainder(x - u, side)**2 + math.remainder(y - v, side)**2 < (r + a)**2
                   for u, v, a in nearby):
                continue
            cells[row * bins + col].append((x, y, r))
            stones.append((x, y, r))
    # Choose by count rather than area. Tiny chips would lose the glass glint.
    glass = set(rng.sample([i for i, (_, _, r) in enumerate(stones) if r > 6],
                           round(.03 * len(stones))))
    return [(x, y, r, i in glass) for i, (x, y, r) in enumerate(stones)]


def gravel(side, stones):
    """Composite gravel, surface relief and unfiltered stone placement."""
    rng = random.Random(0x1B41)
    earth = field(rng, side, 9)
    grit = field(rng, side, side // 3)
    color, relief = bytearray(), bytearray()
    placement = bytearray((128, 128, 128, 128)) * (side * side)
    height = [.12 * b for b in grit]
    nearest = [-2.] * (side * side)
    for a, b in zip(earth, grit):
        tone = 1 + .19*a + .23*b + rng.uniform(-.09, .09)
        color.extend((round(50*tone), round(31*tone), round(18*tone), 0))
        # Preserve the soil under each stone, including those later omitted.
        relief.extend((128, 128, 0, round(128*tone)))

    write_slopes(placement, 2, height, side)

    mineral = ((94, 74, 54), (115, 86, 58), (75, 70, 60), (130, 114, 85),
               (76, 60, 51), (98, 64, 42), (66, 64, 61))
    sea_glass = ((10, 123, 118), (20, 80, 157), (23, 133, 79), (173, 77, 12))
    for x, y, r, glass in stones:
        tint = rng.choice(sea_glass if glass else mineral)
        intensity = rng.uniform(.82, 1.18)
        angle = rng.random() * math.tau
        c, s = math.cos(angle), math.sin(angle)
        aspect = rng.uniform(.81 if glass else .64, .99)
        # Slightly asymmetric rounded stones. Wrap all writes, including the
        # contact darkening around a stone that crosses the corner of the tile.
        extent = r + 2
        for j in range(math.floor(y - extent), math.ceil(y + extent)):
            for i in range(math.floor(x - extent), math.ceil(x + extent)):
                u, v = (i + .5 - x) / r, (j + .5 - y) / r
                a, b = u*c + v*s, (v*c - u*s) / aspect
                d = math.hypot(a, b * (1 + .15*a)) * (1 + .08*b)
                edge = r * (.96 - d)
                if edge <= -2:
                    continue
                index = (j % side) * side + i % side
                k = index * 4
                # Extend the same centre into the antialiased edge and contact
                # shadow. Never interpolate an address with soil or another stone.
                if edge > nearest[index]:
                    nearest[index] = edge
                    placement[k] = 128 + round(4 * (x - i - .5))
                    placement[k + 1] = 128 + round(4 * (y - j - .5))
                if edge < 0:
                    over(color, k, (0, 0, 0), .34 * fade(1 + edge / 2))
                if edge <= -.5:
                    continue
                cover = min(1., edge + .5)
                dome = max(0., 1 - d*d)
                tone = intensity * (.56 + .44 * fade(min(1., dome * 1.7)))
                if glass:
                    tone *= .72 + .45 * d
                else:
                    tone *= 1 + .09*a - .06*b + .055 * grit[index]
                over(color, k, (*[value*tone for value in tint], 255 if glass else 0), cover)
                over(relief, k + 2, (255,), cover)
                height[index] = r * (.46 if glass else .33) * dome**.72

    write_slopes(relief, 0, height, side)
    return color, relief, placement


def crushed_stone(side, stones):
    """Compact soil with angular fragments. Pack tone, chip coverage and slopes."""
    rng = random.Random(0x1C30)
    grit = field(rng, side, side // 3)
    height = [.15 * g for g in grit]
    layer = bytearray()
    for g in grit:
        layer.extend((128 + round(26 * g + rng.uniform(-13, 13)), 0, 128, 128))

    # Reuse the spacing of the gravel tile at a much smaller world scale.
    # Intersect five planes to keep a chipped outline and a slanted flat face.
    for x, y, r, _ in stones:
        angle = rng.random() * math.tau
        c, s = math.cos(angle), math.sin(angle)
        tint = rng.uniform(95, 189)
        cut = rng.uniform(.50, .91)
        for j in range(math.floor(y - r - 1), math.ceil(y + r + 1)):
            for i in range(math.floor(x - r - 1), math.ceil(x + r + 1)):
                u, v = (i + .5 - x) / r, (j + .5 - y) / r
                a, b = u*c + v*s, v*c - u*s
                edge = r * min(a + .67, .56 - b, b + .51, .83 - a - .42*b, cut - a + b)
                if edge < -1:
                    continue
                index = (j % side) * side + i % side
                if edge < 0:
                    over(layer, 4 * index, (0,), .36 * (1 + edge))
                cover = max(0., min(1., edge + .5))
                over(layer, 4 * index, (tint * (1 + .18*a), 255), cover)
                height[index] += min(.67 * max(0., edge), r * (.19 + .10*a))
    write_slopes(layer, 2, height, side)
    return layer


def stone_sites():
    """An 8 by 8 torus with no preferred course direction or very small stones."""
    # This layout varies by less than 2% in mean joint density over 180
    # directions before the shader adds small surface irregularities.
    rng = random.Random(73115)
    sites = []
    for _ in range(4096):
        x, y = rng.random() * 8, rng.random() * 8
        if all(math.remainder(x-a, 8)**2 + math.remainder(y-b, 8)**2 >= .72**2
               for a, b, _ in sites):
            sites.append((x, y, rng.randrange(256)))
            if len(sites) == 64:
                return sites
    raise ValueError("Could not pack fieldstones")


def stone_cells(side, sites):
    """Periodic half-gap between the two closest sites, its XY derivative and stone tint."""
    # For each square, discard sites that cannot be among the nearest two
    # even at the farthest corner. Include periodic copies across every edge.
    bins = []
    for j in range(8):
        for i in range(8):
            cx, cy = i + .5, j + .5
            ordered = sorted((math.hypot(x-cx, y-cy), x, y, tint)
                             for a, b, tint in sites
                             for x in (a-8, a, a+8) for y in (b-8, b, b+8))
            bins.append([(x, y, tint) for d, x, y, tint in ordered
                         if d <= ordered[1][0] + math.sqrt(2)])
    pixels = bytearray()
    for j in range(side):
        y = (j + .5) * 8 / side
        for i in range(side):
            x = (i + .5) * 8 / side
            first = second = math.inf
            for a, b, tint in bins[8 * int(y) + int(x)]:
                d = (x-a)**2 + (y-b)**2
                if d < first:
                    if first < math.inf:
                        second, bx, by = first, ax, ay
                    first, ax, ay, color = d, a, b, tint
                elif d < second:
                    second, bx, by = d, a, b
            r, s = math.sqrt(first), math.sqrt(second)
            dx = (x-bx) / s - (x-ax) / max(r, 1e-9)
            dy = (y-by) / s - (y-ay) / max(r, 1e-9)
            pixels.extend((min(255, round(127.5 * (s-r))), 128 + round(63.5 * dx),
                           128 + round(63.5 * dy), color))
    return pixels


def stone_grain(side):
    """Two scales of colour variation, chipped edges and mineral flecks."""
    rng = random.Random(1703)
    coarse, mid, grit, chips = (field(rng, side, n) for n in (7, 19, 51, 137))
    pixels = bytearray()
    for a, b, c, d in zip(coarse, mid, grit, chips, strict=True):
        pixels.extend((128 + round(89*a + 27*b + 11*c), 128 + round(91*b + 36*c),
                       128 + round(69*c + 37*d + rng.uniform(-21, 21)),
                       128 + round(81*d + rng.uniform(-46, 46))))
    return pixels
