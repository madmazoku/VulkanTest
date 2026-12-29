"""Carved altar finishes, footprints, height fields and Elder Futhark glyphs."""

import math

if __package__:
    from .bake_common import SHAPE, fade, write_slopes
else:
    from bake_common import SHAPE, fade, write_slopes

def per_altar(size):
    """One size of the start, goal and checkpoint altars, in the order of their sites."""
    return tuple(SHAPE[kind + size] for kind in ("start", "goal", "checkpoint"))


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
    for kind in (SHAPE["startArtwork"], SHAPE["goalArtwork"], SHAPE["checkpointArtwork"]):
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
