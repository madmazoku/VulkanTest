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

    def test_bad_tile_is_rejected_before_upload(self):
        for side, size in [(0, 0), (3, 36), (4, 63)]:
            with self.assertRaises(ValueError):
                list(bake_turf.mip_chain(bytes(size), side))
