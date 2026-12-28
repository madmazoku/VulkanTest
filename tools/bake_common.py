"""Math and shared constants used by the periodic texture bakers."""

from pathlib import Path
import re

SIDE = 512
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


def over(data, start, values, alpha):
    for k, value in enumerate(values, start):
        data[k] = round(data[k] + (value - data[k]) * alpha)


def write_slopes(layer, channel, height, side):
    # Differentiate the wrapped height so both sides of a seam share a normal.
    for y in range(side):
        for x in range(side):
            i = y*side + x
            dx = height[y*side + (x+1) % side] - height[y*side + (x-1) % side]
            dy = height[(i+side) % len(height)] - height[i-side]
            layer[4*i + channel] = max(0, min(255, round(128 + 52*dx)))
            layer[4*i + channel + 1] = max(0, min(255, round(128 + 52*dy)))
