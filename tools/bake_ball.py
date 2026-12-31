"""The ball of wood that turns into gold: a web of veins, scales that grow from it and engraved knotwork.

The stages overlap: each place has its own times, so every step of the progress changes a part of the ball."""

import heapq
import math
import random

if __package__:
    from .bake_common import LAYERS, fade
else:
    from bake_common import LAYERS, fade

BALL_MAP_SPAN = LAYERS["ballMapSpan"]
STRAP = .150         # Half the width of a strap, in ball radii like every length here.
STRAP_GAP = .045     # The shadow of a strap over the one below it.
GILD_REACH = .85     # Every point of the ball is closer than this to the middle of a strap.
VEIN = .042          # Half the width of a vein of the web when it stops growing.
VEIN_SLOPE = 2.6     # How much later a vein reaches a point further from its middle.
SCALE_GAP = .230     # Distance between the middles of the scales.
SCALE = .200         # Radius of a scale.
WEB_END = .36        # Progress at which the web covers the whole ball.
CELL = 16            # Texels on the side of a cell with a common list of nearby straps.


def add(a, b, k=1.):
    return tuple(x + k * y for x, y in zip(a, b))


def dot(a, b):
    return sum(x * y for x, y in zip(a, b))


def unit(a):
    return tuple(x / math.sqrt(dot(a, a)) for x in a)


def ball_direction(u, v, page):
    """Direction of a texel. Each page shows more than a half of the ball, so their edges overlap."""
    x, y = (u - .5) * BALL_MAP_SPAN, (v - .5) * BALL_MAP_SPAN
    r2 = min(x * x + y * y, 3.9)
    k = math.sqrt(1 - r2 / 4)
    return x * k, y * k, (1 - r2 / 2) * (-1 if page else 1)


def octahedron():
    points = [(1, 0, 0), (-1, 0, 0), (0, 1, 0), (0, -1, 0), (0, 0, 1), (0, 0, -1)]
    faces = [(i, j, k) for i in (0, 1) for j in (2, 3) for k in (4, 5)]
    # Turn a face to the viewer of an unturned ball.
    a, b = math.cos(.7), math.sin(.7)
    points = [(x, a * y - b * z, b * y + a * z) for x, y, z in points]
    return [(a * x + b * z, y, a * z - b * x) for x, y, z in points], faces


class Piece:
    """A part of a strap between two crossings: straight chords with the time of gilding and the level."""

    def __init__(self, ends, chords):
        self.ends, self.chords = ends, chords


def knot(rng):
    """Interlaced straps along an octahedron. Every edge is a crossing. At some of them the straps turn back
    instead, as in a Celtic knot, which makes the pattern irregular."""
    points, faces = octahedron()
    edges = sorted({tuple(sorted(pair)) for f in faces for pair in ((f[0], f[1]), (f[1], f[2]), (f[0], f[2]))})
    turns = {}
    for edge in rng.sample(edges, len(edges)):
        if len(turns) < 3 and not any(set(edge) & set(other) for other in turns if turns[other] == len(turns) % 2):
            turns[edge] = len(turns) % 2

    def end(corner, other, face):
        """Where a strap meets the edge, how it leaves it, its level there and the joint it belongs to."""
        edge = tuple(sorted((corner, other)))
        middle = unit(add(points[corner], points[other]))
        along = unit(add(points[corner], points[other], -1))
        third = next(v for v in face if v not in edge)
        inward = add(points[third], middle, -dot(points[third], middle))
        inward = unit(add(inward, along, -dot(inward, along)))
        if edge not in turns:
            cross = (middle[1] * along[2] - middle[2] * along[1], middle[2] * along[0] - middle[0] * along[2],
                     middle[0] * along[1] - middle[1] * along[0])
            return middle, unit(add(inward, along, .9)), 1 if dot(cross, inward) > 0 else -1, edge
        if turns[edge]:
            return unit(add(middle, inward, .15)), along, 0, (edge, "face", face)
        return unit(add(middle, along, .15)), inward, 0, (edge, "corner", corner)

    pieces = []
    for face in faces:
        for corner in face:
            others = [v for v in face if v != corner]
            (p, t, low, a), (q, s, high, b) = (end(corner, other, face) for other in others)
            size = 1.35 * math.dist(p, q)
            line = []
            for i in range(11):
                x = i / 10
                h = (1 + 2 * x) * (1 - x) ** 2, x * (1 - x) ** 2, x * x * (3 - 2 * x), x * x * (1 - x)
                line.append(unit(tuple(h[0] * p[n] + h[1] * size * t[n] + h[2] * q[n] + h[3] * size * s[n]
                                       for n in range(3))))
            pieces.append(Piece((a, b), [(line[i], line[i + 1], i / 10, low, high) for i in range(10)]))
    return pieces


def web_times(pieces, rng):
    """Veins grow along the straps from a few places. Returns the time at both ends and the way through."""
    links = {}
    lengths = []
    for piece in pieces:
        length = sum(math.dist(c[0], c[1]) for c in piece.chords) * rng.uniform(.7, 1.4)
        lengths.append(length)
        a, b = piece.ends
        links.setdefault(a, []).append((b, length))
        links.setdefault(b, []).append((a, length))
    joints = sorted(links, key=repr)
    times = {}
    queue = [(.12 * i, i, joint) for i, joint in enumerate(rng.sample(joints, 8))]
    count = len(queue)
    heapq.heapify(queue)
    while queue:
        time, _, joint = heapq.heappop(queue)
        if joint in times:
            continue
        times[joint] = time
        for other, length in links[joint]:
            count += 1
            heapq.heappush(queue, (time + length, count, other))
    scale = .82 * WEB_END / max(times.values())
    return [(times[p.ends[0]] * scale, times[p.ends[1]] * scale, length * scale)
            for p, length in zip(pieces, lengths)]


def straps(rng):
    """Every piece as its bounding ball and chords. A chord: start, step, inverse squared length, times at both
    ends, levels at both ends."""
    pieces = knot(rng)
    result = []
    for piece, (first, second, length) in zip(pieces, web_times(pieces, rng)):
        def time(x):
            return min(first + x * length, second + (1 - x) * length)

        chords = []
        for p, q, x, low, high in piece.chords:
            step = add(q, p, -1)
            chords.append((p, step, 1 / dot(step, step), time(x), time(x + .1),
                           low + (high - low) * x, low + (high - low) * (x + .1)))
        result.append(chords)
    return result


class Buckets:
    """Points of the ball sorted into cubes, to find the ones near a place."""

    def __init__(self, size):
        self.size, self.cubes = size, {}

    def key(self, p):
        return tuple(math.floor(x / self.size) for x in p)

    def add(self, p, item):
        self.cubes.setdefault(self.key(p), []).append((p, item))

    def near(self, p, reach):
        """Items closer than `reach`."""
        low, high = self.key(add(p, (reach,) * 3, -1)), self.key(add(p, (reach,) * 3))
        return [item for x in range(low[0], high[0] + 1) for y in range(low[1], high[1] + 1)
                for z in range(low[2], high[2] + 1) for q, item in self.cubes.get((x, y, z), ())
                if math.dist(p, q) < reach]


def web(pieces, rng):
    """Veins along the straps and side branches between them, as on a snowflake. A branch grows until it meets
    another vein. A vein: start, step, inverse squared length, times at both ends."""
    veins = Buckets(.1)
    taken = Buckets(.05)
    queue = []
    count = 0

    def put(p, q, first, second, owner):
        step = add(q, p, -1)
        veins.add(add(p, step, .5), (p, step, 1 / dot(step, step), first, second))
        for x in (0., .5, 1.):
            taken.add(add(p, step, x), (first + (second - first) * x, owner))

    def sprout(p, along, time, rank, owner):
        nonlocal count
        side = (p[1] * along[2] - p[2] * along[1], p[2] * along[0] - p[0] * along[2],
                p[0] * along[1] - p[1] * along[0])
        for sign in (-1, 1):
            count += 1
            way = unit(add(tuple(.55 * x for x in along), side, sign * rng.uniform(.7, 1.)))
            heapq.heappush(queue, (time + rng.uniform(0, .02), count, p, way, rank, 0, (owner, count)))

    for index, chords in enumerate(pieces):
        gone = rng.uniform(.05, .25)
        for p, step, inverse, first, second, *_ in chords:
            put(p, add(p, step), first, second, index)
            gone += math.sqrt(1 / inverse)
            if gone > .36:
                gone = 0.
                sprout(p, unit(step if second > first else tuple(-x for x in step)), first, 1, index)
    length = .060
    pace = .30  # Progress for a vein as long as the radius.
    while queue:
        time, _, p, way, rank, steps, owner = heapq.heappop(queue)
        q = unit(add(p, way, length))
        family = owner[0], owner
        # Near its root a branch passes by the vein it leaves.
        if any(other not in family or steps > 2 and other == owner[0]
               for _, other in taken.near(q, .055)) and steps > 0:
            continue
        put(p, q, time, time + pace * length, owner)
        if steps + 1 >= (9 if rank == 1 else 3):
            continue
        way = unit(add(add(q, p, -1), unit(tuple(rng.uniform(-1, 1) for _ in range(3))), .10 * length))
        count += 1
        heapq.heappush(queue, (time + pace * length, count, q, way, rank, steps + 1, owner))
        if rank == 1 and steps % 4 == 3:
            sprout(q, way, time + pace * length, 2, owner)
    return veins


def scales(veins, rng):
    """Scales in the order they lie on each other, the closest to a vein on top. A scale: its rank, middle,
    direction away from the vein and the progress at which it starts to grow."""
    result = Buckets(.1)
    total = round(4 * math.pi / (.87 * SCALE_GAP ** 2))
    for i in range(total):
        z = 1 - (2 * i + 1) / total
        r, angle = math.sqrt(1 - z * z), i * math.pi * (3 - math.sqrt(5))
        middle = unit(add((r * math.cos(angle), r * math.sin(angle), z),
                          tuple(rng.uniform(-1, 1) for _ in range(3)), .030))
        reach = .15
        while not (near := veins.near(middle, reach)):
            reach *= 1.5
        (d, t), vein = min(((chord_distance(v, middle), v) for v in near), key=lambda item: item[0])
        away = add(middle, add(vein[0], vein[1], t), -1)
        away = unit(add(away, middle, -dot(away, middle)))
        start = vein[3] + (vein[4] - vein[3]) * t + .05 + .9 * d + rng.uniform(0, .12)
        result.add(middle, (d + rng.uniform(0, .01), middle, away, start))
    return result


def chord_distance(chord, p):
    start, step, inverse = chord[:3]
    x, y, z = p[0] - start[0], p[1] - start[1], p[2] - start[2]
    t = max(0., min(1., (x * step[0] + y * step[1] + z * step[2]) * inverse))
    return math.sqrt((x - t * step[0]) ** 2 + (y - t * step[1]) ** 2 + (z - t * step[2]) ** 2), t


def groove(x, middle, half):
    """Depth of a cut line across a coordinate, from 0 to 1."""
    return fade(max(0., 1 - abs(x - middle) / half))


def strap_height(d):
    """A flat strap with rounded shoulders and a line cut along both edges."""
    x = d / STRAP
    return .92 - .34 * x ** 6 - .40 * groove(x, .62, .20)


def wood(p, grain, side):
    """Tone of the wood from dark to light: rings around a slanted axis, fibres along it and two knots."""
    x, y, z = p
    # Turn the axis of the trunk away from the poles of the map.
    a, b, c = .80 * x + .60 * z, y, .80 * z - .60 * x
    bend = .07 * math.sin(2.1 * c + 1.3 * a) + .05 * math.sin(3.7 * b - 1.9 * c + 1.)
    radius = math.hypot(a - .52 + bend, b + .33 + .06 * math.sin(2.6 * c))
    for knot_at, size in (((.36, -.74, .57), .30), ((-.62, .55, -.56), .24)):
        d = math.dist(p, knot_at) / size
        radius += .55 * size * math.exp(-1.6 * d * d)
    phase = 6 * radius % 1
    ring = phase ** 3 if phase < .9 else .729 * (1 - (phase - .9) / .1)
    angle = math.atan2(b, a) / math.tau
    column = int((angle * 3 + .11 * c) * side) % side
    row = int((.10 * c + .5) * side) % side
    fibre = (grain[4 * (row * side + column)] - 128) / 128
    broad = math.sin(1.7 * a + 2.3 * b - 1.1 * c)
    tone = .86 - .66 * ring + .16 * fibre + .07 * broad
    for knot_at, size in (((.36, -.74, .57), .30), ((-.62, .55, -.56), .24)):
        d = math.dist(p, knot_at) / size
        tone -= .55 * math.exp(-(2.6 * d) ** 2)
    return max(0., min(1., tone))


def ball_pages(side, grain, run=map):
    """Start to compute both halves of the ball. `run` can spread them over processes."""
    rng = random.Random(77)
    pieces = straps(rng)
    veins = web(pieces, rng)
    cover = scales(veins, rng)
    return run(ball_page, (side, side), (grain, grain), (pieces,) * 2, (veins,) * 2, (cover,) * 2, (0, 1))


def ball_layers(pages):
    """A layer for each half. R: progress at which a point turns into gold, G: height of the engraving,
    B: tone of the wood, A: patina in the recesses. The third layer is shared, RG for the first half and BA for
    the second: progress at which the scales melt into the engraving, height of the veins and scales."""
    pages = [[value or (0.,) * 6 for value in page] for page in pages]
    pack = [bytearray(round(255 * max(0., min(1., v))) for value in page for v in value) for page in pages]
    layers = [bytearray(b"".join(page[i:i + 4] for i in range(0, len(page), 6))) for page in pack]
    return layers + [bytearray(b"".join(page[i + 4:i + 6] for i in range(0, len(pack[0]), 6) for page in pack))]


def ball_page(side, grain, pieces, veins, cover, page):
    values = [None] * (side * side)
    for top in range(0, side, CELL):
        for left in range(0, side, CELL):
            x, y = (left + CELL / 2) / side, (top + CELL / 2) / side
            if math.hypot(x - .5, y - .5) > .5 + CELL / side:
                continue  # The corners show nothing.
            centre = ball_direction(x, y, page)
            reach = GILD_REACH + .75 * CELL * BALL_MAP_SPAN / side
            near = [chords for chords in ([c for c in piece if chord_distance(c, centre)[0] < reach]
                                          for piece in pieces) if chords]
            margin = .75 * CELL * BALL_MAP_SPAN / side
            lines = veins.near(centre, margin + .11)
            plates = sorted(cover.near(centre, margin + SCALE))
            for j in range(top, top + CELL):
                for i in range(left, left + CELL):
                    p = ball_direction((i + .5) / side, (j + .5) / side, page)
                    k = j * side + i
                    values[k] = ball_point(p, near, lines, plates, (grain[4 * k] - 128) / 128, wood(p, grain, side))
    return values


def growth(p, lines, plates):
    """Progress at which a vein or a scale reaches the point, and the height there."""
    gilded, height = .80, .30
    for _, middle, away, start in plates:
        offset = add(p, middle, -1)
        d = math.sqrt(dot(offset, offset)) / SCALE
        if d < 1:
            # A scale grows from the vein outwards. Its far end lies on the next scales.
            along = .5 + .5 * dot(offset, away) / SCALE
            gilded = min(.80, start + .13 * along)
            height = (.25 + .50 * along) * (1 - .5 * d ** 8)
            break
    for vein in lines:
        d, t = chord_distance(vein, p)
        if d < 1.6 * VEIN:
            gilded = min(gilded, vein[3] + (vein[4] - vein[3]) * t + VEIN_SLOPE * d * d / VEIN)
            height = max(height, .95 - .5 * (d / VEIN) ** 2)
    return gilded, height


def ball_point(p, near, lines, plates, rough, tone):
    level, closest, reached = -9., GILD_REACH, WEB_END
    for chords in near:
        d, above, time = GILD_REACH, 0., WEB_END
        for chord in chords:
            distance, t = chord_distance(chord, p)
            if distance < d:
                d, above = distance, chord[5] + (chord[6] - chord[5]) * t
                time = chord[3] + (chord[4] - chord[3]) * t
        # The strap on top hides the others, together with the shadow along its edges. Two parts of one
        # strap meet at the same level.
        if d < STRAP + STRAP_GAP and (above > level + .6 or (above > level - .6 and d < closest)):
            level, closest, reached = above, d, time
        elif d < closest and closest >= STRAP + STRAP_GAP:
            closest, reached = d, time
    if closest < STRAP:
        height = strap_height(closest)
        patina = 1.5 * (.92 - height)
    elif closest < STRAP + STRAP_GAP:
        height, patina = .10, 1.
    else:
        # The ground repeats the outline of the straps in a line and is punched further away.
        line = groove(closest, .285, .045)
        punched = fade(max(0., min(1., (closest - .36) / .06)))
        height = .42 - .26 * line + .20 * rough * punched
        patina = .14 + .80 * line + punched * (.30 - .5 * rough)
    gilded, relief = growth(p, lines, plates)
    # The veins along the straps widen into them, then the ground closes.
    widened = .40 + .85 * reached + 1.2 * min(closest, STRAP) + .60 * max(0., closest - STRAP)
    melted = max(gilded + .03, min(.96, widened))
    return .02 + gilded, height, tone, patina, melted, relief
