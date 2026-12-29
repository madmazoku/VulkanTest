"""Validate release versions; emit shared metadata for CMake, Gradle and Actions."""
import argparse
import json
import os
from pathlib import Path
import re
import sys

ROOT = Path(__file__).resolve().parents[1]
NUMBER = r"(0|[1-9][0-9]*)"
BASE = re.compile(rf"{NUMBER}\.{NUMBER}\.{NUMBER}\Z")
FULL = re.compile(rf"v?({NUMBER}\.{NUMBER}\.{NUMBER})(?:-([0-9A-Za-z]+(?:[.-][0-9A-Za-z]+)*))?\Z")


def metadata(value=None, base=None, version_code=None):
    base = base if base is not None else (ROOT / "VERSION").read_text().strip()
    if not BASE.fullmatch(base):
        raise ValueError("VERSION must contain major.minor.patch without a suffix")
    value = value or base
    match = FULL.fullmatch(value)
    if not match or match.group(1) != base:
        raise ValueError(f"Version/tag must have numeric base {base}; got {value!r}")
    suffix = match.group(5)
    full = base + ("-" + suffix if suffix else "")
    major, minor, patch = map(int, base.split("."))
    if minor > 999 or patch > 999:
        raise ValueError("Android version encoding requires minor and patch <= 999")
    if version_code:
        code = int(version_code)
    else:
        stage = 999
        if suffix:
            channel = re.fullmatch(r"(dev|alpha|beta|rc)\.?([0-9]+)", suffix)
            if not channel or int(channel.group(2)) > 199:
                raise ValueError("Use devN/alphaN/betaN/rcN (N=0..199), or supply VULKANTEST_VERSION_CODE")
            stage = {"dev": 0, "alpha": 200, "beta": 400, "rc": 600}[channel.group(1)] + int(channel.group(2))
        code = (major * 1_000_000 + minor * 1000 + patch) * 1000 + stage
    if not 1 <= code <= 2_100_000_000:
        raise ValueError("Android versionCode must be between 1 and 2100000000")
    return {"version": full, "base": base, "prerelease": bool(suffix),
            "android_version_code": code}


def metadata_from_environment(value=None):
    return metadata(value, version_code=os.environ.get('VULKANTEST_VERSION_CODE'))


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--version", "--tag", dest="version")
    parser.add_argument("--json", action="store_true")
    parser.add_argument("--github-output", type=Path)
    args = parser.parse_args()
    try:
        result = metadata_from_environment(args.version)
    except ValueError as error:
        parser.error(str(error))
    if args.github_output:
        with args.github_output.open("a", encoding="utf-8") as stream:
            for key, value in result.items():
                stream.write(f"{key}={str(value).lower() if isinstance(value, bool) else value}\n")
    if args.json:
        result["python_executable"] = os.path.abspath(sys.executable)
    print(json.dumps(result) if args.json else result["version"])


if __name__ == "__main__":
    main()
