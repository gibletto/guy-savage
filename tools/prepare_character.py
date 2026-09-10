import argparse
import math
import struct
import xml.etree.ElementTree as ET
from pathlib import Path

from export_model import read_arrays, read_rig, texture_files, unpack


BODY_JOINTS = [0, 1, 2, 10, 11, 12, 14, 5, 6, 7, 9, 3, 4,
               19, 20, 21, 22, 15, 16, 17, 18]


def correction(position, angle=0):
    c, s = math.cos(angle), math.sin(angle)
    rotation = [[c, s, 0], [-s, c, 0], [0, 0, 1]]
    translation = [-sum(position[k] * rotation[k][axis] for k in range(3)) for axis in range(3)]
    return [*rotation[0], 0, *rotation[1], 0, *rotation[2], 0, *translation, 1]


def forearm_correction(position, wrist, angle, hand_distance):
    matrix = correction(position, angle)
    length_squared = sum(value * value for value in wrist)
    if length_squared <= 0:
        raise ValueError('Invalid forearm length')
    # Match the wrist endpoint while retaining the forearm's cross-section.
    for axis in range(3):
        endpoint = sum(wrist[k] * matrix[k * 4 + axis] for k in range(3))
        residual = (hand_distance if axis == 0 else 0) - endpoint
        for k in range(3):
            matrix[k * 4 + axis] += wrist[k] * residual / length_squared
        matrix[12 + axis] = -sum(position[k] * matrix[k * 4 + axis] for k in range(3))
    return matrix


def pixels(path):
    data = path.read_bytes()
    identifier, palette, kind = unpack(data, '<3B', 0)
    width, height, bits, flags = unpack(data, '<HHBB', 12)
    if palette or kind != 2 or bits not in (24, 32) or not width or not height:
        raise ValueError(f'Unsupported texture: {path}')
    stride = bits // 8
    start = 18 + identifier
    if start + width * height * stride > len(data):
        raise ValueError('Truncated texture')
    output = bytearray()
    for row in range(height):
        y = row if flags & 32 else height - row - 1
        for column in range(width):
            x = width - column - 1 if flags & 16 else column
            offset = start + (y * width + x) * stride
            output.extend(data[offset:offset + 3])
            output.append(data[offset + 3] if stride == 4 else 128)
    return struct.pack('<2I', width, height) + output


def prepare(assets, textures, output):
    if output.exists():
        raise ValueError('Choose a new output file')
    texture_data, texture_lookup, parts = [], {}, []
    models = [('evm', 'rai_def_mh_mt', None), ('evm', 'rai_hair_mh_mt', None),
              ('kms', 'hfb_mt', 9), ('kms', 'hfb_mt', 14)]
    for kind, name, hand in models:
        source = assets / kind / 'us' / name
        model = ET.parse(source.with_suffix('.bmdl')).getroot().findall('.//Node')
        if len(model) != 1:
            raise ValueError('Expected one model node')
        arrays = read_arrays(model[0])
        joints, skin, materials = read_rig(source.with_suffix('.evm')) if kind == 'evm' else ([], [], [])
        bindings = []
        if joints:
            world = []
            for i, joint in enumerate(joints):
                parent = joint['parent']
                position = [joint['translation'][k] + (world[parent][k] if parent >= 0 else 0) for k in range(3)]
                world.append(position)
                target = BODY_JOINTS[i] if i < len(BODY_JOINTS) else 4
                # Rotate the arms-down bind pose into the target T-pose.
                angle = -math.pi/2 if 4 <= i <= 6 else math.pi/2 if 8 <= i <= 10 else 0
                if name == 'rai_hair_mh_mt':
                    target, position, angle = 4, [0, 0, 0], 0
                elif i >= 21:
                    position = world[12]
                matrix = correction(position, angle)
                if name == 'rai_def_mh_mt' and i in (5, 9):
                    matrix = forearm_correction(position, joints[i + 1]['translation'],
                                                angle, -260 if i == 5 else 260)
                bindings.append((target, matrix))
            group, = unpack(source.with_suffix('.evm').read_bytes(), '<I', 36)
        else:
            # The weapon is wrist-local; use the same rest rotation as its hand.
            bindings.append((hand, correction([0, 0, 0], math.pi/2 if hand == 9 else -math.pi/2)))
            metadata = ET.parse(assets / 'tri/us/hfb_mt.tri.xmlmeta').getroot()
            group = int(Path(metadata.find('./MappedPaths/Path').text).stem, 16)
        files = texture_files(textures, group)
        meshes = []
        for submesh in model[0].findall('Submesh'):
            streams = {}
            for element in submesh.findall('IndexArray'):
                indices = list(map(int, element.text.split()))
                if len(indices) != int(element.attrib['count']):
                    raise ValueError('Index count mismatch')
                for attribute in element.attrib['input'].split(';'):
                    streams[attribute] = indices
            packet = int(submesh.attrib['packetIdx'])
            texture = materials[packet][0] if materials else int(submesh.attrib['material'][3:11], 16)
            key = (group, texture)
            if key not in texture_lookup:
                texture_lookup[key] = len(texture_data)
                texture_data.append(pixels(files[texture]))
            count = len(streams['Points'])
            if not count or count % 3 or any(len(indices) != count for indices in streams.values()):
                raise ValueError('Invalid triangle list')
            vertices = bytearray()
            for i, point in enumerate(streams['Points']):
                values = []
                for attribute, width in [('Points', 3), ('Normals', 3), ('UV0', 2)]:
                    index = streams[attribute][i]
                    if not 0 <= index < len(arrays[attribute]):
                        raise ValueError('Vertex index out of range')
                    values.extend(arrays[attribute][index][:width])
                joint_ids, weights = skin[point] if skin else ((0, 0, 0, 0), (1, 0, 0, 0))
                vertices.extend(struct.pack('<8f4I4f', *values, *joint_ids, *weights))
            meshes.append(struct.pack('<2I', texture_lookup[key], count) + vertices)
        part = struct.pack('<2I', len(bindings), len(meshes))
        part += b''.join(struct.pack('<I16f', target, *matrix) for target, matrix in bindings)
        parts.append(part + b''.join(meshes))
        print(f'{name}: {len(bindings)} joints, {len(meshes)} meshes' + (f', hand {hand}' if hand else ''))
    data = struct.pack('<3I', 0x314e4b53, len(texture_data), len(parts)) + b''.join(texture_data) + b''.join(parts)
    output.parent.mkdir(parents=True, exist_ok=True)
    with output.open('xb') as stream:
        stream.write(data)
    print(f'{len(texture_data)} textures -> {output}')


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('--assets', type=Path, required=True)
    parser.add_argument('--textures', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    prepare(args.assets, args.textures, args.output)
