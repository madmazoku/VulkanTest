"""Install a desktop build into a fresh staging directory and archive it."""
import argparse
import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import tarfile
import zipfile
import sys
sys.dont_write_bytecode = True
from version import ROOT, metadata


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--build", type=Path, required=True)
    parser.add_argument("--platform", choices=["windows-x64", "steamdeck-x64"], required=True)
    parser.add_argument("--version")
    parser.add_argument("--output", type=Path, default=ROOT / "out" / "releases")
    args = parser.parse_args()
    info = metadata(args.version)
    label = f"VulkanTest-{info['version']}-{args.platform}"
    stage = ROOT / "out" / "packages" / label
    if stage.exists():
        raise SystemExit(f"Staging directory already exists: {stage}; choose a new version or remove it explicitly")
    cmake = shutil.which("cmake")
    if not cmake and os.name == "nt":
        vswhere = Path(os.environ["ProgramFiles(x86)"]) / "Microsoft Visual Studio/Installer/vswhere.exe"
        installation = subprocess.check_output([str(vswhere), "-latest", "-products", "*", "-property", "installationPath"], text=True).strip()
        cmake = str(Path(installation) / "Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/cmake.exe")
    if not cmake:
        raise SystemExit("cmake not found")
    subprocess.run([cmake, "--install", str(args.build), "--config", "Release", "--prefix", str(stage)], check=True)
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
