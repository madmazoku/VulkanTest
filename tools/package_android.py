"""Copy an Android APK and its version metadata into out/releases."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import sys
sys.dont_write_bytecode = True
from version import ROOT, metadata


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--configuration', choices=['debug', 'release'], default='release')
    parser.add_argument('--version')
    args = parser.parse_args()
    folder = ROOT / 'out/android/build/app/outputs/apk' / args.configuration
    built = json.loads((folder / 'output-metadata.json').read_text())
    element, = built['elements']
    info = metadata(args.version or element['versionName'], version_code=os.environ.get('VULKANTEST_VERSION_CODE'))
    if info['version'] != element['versionName']:
        raise SystemExit('APK version differs from the requested package version; rebuild it first')
    if info['android_version_code'] != element['versionCode']:
        raise SystemExit('APK versionCode differs from the expected versionCode; rebuild with the matching override')
    suffix = '-debug' if args.configuration == 'debug' else ''
    output = ROOT / 'out/releases' / f"VulkanTest-{info['version']}-android-arm64{suffix}.apk"
    output.parent.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(folder / element['outputFile'], output)
    output.with_suffix('.apk.sha256').write_text(f'{hashlib.sha256(output.read_bytes()).hexdigest()}  {output.name}\n')
    print(output)


if __name__ == '__main__':
    main()
