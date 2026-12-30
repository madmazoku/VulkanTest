"""Embed build-time SPIR-V in a C++ header for desktop and Android."""

import argparse
import hashlib
from pathlib import Path
import struct


def spirv_words(path):
    binary = path.read_bytes()
    if not binary or len(binary) % 4:
        raise ValueError(f"SPIR-V size must be a non-zero multiple of 4 bytes: {path}")
    words = [word for (word,) in struct.iter_unpack("<I", binary)]
    if words[0] != 0x07230203:
        raise ValueError(f"Invalid SPIR-V file: {path}")
    return words


def parse_shader(value):
    name, separator, path = value.partition("=")
    if not separator or not name.isidentifier() or not path:
        raise argparse.ArgumentTypeError("expected NAME=PATH with a C++ identifier NAME")
    return name, Path(path)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    parser.add_argument("shaders", nargs="+", type=parse_shader, metavar="NAME=PATH")
    args = parser.parse_args()

    lines = ["#pragma once", "#include <cstdint>", "namespace vt::shaders {"]
    digest = hashlib.sha256()
    for name, path in args.shaders:
        words = spirv_words(path)
        digest.update(path.read_bytes())
        lines.append(f"inline constexpr std::uint32_t {name}[] = {{")
        for start in range(0, len(words), 8):
            lines.append("    " + ", ".join(f"0x{word:08x}" for word in words[start:start + 8]) + ",")
        lines.append("};")
    lines.append("// Changes with any shader.")
    lines.append(f"inline constexpr std::uint64_t fingerprint = 0x{digest.hexdigest()[:16]};")
    lines.append("}")
    args.output.write_text("\n".join(lines) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()
