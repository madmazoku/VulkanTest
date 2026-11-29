"""Upload local Android signing credentials to repository Actions secrets; never print values."""
import argparse
import base64
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[1]


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--repo', required=True)
    args = parser.parse_args()
    properties = dict(line.split('=', 1) for line in (ROOT / 'signing/local.properties').read_text().splitlines()
                      if line and not line.startswith('#'))
    key = ROOT / properties['storeFile']
    values = {
        'ANDROID_KEYSTORE_BASE64': base64.b64encode(key.read_bytes()).decode(),
        'ANDROID_KEYSTORE_PASSWORD': properties['storePassword'],
        'ANDROID_KEY_ALIAS': properties['keyAlias'],
        'ANDROID_KEY_PASSWORD': properties['keyPassword'],
    }
    for name, value in values.items():
        subprocess.run(['gh', 'secret', 'set', name, '--repo', args.repo], input=value,
                       text=True, check=True, stdout=subprocess.DEVNULL)
        print('Configured Actions secret: ' + name)


if __name__ == '__main__':
    main()
