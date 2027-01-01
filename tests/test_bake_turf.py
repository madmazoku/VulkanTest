"""Checks for the generated material consumed by TurfTexture."""

import math
from pathlib import Path
import tempfile
import unittest

from tools import bake_altars, bake_ball, bake_common, bake_garden, bake_stone, bake_turf


class TurfChecks(unittest.TestCase):
    def test_stroke_wraps_both_edges(self):
        def tile(start):
            data = [0.0] * 16 ** 2
            bake_garden.blade(data, 16, start, start, math.pi / 4, 9, 2, 0.3)
            return data

        wrapped, centered = tile(13), tile(5)
        self.assertGreater(wrapped[0], 0)
        for y in range(16):
            for x in range(16):
                self.assertAlmostEqual(wrapped[16 * y + x],
                                       centered[16 * ((y + 8) % 16) + (x + 8) % 16])

    def test_mips_average_each_channel_and_cover_the_full_tile(self):
        source = bytes(range(64))
        levels = list(bake_turf.mip_chain(source, 4))
        self.assertEqual(levels, [source, bytes([10, 11, 12, 13, 18, 19, 20, 21,
                                                 42, 43, 44, 45, 50, 51, 52, 53]),
                                  bytes([30, 31, 32, 33])])

    def test_repeatable_bake_and_neutral_distant_slopes(self):
        side = 64
        first = bake_garden.bake(side)
        self.assertEqual(first, bake_garden.bake(side))
        levels = list(bake_turf.mip_chain(first, side))
        self.assertEqual([len(m) for m in levels], [4 * (side >> i) ** 2 for i in range(7)])
        for channel in (2, 3):
            self.assertGreater(max(first[channel::4]) - min(first[channel::4]), 100)
            self.assertAlmostEqual(levels[-1][channel], 127.5, delta=1.5)

    def test_tip_normals_are_neutral_off_blades(self):
        tips = bake_garden.tips()
        self.assertEqual(tips, bake_garden.tips())
        self.assertEqual(len(tips), 4 * bake_common.SIDE ** 2)
        self.assertIn(255, tips[3::4])
        for x, y, tone, alpha in zip(*(tips[k::4] for k in range(4))):
            self.assertLessEqual(tone, alpha)
            if not alpha:
                self.assertEqual((x, y), (128, 128))

    def test_plant_groups_are_repeatable_and_fit_rotated_cells(self):
        pages = bake_garden.plants()
        self.assertEqual(pages, bake_garden.plants())
        leaves, bends, first, second, curls = pages
        side = bake_common.SIDE
        for layer in pages:
            self.assertEqual(len(layer), 4 * side * side)
        for layer, normals, offset, count in [(leaves, bends, 0, 4), (first, curls, 0, 2),
                                                (second, curls, 2, 2)]:
            tile = side // count
            self.assertGreaterEqual(tile, 128 if layer is leaves else 256)
            groups = [bytearray() for _ in range(count * count)]
            for i in range(0, len(layer), 4):
                y, x = divmod(i // 4, side)
                groups[count * (y // tile) + x // tile].extend(layer[i:i + 4])
                r, g, b, a = layer[i:i + 4]
                self.assertLessEqual(max(r, g, b), a)
                if not a:
                    self.assertEqual(normals[i + offset:i + offset + 2], bytes([128, 128]))
                    continue
                # Leave a transparent texel on every side at the last used mip (8x8).
                center = (tile - 1) / 2
                radius = math.hypot(x % tile - center, y % tile - center)
                self.assertLess(radius, tile * 0.375)
            self.assertTrue(all(any(g) for g in groups))
            self.assertEqual(len(set(map(bytes, groups))), len(groups))

    def test_gravel_is_periodic_and_keeps_glass_rare(self):
        side = bake_common.SIDE
        stones = bake_stone.pebble_layout(side)
        self.assertEqual(stones, bake_stone.pebble_layout(side))
        share = sum(glass for _, _, _, glass in stones) / len(stones)
        self.assertTrue(.02 <= share <= .04)
        color, relief, placement = bake_stone.gravel(side, stones)
        self.assertEqual(len(color), len(relief))
        self.assertEqual(len(color), len(placement))
        self.assertEqual(len(relief), 4 * side**2)
        for x, y, _, glass in stones:
            k = 4 * (int(y)*side + int(x))
            self.assertEqual(color[k + 3], 255 if glass else 0)
            self.assertEqual(relief[k + 2], 255)
        # A covered texel must address a real centre, even near the edge of
        # the tile. An interpolated address could split a stone across finishes.
        centers = {(round(4*x) % (4*side), round(4*y) % (4*side)) for x, y, _, _ in stones}
        for k in range(0, len(placement), 4):
            if not relief[k + 2]:
                continue
            y, x = divmod(k // 4, side)
            u, v = placement[k] - 128, placement[k + 1] - 128
            self.assertIn(((4*x + 2 + u) % (4*side), (4*y + 2 + v) % (4*side)), centers)
            if relief[k + 2] == 255:
                self.assertLessEqual(math.hypot(u, v), 4 * 16)
        for value in list(bake_turf.mip_chain(relief, side))[-1][:2]:
            self.assertAlmostEqual(value, 128, delta=1)

    def test_pebble_across_corner_probes_a_single_centre(self):
        side = 64
        _, soil, base = bake_stone.gravel(side, [])
        for glass in (False, True):
            color, relief, placement = bake_stone.gravel(side, [(.25, 0, 12, glass)])
            # A discarded stone must leave the original soil tone and slope.
            self.assertEqual(relief[3::4], soil[3::4])
            self.assertEqual(placement[2::4], base[2::4])
            self.assertEqual(placement[3::4], base[3::4])
            self.assertIn(255, relief[2::4])
            for y in range(-16, 16):
                for x in range(-16, 16):
                    k = 4 * ((y % side) * side + x % side)
                    cover = relief[k + 2]
                    self.assertEqual(color[k + 3], cover if glass else 0)
                    if cover:
                        self.assertEqual(x + .5 + (placement[k] - 128) / 4, .25)
                        self.assertEqual(y + .5 + (placement[k + 1] - 128) / 4, 0)

    def test_crushed_stone_wraps_across_a_corner(self):
        side = 64
        soil = bake_stone.crushed_stone(side, [])
        wrapped = bake_stone.crushed_stone(side, [(0, 0, 12, False)])
        centered = bake_stone.crushed_stone(side, [(32, 32, 12, False)])
        self.assertIn(255, wrapped[1::4])
        for y in range(side):
            for x in range(side):
                a = 4 * (y * side + x)
                b = 4 * (((y + 32) % side) * side + (x + 32) % side)
                self.assertEqual(wrapped[a + 1], centered[b + 1])
                # Subtract the fixed soil grain before comparing the raised
                # facets. Rounding each slope can cost one unit per sample.
                for axis in (2, 3):
                    self.assertAlmostEqual(wrapped[a + axis] - soil[a + axis],
                                           centered[b + axis] - soil[b + axis], delta=2)

    def test_crushed_stone_keeps_soil_exposed_and_has_neutral_distant_slopes(self):
        side = 128
        stones = bake_stone.pebble_layout(side)
        layer = bake_stone.crushed_stone(side, stones)
        self.assertEqual(layer, bake_stone.crushed_stone(side, stones))
        self.assertEqual(len(layer), 4 * side**2)
        fraction = sum(layer[1::4]) / (255 * side**2)
        self.assertTrue(.15 < fraction < .45)
        average = list(bake_turf.mip_chain(layer, side))[-1]
        for axis in (2, 3):
            self.assertAlmostEqual(average[axis], 128, delta=1)

    def test_fieldstone_cells_match_nearest_pair_across_tile_edges(self):
        side = 32
        sites = bake_stone.stone_sites()
        self.assertEqual(sites, bake_stone.stone_sites())
        cells = bake_stone.stone_cells(side, sites)
        # Reference without spatial bins. An incorrect neighbour can leave
        # the tint intact but put the bevel on the wrong side of a joint.
        for j in range(side):
            for i in range(side):
                x, y = (i + .5) * 8 / side, (j + .5) * 8 / side
                offsets = ((math.remainder(x-a, 8), math.remainder(y-b, 8), tint)
                           for a, b, tint in sites)
                first, second = sorted((math.hypot(dx, dy), dx, dy, tint)
                                       for dx, dy, tint in offsets)[:2]
                k = 4 * (j * side + i)
                self.assertEqual(cells[k + 3], first[3])
                self.assertAlmostEqual(cells[k] / 255, (second[0] - first[0]) / 2, delta=.5 / 255)
                for axis in (1, 2):
                    slope = (second[axis] / second[0] - first[axis] / first[0]) / 2
                    self.assertAlmostEqual((cells[k + axis] - 128) / 127, slope, delta=.5 / 127)

    def test_fieldstone_spacing_is_similar_along_axes_and_diagonals(self):
        side = 128
        # Bake unique IDs in the tint channel so two stones of the same
        # shade still count as a joint. Compare equal lengths of wall.
        sites = [(x, y, i) for i, (x, y, _) in enumerate(bake_stone.stone_sites())]
        ids = bake_stone.stone_cells(side, sites)[3::4]
        counts = []
        for dx, dy in ((1, 0), (0, 1), (1, 1), (1, -1), (2, 1), (-1, 2)):
            crossings = sum(ids[y * side + x] != ids[((y + dy) % side) * side + (x + dx) % side]
                            for y in range(side) for x in range(side))
            counts.append(crossings / math.hypot(dx, dy))
        self.assertLess(max(counts), 1.05 * min(counts))

    def test_mineral_grain_is_repeatable_and_distant_normals_are_neutral(self):
        side = 128
        grain = bake_stone.stone_grain(side)
        self.assertEqual(grain, bake_stone.stone_grain(side))
        average = list(bake_turf.mip_chain(grain, side))[-1]
        for channel in range(4):
            self.assertGreater(max(grain[channel::4]) - min(grain[channel::4]), 100)
        # Only blue and alpha perturb the light normal. The coarser fields
        # in red and green give the rock its uneven tint and course height.
        for channel in (2, 3):
            self.assertAlmostEqual(average[channel], 128, delta=1)

    def test_altar_masks_include_the_whole_arrow_and_keep_the_corners_open(self):
        side = 128
        grain = bake_stone.stone_grain(side)
        *slabs, masks, profiles = bake_altars.altars(side, grain)
        self.assertEqual(len(slabs), 3)
        self.assertEqual(len(set(map(bytes, slabs))), 3)
        for kind, reach in enumerate(bake_altars.per_altar("ArrowReach")):
            # The maze and GardenGrid reserve these bounds (src/shared/altar_shape.h).
            arms = set()
            for i, edge in enumerate(masks[kind::4]):
                x = ((i % side + .5) / side - .5) * bake_altars.ALTAR_SPAN
                y = ((i // side + .5) / side - .5) * bake_altars.ALTAR_SPAN
                r = math.hypot(x, y)
                if r < 1.0:
                    self.assertGreater(edge, 128)
                if r > reach or min(abs(x), abs(y)) > .91:
                    self.assertLess(edge, 128)
                if edge < 128:
                    self.assertEqual(profiles[i*4 + kind], 0)
                if slabs[kind][4*i + 1] > 128:
                    self.assertGreater(edge, 128)
                    if r > 1.48:
                        arms.add(round(math.atan2(y, x) * 2 / math.pi) % 4)
            self.assertEqual(arms, {0, 1, 2, 3})
            self.assertGreater(max(profiles[kind::4]), 240)
            self.assertGreater(max(slabs[kind][2::4]), 165)

    def test_arrow_stones_clear_the_rim_and_have_radial_shafts(self):
        for kind, pieces, shaft in [(0, 3, 1), (1, 3, 2), (2, 4, 2)]:
            # Measure the unweathered profile along a spoke, including the disc.
            cuts = []
            inside = False
            for i in range(1001):
                x = i / 500
                stone = bake_altars.altar_block(kind, x, 0, 0, 0)[0] > 0
                if stone != inside:
                    cuts.append(x)
                    inside = stone
            self.assertEqual(len(cuts), 2 * pieces)
            self.assertGreater(cuts[2] - cuts[1], .06)
            low, high = cuts[2 * shaft:2 * shaft + 2]
            mid = (low + high) / 2
            half_width = next(i / 500 for i in range(150)
                              if bake_altars.arrow_stones(kind, mid, i / 500)[0] <= 0)
            self.assertGreaterEqual(high - low, 2 * half_width)

    def test_checkpoint_heads_share_a_rounded_profile(self):
        for offset in (0., .04, .13, .19):
            for lateral in (0., .035, .07, .105):
                inner = bake_altars.arrow_stones(2, 1.190 + offset, lateral)
                outer = bake_altars.arrow_stones(2, 1.805 - offset, lateral)
                for a, b in zip(inner, outer):
                    self.assertAlmostEqual(a, b)

    def test_altar_channels_and_rim_joints_match_the_three_layouts(self):
        # Start (55.5%) and Checkpoint (56%) use 8 alternating 60/30-degree rim stones;
        # Goal (80%) uses 12 equal 30-degree rim stones with joints on the arrow axes.
        for kind, band in enumerate(bake_altars.ALTAR_CHANNEL):
            _, joint, _, _, channel = bake_altars.altar_block(kind, 0., band, 0., 0.)
            self.assertEqual(channel, 1.)
            self.assertEqual(joint, 0.)
            r_mid = bake_altars.RUNE_RING_MID[kind]
            # Every 30-degree rune slot centre sits clear of radial joints.
            for slot in range(12):
                a = math.radians(15 + 30 * slot)
                _, slot_joint, _, _, slot_ch = bake_altars.altar_block(
                    kind, math.sin(a) * r_mid, math.cos(a) * r_mid, 0., 0.)
                self.assertEqual(slot_ch, 0.)
                self.assertGreater(slot_joint, .07)
            # Check expected joint angles vs solid centres on the rim.
            axis_joint = bake_altars.altar_block(kind, 0., r_mid, 0., 0.)[1]
            thirty_joint = bake_altars.altar_block(
                kind, math.sin(math.radians(30)) * r_mid, math.cos(math.radians(30)) * r_mid, 0., 0.)[1]
            if kind == 1:
                self.assertAlmostEqual(axis_joint, 0., delta=1e-6)
                self.assertLess(thirty_joint, .016)
            else:
                self.assertGreater(axis_joint, .10)
                self.assertLess(thirty_joint, .016)

    def test_elder_futhark_atlas_has_24_distinct_bordered_glyphs(self):
        self.assertEqual(len(bake_altars.ELDER_FUTHARK), 24)
        side = 256
        atlas = bake_altars.runes(side)
        self.assertEqual(atlas, bake_altars.runes(side))
        self.assertEqual(len(atlas), 4 * side * side)
        cell_w, cell_h = side // 8, side // 4
        cells = []
        for idx in range(24):
            col, row = idx % 8, idx // 8
            buf = bytearray()
            for j in range(cell_h):
                for i in range(cell_w):
                    k = 4 * ((row * cell_h + j) * side + col * cell_w + i)
                    buf.extend(atlas[k:k + 4])
                    # Keep a clean zero-SDF gutter on every cell edge.
                    if i in (0, cell_w - 1) or j in (0, cell_h - 1):
                        self.assertEqual(atlas[k], 0)
                        self.assertEqual(atlas[k + 1], 0)
                        self.assertEqual((atlas[k + 2], atlas[k + 3]), (128, 128))
            self.assertGreater(max(buf[1::4]), 215)
            cells.append(bytes(buf))
        self.assertEqual(len(set(cells)), 24)
        avg = list(bake_turf.mip_chain(atlas, side))[-1]
        for ch in (2, 3):
            self.assertAlmostEqual(avg[ch], 128, delta=1)

    def test_every_elder_futhark_glyph_clears_all_altar_joints_and_channels(self):
        grain = bake_stone.stone_grain(bake_common.SIDE)
        for kind in range(3):
            rmid = bake_altars.RUNE_RING_MID[kind]
            hh = bake_altars.RUNE_HALF_HEIGHT[kind]
            for slot in range(12):
                a = math.radians(15 + 30 * slot)
                rad = (math.sin(a), math.cos(a))
                tan = (math.cos(a), -math.sin(a))
                for coords in bake_altars.ELDER_FUTHARK:
                    for i in range(0, len(coords), 2):
                        for t in (0., .5, 1.):
                            gx = coords[i][0] * (1 - t) + coords[i + 1][0] * t
                            gy = coords[i][1] * (1 - t) + coords[i + 1][1] * t
                            for dx, dy in ((0., 0.), (.11, 0.), (-.11, 0.), (0., .11), (0., -.11)):
                                u, v = (gx + dx) * hh, (gy + dy) * hh
                                px = rad[0] * (rmid + v) + tan[0] * u
                                py = rad[1] * (rmid + v) + tan[1] * u
                                ix = max(0, min(bake_common.SIDE - 1, int((px / bake_altars.ALTAR_SPAN + .5) * bake_common.SIDE)))
                                iy = max(0, min(bake_common.SIDE - 1, int((py / bake_altars.ALTAR_SPAN + .5) * bake_common.SIDE)))
                                k = 4 * (iy * bake_common.SIDE + ix)
                                g_x, g_y, grit, _ = (val - 128 for val in grain[k:k + 4])
                                warp = (.032 * g_x + .014 * g_y) / 128
                                chip = (.024 * g_y + .012 * grit) / 128
                                _, joint, _, _, ch = bake_altars.altar_block(kind, px, py, warp, chip)
                                self.assertEqual(ch, 0.)
                                self.assertGreater(joint, .035)

    def test_ball_grows_scales_before_they_melt_into_the_engraving(self):
        side = 64
        front, back, growth = bake_ball.ball_layers(bake_ball.ball_pages(side, bake_stone.stone_grain(side)))
        for half, melting in ((front, growth[::4]), (back, growth[2::4])):
            points = [(gilded, melted) for gilded, height, melted in zip(half[::4], half[1::4], melting) if height]
            # The ends of the slider show pure wood and the finished engraving.
            self.assertGreater(min(gilded for gilded, _ in points), .01 * 255)
            self.assertLessEqual(max(melted for _, melted in points), .96 * 255 + 1)
            self.assertTrue(all(gilded < melted for gilded, melted in points))
            # No step of the slider changes a large part of the ball at once.
            for times in zip(*points):
                for start in range(0, 256, 13):
                    self.assertLess(sum(start <= time < start + 13 for time in times), .25 * len(points))

    def test_ball_halves_meet_at_the_equator(self):
        for step in range(16):
            u, v = (.5 + math.sqrt(2) * f(math.tau * step / 16) / bake_ball.BALL_MAP_SPAN for f in (math.cos, math.sin))
            self.assertLess(math.dist(bake_ball.ball_direction(u, v, 0), bake_ball.ball_direction(u, v, 1)), 1e-6)

    def test_bad_tile_is_rejected_before_upload(self):
        for side, size in [(0, 0), (3, 36), (4, 63)]:
            with self.assertRaises(ValueError):
                list(bake_turf.mip_chain(bytes(size), side))

    def test_unsupported_shared_const_is_rejected(self):
        with tempfile.TemporaryDirectory() as folder:
            header = Path(folder) / "bad.h"
            header.write_text("SHARED_CONST float neg = -1.0f;\n", encoding="utf-8")
            with self.assertRaises(ValueError):
                bake_common.shared_constants(header)
