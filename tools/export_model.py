import argparse
import base64
import json
import math
import struct
import zlib
import xml.etree.ElementTree as ET
from pathlib import Path


def unpack(data, fmt, offset):
    size = struct.calcsize(fmt)
    if offset < 0 or offset + size > len(data):
        raise ValueError('Model data is truncated')
    return struct.unpack_from(fmt, data, offset)


def read_arrays(node):
    formats = {'Vector2': '<2f', 'Vector3': '<3f', 'Vector4': '<4f', 'Color': '<4B'}
    arrays = {}
    for element in node.findall('DataArray'):
        fmt = formats[element.attrib['type']]
        raw = base64.b64decode(''.join((element.text or '').split()), validate=True)
        count = int(element.attrib['count'])
        if len(raw) != count * struct.calcsize(fmt):
            raise ValueError('Invalid vertex array length')
        values = list(struct.iter_unpack(fmt, raw))
        if not all(math.isfinite(value) for row in values for value in row):
            raise ValueError('Non-finite vertex data')
        arrays[element.attrib['name']] = values
    return arrays


def read_rig(path):
    data = path.read_bytes()
    count, expanded = unpack(data, '<2I', 0)
    flags, _, packets, packet_offset = unpack(data, '<4I', 32)
    if flags >> 24 != 3 or not 0 < expanded <= 256 or count > expanded:
        raise ValueError('Expected version 3 EVM skeleton')
    if packet_offset != 48 + expanded * 64 or packets > 65536:
        raise ValueError('Unsupported skeleton layout')
    joints = []
    for index in range(expanded):
        _, parent, *values = unpack(data, '<Ii6f', 48 + index * 64)
        if parent < -1 or parent >= index or not all(map(math.isfinite, values)):
            raise ValueError('Invalid skeleton hierarchy')
        joints.append({'parent': parent, 'translation': values[:3]})
    skin = []
    materials = []
    for index in range(packets):
        offset = packet_offset + index * 64
        materials.append(unpack(data, '<3I', offset + 4))
        vertices, indices, influences = unpack(data, '<HHI', offset + 16)
        palette = unpack(data, '<8B', offset + 24)
        weight_offset, = unpack(data, '<I', offset + 52)
        if indices or not 1 <= influences <= 4:
            raise ValueError('Unsupported skin packet')
        for vertex in range(vertices):
            raw = unpack(data, '<8B', weight_offset + vertex * 8)
            pairs = []
            for slot in range(influences):
                if not raw[slot]:
                    continue
                local = raw[slot + 4]
                if local % 4 or local // 4 >= len(palette):
                    raise ValueError('Invalid joint palette index')
                joint = palette[local // 4]
                if joint >= expanded:
                    raise ValueError('Joint index out of range')
                pairs.append((joint, raw[slot] / 128))
            total = sum(weight for _, weight in pairs)
            if not math.isclose(total, 1, abs_tol=1 / 128):
                raise ValueError('Invalid skin weight sum')
            skin.append((tuple(j for j, _ in pairs) + (0,) * (4 - len(pairs)),
                         tuple(w / total for _, w in pairs) + (0,) * (4 - len(pairs))))
    return joints, skin, materials


def texture_files(directory, group):
    result = {}
    for metadata in directory.glob('*.xmlmeta'):
        text = metadata.read_text(encoding='utf-8-sig')
        if f'/{group:08x}/' not in text:
            continue
        root = ET.fromstring(text)
        for element in root.findall('./MappedPaths/Path'):
            path = Path(element.text)
            if path.parent.name != f'{group:08x}':
                continue
            texture = int(path.stem, 16)
            image = metadata.with_suffix('.tga')
            if texture in result and result[texture].read_bytes() != image.read_bytes():
                raise ValueError(f'Ambiguous texture {texture:08x}')
            result[texture] = image
    return result


def tga_png(path):
    data = path.read_bytes()
    identifier, palette, kind = unpack(data, '<3B', 0)
    width, height, bits, flags = unpack(data, '<HHBB', 12)
    if palette or kind != 2 or bits not in (24, 32) or not width or not height:
        raise ValueError(f'Expected uncompressed RGB/RGBA TGA: {path}')
    stride = bits // 8
    start = 18 + identifier
    if start + width * height * stride > len(data):
        raise ValueError(f'Unexpected TGA size: {path}')
    pixels = bytearray()
    masked = False
    for row in range(height):
        pixels.append(0)
        y = row if flags & 32 else height - row - 1
        for column in range(width):
            x = width - column - 1 if flags & 16 else column
            offset = start + (y * width + x) * stride
            blue, green, red = data[offset:offset + 3]
            alpha = min(255, data[offset + 3] * 255 // 128) if stride == 4 else 255
            masked |= alpha < 255
            pixels.extend((red, green, blue, alpha))
    def chunk(kind, content):
        return struct.pack('>I', len(content)) + kind + content + struct.pack('>I', zlib.crc32(kind + content))
    return (b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', width, height, 8, 6, 0, 0, 0))
            + chunk(b'IDAT', zlib.compress(pixels)) + chunk(b'IEND', b'')), masked


class Gltf:
    def __init__(self):
        self.data = bytearray()
        self.document = {'asset': {'version': '2.0'}, 'buffers': [],
                         'bufferViews': [], 'accessors': [], 'nodes': [],
                         'meshes': [], 'scenes': [{'nodes': []}], 'scene': 0}

    def accessor(self, values, fmt, component, kind, bounds=False):
        self.data.extend(b'\0' * (-len(self.data) % 4))
        start = len(self.data)
        for value in values:
            self.data.extend(struct.pack(fmt, *value))
        view = len(self.document['bufferViews'])
        self.document['bufferViews'].append({'buffer': 0, 'byteOffset': start,
                                           'byteLength': len(self.data) - start})
        accessor = {'bufferView': view, 'componentType': component,
                    'count': len(values), 'type': kind}
        if bounds:
            accessor['min'] = list(map(min, zip(*values)))
            accessor['max'] = list(map(max, zip(*values)))
        self.document['accessors'].append(accessor)
        return len(self.document['accessors']) - 1

    def write(self, path):
        self.document['buffers'] = [{'byteLength': len(self.data)}]
        metadata = json.dumps(self.document, separators=(',', ':'), allow_nan=False).encode()
        metadata += b' ' * (-len(metadata) % 4)
        self.data.extend(b'\0' * (-len(self.data) % 4))
        output = struct.pack('<4sII', b'glTF', 2, 28 + len(metadata) + len(self.data))
        output += struct.pack('<I4s', len(metadata), b'JSON') + metadata
        output += struct.pack('<I4s', len(self.data), b'BIN\0') + self.data
        with path.open('xb') as stream:
            stream.write(output)


def export_model(source, output, evm=None, textures=None):
    if output.exists():
        raise ValueError('Output already exists')
    nodes = ET.parse(source).getroot().findall('.//Node')
    if len(nodes) != 1:
        raise ValueError('Expected one mesh node')
    node = nodes[0]
    for name, expected in [('Translation', [0, 0, 0]), ('Scale', [1, 1, 1]),
                           ('Orientation', [1, 0, 0, 0, 1, 0, 0, 0, 1])]:
        element = node.find(f'Transform/{name}')
        if element is not None and list(map(float, element.text.split())) != expected:
            raise ValueError('Non-identity mesh transforms are not supported')
    arrays = read_arrays(node)
    rig, skin, materials = read_rig(evm) if evm else ([], [], [])
    if evm and len(skin) != len(arrays['Points']):
        raise ValueError('Mesh and skeleton vertex counts differ')
    gltf = Gltf()
    texture_materials = {}
    if textures:
        if not evm:
            raise ValueError('Texture binding requires an EVM file')
        group, = unpack(evm.read_bytes(), '<I', 36)
        files = texture_files(textures, group)
        for texture in sorted({packet[0] for packet in materials if packet[0]}):
            if texture not in files:
                raise ValueError(f'Missing texture {texture:08x} in group {group:08x}')
            png, masked = tga_png(files[texture])
            gltf.data.extend(b'\0' * (-len(gltf.data) % 4))
            view = len(gltf.document['bufferViews'])
            gltf.document['bufferViews'].append({'buffer': 0, 'byteOffset': len(gltf.data), 'byteLength': len(png)})
            gltf.data.extend(png)
            index = len(texture_materials)
            gltf.document.setdefault('images', []).append({'bufferView': view, 'mimeType': 'image/png'})
            gltf.document.setdefault('textures', []).append({'source': index})
            gltf.document.setdefault('materials', []).append({'name': f'{texture:08x}',
                'alphaMode': 'MASK' if masked else 'OPAQUE',
                'pbrMetallicRoughness': {'baseColorTexture': {'index': index}, 'metallicFactor': 0,
                                       'roughnessFactor': 1}})
            texture_materials[texture] = index
    primitives = []
    triangle_count = 0
    for submesh in node.findall('Submesh'):
        streams = {}
        for element in submesh.findall('IndexArray'):
            indices = list(map(int, (element.text or '').split()))
            if len(indices) != int(element.attrib['count']):
                raise ValueError('Invalid index array length')
            for name in element.attrib['input'].split(';'):
                streams[name] = indices
        points = streams['Points']
        if not points or len(points) % 3:
            raise ValueError('Expected triangle list')
        if any(len(indices) != len(points) for indices in streams.values()):
            raise ValueError('Mismatched attribute index counts')
        attributes = {}
        for name, semantic, width in [('Points', 'POSITION', 3), ('Normals', 'NORMAL', 3),
                                       ('UV0', 'TEXCOORD_0', 2), ('UV1', 'TEXCOORD_1', 2)]:
            if name not in streams:
                continue
            values = arrays[name]
            if any(index < 0 or index >= len(values) for index in streams[name]):
                raise ValueError('Attribute index out of range')
            selected = [values[index][:width] for index in streams[name]]
            attributes[semantic] = gltf.accessor(selected, f'<{width}f', 5126,
                                                 f'VEC{width}', name == 'Points')
        if skin:
            attributes['JOINTS_0'] = gltf.accessor([skin[i][0] for i in points], '<4H', 5123, 'VEC4')
            attributes['WEIGHTS_0'] = gltf.accessor([skin[i][1] for i in points], '<4f', 5126, 'VEC4')
        primitive = {'attributes': attributes, 'mode': 4}
        packet = int(submesh.attrib['packetIdx'])
        if materials:
            if packet < 0 or packet >= len(materials):
                raise ValueError('Packet index out of range')
            primitive['extras'] = {'textureIds': list(materials[packet]), 'packet': packet}
            if materials[packet][0] in texture_materials:
                primitive['material'] = texture_materials[materials[packet][0]]
        primitives.append(primitive)
        triangle_count += len(points) // 3
    gltf.document['meshes'].append({'name': source.stem, 'primitives': primitives})
    gltf.document['nodes'].append({'name': source.stem, 'mesh': 0})
    gltf.document['scenes'][0]['nodes'].append(0)
    if rig:
        worlds = []
        inverse_bind = []
        for joint in rig:
            parent = joint['parent']
            local = joint['translation']
            world = [local[i] + (worlds[parent][i] if parent >= 0 else 0) for i in range(3)]
            worlds.append(world)
            inverse_bind.append((1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, *[-v for v in world], 1))
        for index, joint in enumerate(rig):
            gltf.document['nodes'].append({'name': f'joint_{index}', 'translation': joint['translation']})
        for index, joint in enumerate(rig):
            if joint['parent'] < 0:
                gltf.document['scenes'][0]['nodes'].append(index + 1)
            else:
                gltf.document['nodes'][joint['parent'] + 1].setdefault('children', []).append(index + 1)
        gltf.document['skins'] = [{'joints': list(range(1, len(rig) + 1)),
                                  'inverseBindMatrices': gltf.accessor(inverse_bind, '<16f', 5126, 'MAT4')}]
        gltf.document['nodes'][0]['skin'] = 0
    output.parent.mkdir(parents=True, exist_ok=True)
    gltf.write(output)
    print(f'{source.stem}: {triangle_count} triangles, {len(rig)} joints -> {output}')


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('source', type=Path)
    parser.add_argument('output', type=Path)
    parser.add_argument('--evm', type=Path)
    parser.add_argument('--textures', type=Path)
    arguments = parser.parse_args()
    export_model(arguments.source, arguments.output, arguments.evm, arguments.textures)
