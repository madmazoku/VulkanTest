"""Bake the board texture array and write the embedded C++ header."""

from concurrent.futures import ProcessPoolExecutor
from pathlib import Path
import struct
import sys

if __package__:
    from .bake_common import SIDE, LAYERS
    from .bake_garden import bake, tips, plants
    from .bake_stone import pebble_layout, gravel, crushed_stone, stone_cells, stone_sites, stone_grain
    from .bake_altars import altars, runes
    from .bake_ball import ball_layers, ball_pages
else:
    from bake_common import SIDE, LAYERS
    from bake_garden import bake, tips, plants
    from bake_stone import pebble_layout, gravel, crushed_stone, stone_cells, stone_sites, stone_grain
    from bake_altars import altars, runes
    from bake_ball import ball_layers, ball_pages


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


def write_altar_outline(path, pixels):
    """Share exactly the base-level RGBA outline with the CPU contact query."""
    with path.open("w", encoding="ascii", newline="\n") as header:
        header.write("#pragma once\n#include <cstdint>\nnamespace vt::altar_texture {\n")
        header.write(f"inline constexpr unsigned side = {SIDE};\n")
        header.write("inline constexpr std::uint32_t pixels[] = {\n")
        for i in range(0, len(pixels), 64):
            header.write("".join(f"0x{v:08x}," for v, in struct.iter_unpack("<I", pixels[i:i + 64])) + "\n")
        header.write("};\n}\n")


def bake_layers(run, outline_path):
    """Mip chains of all layers. `run` maps a function over arguments, best in other processes."""
    stones = pebble_layout(SIDE)
    grain = stone_grain(SIDE)
    ball_halves = ball_pages(SIDE, grain, run)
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
    if outline_path is not None:
        write_altar_outline(outline_path, altar_outlines)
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
    place("ballLayer", *ball_layers(ball_halves))
    if None in baked:
        raise ValueError(f"Texture layer {baked.index(None)} is empty")
    return [mip_chain(layer, SIDE) for layer in baked]


def write_header(path, outline_path=None):
    # The ball takes as long as everything else together, so it runs beside it.
    with ProcessPoolExecutor(2) as pool:
        layers = bake_layers(pool.map, outline_path)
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
    write_header(Path(sys.argv[1]), Path(sys.argv[2]) if len(sys.argv) > 2 else None)
