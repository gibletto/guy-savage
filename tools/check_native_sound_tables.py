#!/usr/bin/env python3
"""CI freshness check: regenerate native_sound_tables.h from a verified
MODULE.IPK and diff it against the committed copy. Requires game data;
never run by CI that has none."""
import argparse
import subprocess
import sys
import tempfile
from pathlib import Path


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--data-root', type=Path, required=True)
    parser.add_argument('--committed', type=Path, required=True)
    args = parser.parse_args()
    generator = Path(__file__).resolve().parent / 'generate_native_sound_tables.py'
    with tempfile.TemporaryDirectory() as tmp:
        output = Path(tmp) / 'native_sound_tables.h'
        subprocess.run([sys.executable, str(generator),
            str(args.data_root / 'MODULE.IPK'), str(output)], check=True)
        fresh = output.read_bytes()
    committed = args.committed.read_bytes()
    if fresh != committed:
        sys.stderr.write(f'{args.committed} is stale; regenerate with '
            'tools/prepare_data.py and commit the result.\n')
        return 1
    print('native_sound_tables.h is up to date')
    return 0


if __name__ == '__main__':
    sys.exit(main())
