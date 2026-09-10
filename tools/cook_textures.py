import argparse
import hashlib
import struct
from pathlib import Path

BLOCK_X = (0, 1, 4, 5, 16, 17, 20, 21)
BLOCK_Y = (0, 2, 8, 10)
PALETTE_GROUP = (0, 64, 16, 80, 32, 96, 48, 112,
                 128, 192, 144, 208, 160, 224, 176, 240)


def upload_blocks(data, vram, base):
    if len(data) % 8192:
        raise ValueError('TRI upload is not page aligned')
    words = struct.unpack('<' + str(len(data) // 4) + 'I', data)
    for index, word in enumerate(words):
        page, pixel = divmod(index, 2048)
        y, x = divmod(pixel, 64)
        block = BLOCK_X[x // 8] + BLOCK_Y[y // 8]
        vram[(base + page * 32 + block) * 64 + (y & 7) * 8 + (x & 7)] = word


def indexed_pixel(vram, base, width, x, y, mode):
    if mode == 20:
        block_x, block_y = x // 32, y // 16
        block = BLOCK_Y[block_x & 3] + BLOCK_X[block_y & 7]
        page = block_x // 4 + block_y // 8 * (width // 128)
        local_x, local_y = x & 31, y & 15
        shift = (local_x & 24) + (4 if local_y & 2 else 0)
        mask = 15
    else:
        block_x, block_y = x // 16, y // 16
        block = BLOCK_X[block_x & 7] + BLOCK_Y[block_y & 3]
        page = block_x // 8 + block_y // 4 * (width // 128)
        local_x, local_y = x & 15, y & 15
        shift = (local_x & 8) * 2 + (8 if local_y & 2 else 0)
        mask = 255
    offset = local_y // 4 * 16 + (local_x & 7) + (8 if local_y & 1 else 0)
    if local_y & 2:
        offset ^= 4
    if local_y & 4:
        offset ^= 4
    return (vram[(base + page * 32 + block) * 64 + offset] >> shift) & mask


def cook_tri(path, destination, *, catalogue=None):
    data = path.read_bytes()
    if len(data) < 32:
        raise ValueError(f'Truncated TRI: {path.name}')
    _, tex_size, clut_offset, clut_size, count, flags, _, _ = struct.unpack_from('<8I', data)
    header_size = (32 + count * 160 + 127) & ~127
    image_end = header_size + tex_size * 256
    clut_end = image_end + clut_size * 256
    if count > 4096 or clut_end > len(data) or max(tex_size, clut_offset + clut_size) > 16384:
        raise ValueError(f'Invalid TRI ranges: {path.name}')
    vram = [0] * (1024 * 1024)
    upload_blocks(data[header_size:image_end], vram, 0)
    upload_blocks(data[image_end:clut_end], vram, clut_offset)
    written = 0
    for index in range(count):
        offset = 32 + index * 160
        u, v, scale_u, scale_v, texture_id, _, texture_flags = struct.unpack_from('<4f3I', data, offset)
        tex0 = struct.unpack_from('<Q', data, offset + 80)[0]
        mode = (tex0 >> 20) & 63
        if mode not in (19, 20) or (tex0 >> 51) & 31 or texture_flags & 8:
            raise ValueError(f'Unsupported TRI texture format: {path.name}/{texture_id:08x}')
        width, height = 1 << ((tex0 >> 26) & 15), 1 << ((tex0 >> 30) & 15)
        if max(width, height) > 4096:
            raise ValueError('Texture dimensions exceed the supported limit')
        crop_width, crop_height = int(scale_u * width + 0.5), int(scale_v * height + 0.5)
        fixed_u, fixed_v = int(u * width * 16 + 0.5), int(v * height * 16 + 0.5)
        if fixed_u & 15 or fixed_v & 15:
            crop_width += 1
            crop_height += 1
        x_start, y_start = fixed_u >> 4, fixed_v >> 4
        if min(x_start, y_start) < 0 or min(crop_width, crop_height) <= 0 or x_start + crop_width > width or y_start + crop_height > height:
            raise ValueError(f'Invalid texture rectangle: {path.name}/{texture_id:08x}')
        palette_base = (clut_offset + ((tex0 >> 37) & 16383)) * 64
        bank = ((tex0 >> 56) & 31) * 16 if mode == 20 else 0
        palette = []
        for value in range(16 if mode == 20 else 256):
            entry = bank + value
            if entry >= 256:
                raise ValueError('Unsupported CLUT bank')
            color = vram[palette_base + PALETTE_GROUP[entry >> 4] + (entry & 15)]
            palette.append(bytes((color >> 16 & 255, color >> 8 & 255, color & 255, color >> 24)))
        pixels = bytearray()
        for y in range(y_start, y_start + crop_height):
            for x in range(x_start, x_start + crop_width):
                entry = indexed_pixel(vram, tex0 & 16383, width, x, y, mode)
                pixels.extend(palette[entry])
        header = struct.pack('<BBBHHBHHHHBB', 0, 0, 2, 0, 0, 0, 0, 0,
                             crop_width, crop_height, 32, 32)
        output = destination / path.stem.lower() / f'{texture_id:08x}.tga'
        output.parent.mkdir(parents=True, exist_ok=True)
        content = header + pixels
        if output.exists() and output.read_bytes() != content:
            raise ValueError(f'Conflicting texture: {output}')
        output.write_bytes(content)
        if catalogue is not None:
            catalogue.append({
                'id': f'{texture_id:08x}',
                'path': output.relative_to(destination).as_posix(),
                'width': crop_width,
                'height': crop_height,
                'sha256': hashlib.sha256(content).hexdigest(),
            })
        written += 1
    return written


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('source', type=Path)
    parser.add_argument('output', type=Path)
    args = parser.parse_args()
    files = sorted(args.source.rglob('*.tri'))
    if not files:
        raise ValueError('No TRI resources found')
    total = sum(cook_tri(path, args.output) for path in files)
    print(f'Converted {total} textures from {len(files)} TRI resources')


if __name__ == '__main__':
    main()
