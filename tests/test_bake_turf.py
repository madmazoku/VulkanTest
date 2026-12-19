"""Checks for the generated material consumed by TurfTexture."""

import math
import unittest

from tools import bake_turf


class TurfChecks(unittest.TestCase):
    def test_stroke_wraps_both_edges(self):
        def tile(start):
            data = [0.0] * 16 ** 2
            bake_turf.blade(data, 16, start, start, math.pi / 4, 9, 2, 0.3)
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
        first = bake_turf.bake(side)
        self.assertEqual(first, bake_turf.bake(side))
        levels = list(bake_turf.mip_chain(first, side))
        self.assertEqual([len(m) for m in levels], [4 * (side >> i) ** 2 for i in range(7)])
        for channel in (2, 3):
            self.assertGreater(max(first[channel::4]) - min(first[channel::4]), 100)
            self.assertAlmostEqual(levels[-1][channel], 127.5, delta=1.5)

    def test_tip_normals_are_neutral_off_blades(self):
        tips = bake_turf.tips()
        self.assertEqual(tips, bake_turf.tips())
        self.assertEqual(len(tips), 4 * bake_turf.SIDE ** 2)
        self.assertIn(255, tips[3::4])
        for x, y, tone, alpha in zip(*(tips[k::4] for k in range(4))):
            self.assertLessEqual(tone, alpha)
            if not alpha:
                self.assertEqual((x, y), (128, 128))

    def test_plant_groups_are_repeatable_and_fit_rotated_cells(self):
        pages = bake_turf.plants()
        self.assertEqual(pages, bake_turf.plants())
        leaves, bends, first, second, curls = pages
        side = bake_turf.SIDE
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

    def test_bad_tile_is_rejected_before_upload(self):
        for side, size in [(0, 0), (3, 36), (4, 63)]:
            with self.assertRaises(ValueError):
                list(bake_turf.mip_chain(bytes(size), side))
