"""Install a desktop build into a fresh staging directory and archive it."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import tarfile
import zipfile
import sys
sys.dont_write_bytecode = True
from version import ROOT, metadata_from_environment


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--build", type=Path, required=True)
    parser.add_argument("--platform", choices=["windows-x64", "steamdeck-x64"], required=True)
    parser.add_argument("--version")
    parser.add_argument("--output", type=Path, default=ROOT / "out" / "releases")
    args = parser.parse_args()
    info = metadata_from_environment(args.version)
    label = f"VulkanTest-{info['version']}-{args.platform}"
    stage = ROOT / "out" / "packages" / label
    if stage.exists():
        raise SystemExit(f"Staging directory already exists: {stage}; choose a new version or remove it explicitly")
    cmake = shutil.which("cmake")
    program_files = os.environ.get("ProgramFiles(x86)")
    if not cmake and os.name == "nt" and program_files:
        vswhere = Path(program_files) / "Microsoft Visual Studio/Installer/vswhere.exe"
        if vswhere.is_file():
            result = subprocess.run(
                [str(vswhere), "-latest", "-products", "*", "-property", "installationPath"],
                capture_output=True, text=True, check=False,
            )
            installation = result.stdout.strip()
            if result.returncode == 0 and installation and Path(installation).is_absolute():
                candidate = Path(installation) / "Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/cmake.exe"
                if candidate.is_file():
                    cmake = str(candidate)
    if not cmake:
        raise SystemExit("cmake not found")
    subprocess.run([cmake, "--install", str(args.build), "--config", "Release", "--prefix", str(stage)], check=True)
    try:
        built = json.loads((stage / "vulkantest-build.json").read_text(encoding="utf-8"))
    except (OSError, ValueError) as error:
        raise SystemExit("Desktop build metadata missing or invalid; rebuild before packaging") from error
    if not isinstance(built, dict) or built.get("version") != info["version"]:
        raise SystemExit("Desktop build version differs from the requested package version; rebuild it first")
    args.output.mkdir(parents=True, exist_ok=True)
    if args.platform == "windows-x64":
        archive = args.output / (label + ".zip")
        with zipfile.ZipFile(archive, "w", zipfile.ZIP_DEFLATED) as bundle:
            for path in sorted(stage.rglob("*")):
                if path.is_file():
                    bundle.write(path, str(Path(label) / path.relative_to(stage)))
    else:
        archive = args.output / (label + ".tar.gz")
        with tarfile.open(archive, "w:gz") as bundle:
            bundle.add(stage, arcname=label)
    digest = hashlib.sha256(archive.read_bytes()).hexdigest()
    archive.with_suffix(archive.suffix + ".sha256").write_text(f"{digest}  {archive.name}\n")
    print(archive)


if __name__ == "__main__":
    main()
