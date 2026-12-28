"""Bake periodic garden and masonry fields into the board texture array."""

import math
from pathlib import Path
import random
import re
import struct
import sys


SIDE = 512
LAWN_UNITS = 256  # Keep stroke count and size independent of bake resolution.
SHARED = Path(__file__).resolve().parents[1] / "src/shared"


def shared_constants(path):
    """Read the numbers that C++ and the shaders also use."""
    values = {}
    pattern = re.compile(r"^SHARED_CONST (int|float) (\w+) = ([\d.]+)f?;(?:\s*//.*)?$")
    for lineno, line in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
        if not line.startswith("SHARED_CONST "):
            continue
        match = pattern.match(line)
        if not match:
            raise ValueError(f"{path}:{lineno}: unsupported SHARED_CONST declaration: {line}")
        kind, name, value = match.groups()
        values[name] = int(value) if kind == "int" else float(value)
    return values


SHAPE = shared_constants(SHARED / "altar_shape.h")
LAYERS = shared_constants(SHARED / "texture_layers.h")


def per_altar(size):
    """One size of the start, goal and checkpoint altars, in the order of their sites."""
    return tuple(SHAPE[kind + size] for kind in ("start", "goal", "checkpoint"))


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


def write_slopes(layer, channel, height, side):
    # Differentiate the wrapped height so both sides of a seam share a normal.
    for y in range(side):
        for x in range(side):
            i = y*side + x
            dx = height[y*side + (x+1) % side] - height[y*side + (x-1) % side]
            dy = height[(i+side) % len(height)] - height[i-side]
            layer[4*i + channel] = max(0, min(255, round(128 + 52*dx)))
            layer[4*i + channel + 1] = max(0, min(255, round(128 + 52*dy)))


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


def rounded_head(u, v, length, half_width, fillet):
    """Signed distance to a rounded triangular block, measured back from its tip."""
    # Mirror about the arrow axis. Offset a smaller triangle outwards so its
    # three circular corners meet the straight sides tangentially.
    x, dx, dy = u - fillet, length - 2 * fillet, half_width - fillet
    t = max(0., min(1., (x * dx + v * dy) / (dx * dx + dy * dy)))
    side = math.hypot(x - t * dx, v - t * dy)
    back = math.hypot(x - dx, max(0., v - dy))
    distance = min(side, back)
    inside = x <= dx and v * dx <= x * dy
    return fillet + (distance if inside else -distance)


def arrow_stones(kind, a, b):
    """Separate stones along a radius. Both checkpoint tips use the same profile."""
    # Inner end, outer end, head length, head half-width, shaft half-width.
    inner, outer, length, width, stem = (
        (1.205, SHAPE["startArrowTip"], .298, SHAPE["startArrowHalfWidth"], .098),
        (1.290, SHAPE["goalArrowTip"], .213, SHAPE["goalArrowHalfWidth"], .078),
        (1.190, SHAPE["checkpointArrowTip"], .207, SHAPE["checkpointArrowHalfWidth"], .071),
    )[kind]
    if kind == 0:
        u = outer - a
    elif kind == 1:
        u = a - inner
    else:
        u = min(a - inner, outer - a)
    head = rounded_head(u, b, length, width, .031)
    low = inner if kind == 0 else inner + length + .012
    high = outer if kind == 1 else outer - length - .012
    # The bridge is longer along the radius than across it, including at the goal.
    x, y = max(low - a, a - high) + .035, b - stem + .035
    shaft = .035 - math.hypot(max(x, 0.), max(y, 0.)) - min(0., max(x, y))
    if head > shaft:
        return head, head - .25 * width, .82
    return shaft, shaft - .52 * stem, .73


# Twenty-four Elder Futhark glyphs in normalized slot units: x in [-0.5, 0.5],
# y in [-1.0, 1.0] (+y points radially outward, +x runs clockwise).
ELDER_FUTHARK = (
    ((-.32, -1.), (-.32, 1.), (-.32, .18), (.45, .95), (-.32, -.32), (.42, .42)),      # 0  Fehu
    ((-.42, -1.), (-.42, 1.), (-.42, 1.), (.42, .38), (.42, .38), (.42, -1.)),         # 1  Uruz
    ((-.28, -1.), (-.28, 1.), (-.28, .52), (.44, .02), (.44, .02), (-.28, -.48)),      # 2  Thurisaz
    ((-.32, -1.), (-.32, 1.), (-.32, .95), (.45, .35), (-.32, .32), (.42, -.28)),      # 3  Ansuz
    ((-.38, -1.), (-.38, 1.), (-.38, 1.), (.42, .45), (.42, .45), (-.38, -.08),
     (-.38, -.08), (.44, -1.)),                                                         # 4  Raido
    ((.36, .92), (-.38, 0.), (-.38, 0.), (.36, -.92)),                                 # 5  Kenaz
    ((-.46, .94), (.46, -.94), (-.46, -.94), (.46, .94)),                              # 6  Gebo
    ((-.32, -1.), (-.32, 1.), (-.32, 1.), (.44, .42), (.44, .42), (-.32, -.16)),       # 7  Wunjo
    ((-.44, -1.), (-.44, 1.), (.44, -1.), (.44, 1.), (-.44, .42), (.44, -.42)),        # 8  Hagalaz
    ((0., -1.), (0., 1.), (-.46, .38), (.46, -.34)),                                   # 9  Naudiz
    ((0., -1.), (0., 1.)),                                                             # 10 Isa
    ((-.10, .98), (-.48, .34), (-.48, .34), (-.10, -.28),
     (.10, .28), (.48, -.34), (.48, -.34), (.10, -.98)),                               # 11 Jera
    ((0., -1.), (0., 1.), (0., 1.), (.44, .46), (0., -1.), (-.44, -.46)),              # 12 Eihwaz
    ((-.42, -1.), (-.42, 1.), (-.42, 1.), (.44, .54), (.44, .54), (.12, .20),
     (-.42, -1.), (.44, -.54), (.44, -.54), (.12, -.20)),                              # 13 Perthro
    ((0., -1.), (0., 1.), (0., .20), (-.46, .96), (0., .20), (.46, .96)),              # 14 Algiz
    ((.40, .98), (-.40, .20), (-.40, .20), (.40, -.20), (.40, -.20), (-.40, -.98)),    # 15 Sowilo
    ((0., -1.), (0., 1.), (-.46, .42), (0., 1.), (.46, .42), (0., 1.)),                # 16 Tiwaz
    ((-.36, -1.), (-.36, 1.), (-.36, 1.), (.42, .50), (.42, .50), (-.36, 0.),
     (-.36, 0.), (.42, -.50), (.42, -.50), (-.36, -1.)),                               # 17 Berkano
    ((-.45, -1.), (-.45, 1.), (.45, -1.), (.45, 1.),
     (-.45, 1.), (0., .32), (.45, 1.), (0., .32)),                                     # 18 Ehwaz
    ((-.45, -1.), (-.45, 1.), (.45, -1.), (.45, 1.),
     (-.45, 1.), (.45, .04), (.45, 1.), (-.45, .04)),                                  # 19 Mannaz
    ((-.26, -1.), (-.26, 1.), (-.26, 1.), (.42, .24)),                                 # 20 Laguz
    ((0., .92), (.46, 0.), (.46, 0.), (0., -.92),
     (0., -.92), (-.46, 0.), (-.46, 0.), (0., .92)),                                   # 21 Ingwaz
    ((-.46, -.96), (-.46, .96), (.46, -.96), (.46, .96),
     (-.46, .96), (.46, -.96), (-.46, -.96), (.46, .96)),                              # 22 Dagaz
    ((0., 1.), (.46, .30), (.46, .30), (-.42, -.98),
     (0., 1.), (-.46, .30), (-.46, .30), (.42, -.98)),                                 # 23 Othala
)

ALTAR_RIM = per_altar("RimRadius")
ALTAR_CHANNEL = per_altar("ChannelRadius")
ALTAR_CHANNEL_HALF = per_altar("ChannelHalfWidth")
ALTAR_SPAN = SHAPE["altarSpan"]
RUNE_RING_MID = per_altar("RuneRadius")
RUNE_HALF_HEIGHT = per_altar("RuneHalfHeight")
RUNE_HALO_REACH = SHAPE["runeHaloReach"]
RUNE_ATLAS_SCALE = SHAPE["runeAtlasScale"]


def segment_distance(px, py, x0, y0, x1, y1):
    dx, dy = x1 - x0, y1 - y0
    denom = dx * dx + dy * dy
    t = 0. if denom <= 0. else max(0., min(1., ((px - x0) * dx + (py - y0) * dy) / denom))
    return math.hypot(px - (x0 + t * dx), py - (y0 + t * dy))


def runes(side):
    """Pack 24 Elder Futhark glyphs in an 8x4 atlas: SDF, V-groove depth and XY slopes."""
    cols, rows = 8, 4
    cell_w, cell_h = side // cols, side // rows
    scale = cell_h * (RUNE_ATLAS_SCALE / 128.)
    stroke_half, bevel_outer = .180, .228
    layer = bytearray((0, 0, 128, 128)) * (side * side)
    for index, coords in enumerate(ELDER_FUTHARK):
        segments = [(coords[i], coords[i + 1]) for i in range(0, len(coords), 2)]
        col, row = index % cols, index // cols
        x_base, y_base = col * cell_w, row * cell_h
        depths = [0.] * (cell_w * cell_h)
        for j in range(cell_h):
            gy = (j + .5 - cell_h * .5) / scale
            for i in range(cell_w):
                gx = (i + .5 - cell_w * .5) / scale
                d = min(segment_distance(gx, gy, a[0], a[1], b[0], b[1]) for a, b in segments)
                sdf = max(0., min(1., 1. - d / RUNE_HALO_REACH))
                if d < stroke_half:
                    soft = (math.hypot(d, .022) - .022) / (math.hypot(stroke_half, .022) - .022)
                    depth = 1. - .72 * soft
                elif d < bevel_outer:
                    depth = .28 * (1. - fade((d - stroke_half) / (bevel_outer - stroke_half)))
                else:
                    depth = 0.
                depths[j * cell_w + i] = depth
                k = 4 * ((y_base + j) * side + x_base + i)
                layer[k] = round(255 * sdf)
                layer[k + 1] = round(255 * depth)
        # Differentiate the recessed chisel profile strictly within each cell.
        slope_scale = 52. * 1.45 * (side / 512.)
        for j in range(cell_h):
            jm, jp = max(0, j - 1), min(cell_h - 1, j + 1)
            for i in range(cell_w):
                im, ip = max(0, i - 1), min(cell_w - 1, i + 1)
                dx = -depths[j * cell_w + ip] + depths[j * cell_w + im]
                dy = -depths[jp * cell_w + i] + depths[jm * cell_w + i]
                k = 4 * ((y_base + j) * side + x_base + i)
                layer[k + 2] = max(0, min(255, round(128 + slope_scale * dx)))
                layer[k + 3] = max(0, min(255, round(128 + slope_scale * dy)))
    return layer


def altar_block(kind, x, y, warp, chip):
    """Return the outline, joint clearance, inlay, tone and channel depth in pad radii."""
    r = math.hypot(x, y)
    a, b = max(abs(x), abs(y)), min(abs(x), abs(y))
    arm = (0 if x > 0 else 2) if abs(x) > abs(y) else (1 if y > 0 else 3)
    lean = (.035, -.064, .047, -.023)[arm]
    start, goal = kind == 0, kind == 1
    rim = ALTAR_RIM[kind]
    core = rim - r + warp
    if a > rim - .22 and b < .65:
        # Leave daylight between each arrow and the rim. Weather the edges
        # without changing the proportions of the paired heads.
        edge, inset, tone = arrow_stones(kind, a + .32 * warp + lean * b, abs(b + .45 * chip))
        if edge > core:
            return edge, 1.65 * edge, inset, tone + lean, 0.
    outline = core

    # Measure clockwise from the top (+Y) arrow so joints frame the 30° rune slots.
    cw = math.atan2(x, y) % math.tau
    warped = (cw + .012 * math.sin(3 * cw) + .35 * warp) % math.tau
    if goal:
        # Twelve 30° stones, one glyph per stone, with joints on the arrow axes.
        pitch = math.tau / 12
        cell = warped / pitch
        stone_id = int(math.floor(cell)) % 12
        seam = min(cell % 1, 1 - cell % 1) * pitch * r
    else:
        # Eight alternating 60° (axis) and 30° (diagonal) stones: two glyphs on
        # each wide stone, one on each narrow stone, joints at 30° and 60° per quadrant.
        quarter = math.tau / 4
        q_idx = int(warped // quarter)
        q = warped - q_idx * quarter
        third = quarter / 3
        seam = min(abs(q - third), abs(q - 2 * third)) * r
        if q < third:
            stone_id = (2 * q_idx) % 8
        elif q < 2 * third:
            stone_id = 2 * q_idx + 1
        else:
            stone_id = (2 * q_idx + 2) % 8
    tone = .71 + .17 * (stone_id * .618 % 1)

    band = ALTAR_CHANNEL[kind]
    chan_half = ALTAR_CHANNEL_HALF[kind]
    # Keep the jewelled channel centred and round; only lightly weather its stone lips.
    ch_dist = abs(r - band) - chan_half + .18 * chip
    in_channel = max(0., min(1., (chan_half - abs(r - band)) / .008))
    joint = min(core, max(0., ch_dist))
    if r > band:
        if ch_dist > 0:
            joint = min(joint, seam)
    elif start:
        # Four large shoulder stones below a round summit.
        joint = min(joint, abs(r - .360 + warp))
        if r > .360:
            joint = min(joint, .707 * abs(a - b))
        tone = .90 if r < .360 else .69 + lean
    elif goal:
        # Recessed annular courses lead into the fine braking mosaic and the centre.
        settle = SHAPE["goalSettleRadius"]
        joint = min(joint, abs(r - .59 + chip), abs(r - .37 + warp), abs(r - settle + .35 * chip) + .005)
        tone = (.44 + .12 * r) if r < settle else (.55 + .24 * r)
    else:
        tone = .77
    return outline, joint, -1, tone, in_channel


def altars(side, grain):
    """Stone finishes and RGB fields of footprint and height for the three designs."""
    span = ALTAR_SPAN
    masks = bytearray(4 * side * side)
    profiles = bytearray(len(masks))
    layers = []
    for kind in range(3):
        surface = bytearray(len(masks))
        height = []
        for j in range(side):
            y = ((j + .5) / side - .5) * span
            for i in range(side):
                x = ((i + .5) / side - .5) * span
                k = 4 * (j * side + i)
                grain_x, grain_y, grit, _ = (v - 128 for v in grain[k:k+4])
                warp = (.032 * grain_x + .014 * grain_y) / 128
                chip = (.024 * grain_y + .012 * grit) / 128
                edge, joint, ink, tone, channel = altar_block(kind, x, y, warp, chip)
                masks[k + kind] = max(0, min(255, round(128 + SHAPE["altarEdgeScale"] * edge)))
                # A wide rounded shoulder catches oblique light. A gentler crown
                # breaks up flat highlights without adding collision ridges.
                bevel = fade(max(0., min(1., (joint - .004) / .078)))
                crown = fade(max(0., min(1., joint / .15)))
                stone = fade(max(0., min(1., (joint - .005) / .021)))
                inlay = fade(max(0., min(1., .5 + ink * side / span)))
                seat = max(0., 1 - abs(ink) / .021)
                value = (.14 + (.58 + .28 * bevel) * stone) * tone - .16 * seat
                value = value * (1. - .45 * channel)
                surface[k] = max(0, min(255, round(value * 255)))
                surface[k+1] = round(255 * inlay)
                # The same relief supplies both ray intersections and normals.
                h = max(0., .045 * bevel + .009 * stone + .011 * crown + .008 * inlay - .011 * seat)
                h = max(h, .016 * channel)
                profiles[k + kind] = round(255 * h / SHAPE["altarReliefDepth"])
                height.append(h * side / span)
        write_slopes(surface, 2, height, side)
        layers.append(surface)
    return (*layers, masks, profiles)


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
    stones = pebble_layout(SIDE)
    grain = stone_grain(SIDE)
    baked = [None] * LAYERS["gardenLayerCount"]

    def place(name, *images):
        """Put one or more consecutive layers where the shaders look for them."""
        for index, image in enumerate(images, LAYERS[name]):
            if baked[index] is not None:
                raise ValueError(f"Texture layer {index} is taken twice")
            baked[index] = image

    clover, clover_bends, *flowers, flower_bends = plants()
    gravel_color, gravel_relief, gravel_placement = gravel(SIDE, stones)
    *altar_stones, altar_outlines, altar_heights = altars(SIDE, grain)
    place("lawnLayer", bake(SIDE))
    place("bladeTipLayer", tips())
    place("cloverLayer", clover)
    place("cloverBendLayer", clover_bends)
    place("flowerLayer", *flowers)
    place("flowerBendLayer", flower_bends)
    place("gravelLayer", gravel_color)
    place("gravelReliefLayer", gravel_relief)
    place("gravelPlacementLayer", gravel_placement)
    place("fieldstoneLayer", stone_cells(SIDE, stone_sites()))
    place("stoneGrainLayer", grain)
    place("crushedStoneLayer", crushed_stone(SIDE, stones))
    place("altarStoneLayer", *altar_stones)
    place("altarOutlineLayer", altar_outlines)
    place("altarHeightLayer", altar_heights)
    place("runeLayer", runes(SIDE))
    if None in baked:
        raise ValueError(f"Texture layer {baked.index(None)} is empty")
    layers = [mip_chain(layer, SIDE) for layer in baked]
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
