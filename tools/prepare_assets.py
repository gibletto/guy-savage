import argparse
import hashlib
import json
import shutil
import tempfile
from pathlib import Path

from cook_textures import cook_tri
from extract_stage_dat import extract_stage, parse_index, SECTOR_SIZE
from prepare_data import HASHES, verified_file

SKIN_MAGIC = b'SKN1'


def prepare_assets(data_root, output, *, export_resources=False, character_skin=None):
    data_root = data_root.resolve()
    output = output.resolve()
    if output.is_relative_to(data_root) or data_root.is_relative_to(output):
        raise ValueError('Output and original game files must use separate directories')
    if output.exists() and any(output.iterdir()):
        raise ValueError('Asset output must be empty; use a new directory')
    # Only the magic, so an obviously wrong file costs a second rather than a
    # whole extraction. The loader owns the real rules.
    skin = character_skin.read_bytes() if character_skin is not None else None
    if skin is not None and skin[ :4 ] != SKIN_MAGIC:
        raise ValueError(f'Not a .skin file: {character_skin}')
    files = {name: verified_file(data_root / name) for name in HASHES}
    output.mkdir(parents=True, exist_ok=True)
    archive = files['STAGE.DAT']
    header, entries = parse_index(archive)
    texture_count = 0
    resources = []
    textures = {}
    with tempfile.TemporaryDirectory(prefix='guy-savage-assets-') as temporary:
        extracted = Path(temporary)
        texture_sources = {}
        for entry in entries:
            end = min((int(other['sector_offset']) for other in entries
                       if int(other['sector_offset']) > int(entry['sector_offset'])),
                      default=len(archive) // SECTOR_SIZE)
            stage = extract_stage(archive, extracted, header, entry, end)
            for index, section in enumerate(stage['sections']):
                section_name = f"section-{index:02d}-{section['name']}"
                for resource in section['resources']:
                    relative = Path(stage['name']) / section_name / resource['filename']
                    source = extracted / relative
                    if hashlib.sha256(source.read_bytes()).hexdigest() != resource['sha256']:
                        raise ValueError(f'Conflicting resource: {relative}')
                    origin = {'stage': stage['name'], 'section': section_name,
                              'id': f"{resource['id']:08x}"}
                    record = dict(origin, format=source.suffix[1:],
                                  size=resource['size'], sha256=resource['sha256'])
                    if export_resources:
                        resource_output = output / 'resources' / relative
                        resource_output.parent.mkdir(parents=True, exist_ok=True)
                        shutil.copyfile(source, resource_output)
                        record['path'] = resource_output.relative_to(output).as_posix()
                    resources.append(record)
                    if source.suffix == '.tri':
                        texture_sources[source] = origin
        for tri in sorted(extracted.rglob('*.tri')):
            catalogue = []
            texture_count += cook_tri(tri, output / 'pc/textures', catalogue=catalogue)
            for texture in catalogue:
                texture['tri_id'] = tri.stem.lower()
                texture['path'] = 'pc/textures/' + texture['path']
                stored = textures.setdefault(texture['path'], dict(texture, sources=[]))
                stored['sources'].append(texture_sources[tri])
        sound = extracted / 'mgs00/section-02-sound/00000100.sdx'
        if not sound.is_file():
            raise ValueError('Missing mgs00 sound bank')
        sound_output = output / 'pc/audio/mgs00/00000100.sdx'
        sound_output.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(sound, sound_output)
    for name in ('STAGE.DAT', 'VOX.DAT', 'MODULE.IPK'):
        shutil.copyfile(data_root / name, output / name)
    if skin is not None:
        # Before the manifest, so the tree lists the skin like every other file.
        destination = output / 'pc/characters/raiden.skin'
        destination.parent.mkdir(parents=True, exist_ok=True)
        destination.write_bytes(skin)
        print(f'Installed {destination} ({len(skin)} bytes)')
    index = {
        'version': 1,
        'source_archive': {'name': 'STAGE.DAT', 'sha256': HASHES['STAGE.DAT']},
        'texture_format': {'container': 'TGA', 'compression': 'none',
                           'bits_per_pixel': 32, 'channels': 'BGRA',
                           'origin': 'top-left', 'alpha_one': 128},
        'resources': sorted(resources, key=lambda item: (item['stage'], item['section'], item['id'])),
        'textures': [textures[path] for path in sorted(textures)],
    }
    (output / 'asset-index.json').write_text(json.dumps(index, indent=2) + '\n', encoding='utf-8')
    manifest = {'source_files': HASHES, 'textures': texture_count,
                'files': {path.relative_to(output).as_posix(): hashlib.sha256(path.read_bytes()).hexdigest()
                          for path in sorted(output.rglob('*')) if path.is_file()}}
    (output / 'manifest.json').write_text(json.dumps(manifest, indent=2) + '\n', encoding='utf-8')
    print(f'Prepared {texture_count} textures, effects, sound and music in {output}')
    return manifest


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--data-root', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--export-resources', action='store_true',
                        help='also export original-format stage resources')
    parser.add_argument('--character-skin', type=Path,
                        help='a .skin from tools/prepare_character.py to '
                             'install as pc/characters/raiden.skin')
    args = parser.parse_args()
    prepare_assets(args.data_root, args.output,
                   export_resources=args.export_resources,
                   character_skin=args.character_skin)


if __name__ == '__main__':
    main()
