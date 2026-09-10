import argparse
import hashlib
import subprocess
import sys
from pathlib import Path

HASHES = {
    'ABC.DAT': '70ad351a21261f0cbb5238e0d755b2a3229939044cfa2364547c64c5047b2d3c',
    'MODULE.IPK': 'bc7418f9ba68d36eddfbc5b9b25a13d3f308b38780f3881e3d83b31447d4f661',
    'STAGE.DAT': '34a1919398f35d94a6c9432301e8430fdc2d0670b4a505253b1c52ccd3051947',
    'VOX.DAT': '5fab989a600f8a3291387f288980e8630a0a8e22121791bcb8c31263166ad8e9',
}


def verified_file(path):
    data = path.read_bytes()
    if hashlib.sha256(data).hexdigest() != HASHES[path.name]:
        raise ValueError(f'Unsupported game file: {path.name}. Expected MGS3 Snake Eater US (PS2).')
    return data


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--data-root', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    root = Path(__file__).resolve().parent.parent
    subprocess.run([
        sys.executable, str(root / 'tools/generate_native_sound_tables.py'),
        str(args.data_root / 'MODULE.IPK'), str(args.output / 'native_sound_tables.h'),
    ], check=True)


if __name__ == '__main__':
    main()
