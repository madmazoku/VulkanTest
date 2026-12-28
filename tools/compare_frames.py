"""Compare two directories of frames saved by VulkanTest --capture-frames."""
import argparse
from pathlib import Path
import struct
import sys


class Frame:
    """An uncompressed 24-bit BMP, the format SDL writes for images without alpha."""

    def __init__(self, path):
        data = path.read_bytes()
        if data[:2] != b"BM" or len(data) < 54:
            raise ValueError(f"{path}: not a BMP file")
        offset, = struct.unpack_from("<I", data, 10)
        self.width, height, _, bits, compression = struct.unpack_from("<iiHHI", data, 18)
        self.height = abs(height)
        if bits != 24 or compression:
            raise ValueError(f"{path}: expected an uncompressed 24-bit image")
        self.stride = (3 * self.width + 3) // 4 * 4
        self.pixels = data[offset:offset + self.stride * self.height]
        if len(self.pixels) != self.stride * self.height:
            raise ValueError(f"{path}: truncated image")


def difference(a, b):
    """Return the largest channel difference and the number of changed pixels."""
    if a.pixels == b.pixels:
        return 0, 0
    largest = changed = 0
    for y in range(a.height):
        start = y * a.stride
        first = a.pixels[start:start + 3 * a.width]
        second = b.pixels[start:start + 3 * a.width]
        if first == second:
            continue
        channels = [abs(u - v) for u, v in zip(first, second)]
        largest = max(largest, max(channels))
        changed += sum(map(any, zip(channels[::3], channels[1::3], channels[2::3])))
    return largest, changed


def compare(before, after, tolerance=0, report=print):
    """Return the number of frames that are missing, resized or differ by more than the tolerance."""
    names = set()
    for directory in (before, after):
        actual = {path.name for path in directory.glob("frame-*.bmp")}
        manifest = directory / "frames.txt"
        if manifest.is_file():
            lines = manifest.read_text(encoding="utf-8").splitlines()
            status, *expected = lines or ["incomplete"]
            if status != "complete" or not expected or actual != set(expected):
                report(f"{directory}: incomplete capture or unexpected frame names")
                return 1
        names.update(actual)
    if not names:
        report("No frames to compare")
        return 1
    failures = 0
    for name in sorted(names):
        paths = before / name, after / name
        missing = [str(path) for path in paths if not path.is_file()]
        if missing:
            report(f"{name}: missing {', '.join(missing)}")
            failures += 1
            continue
        a, b = map(Frame, paths)
        if (a.width, a.height) != (b.width, b.height):
            report(f"{name}: {a.width}x{a.height} became {b.width}x{b.height}")
            failures += 1
            continue
        largest, changed = difference(a, b)
        if changed:
            share = 100 * changed / (a.width * a.height)
            report(f"{name}: {changed} pixels differ ({share:.3f}%), largest step {largest}")
        failures += largest > tolerance
    report(f"Compared {len(names)} frames, {failures} beyond the tolerance of {tolerance}")
    return failures


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("before", type=Path)
    parser.add_argument("after", type=Path)
    parser.add_argument("--tolerance", type=int, default=0, help="accepted step per 8-bit channel")
    options = parser.parse_args()
    return 1 if compare(options.before, options.after, options.tolerance) else 0


if __name__ == "__main__":
    sys.exit(main())
