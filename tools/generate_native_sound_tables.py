#!/usr/bin/env python3
"""Extract sound-driver tables from a verified IPK."""
import argparse
import hashlib
from pathlib import Path
import struct


def decrypt(data, key):
    result = bytearray()
    for (word,) in struct.iter_unpack('<I', data):
        result.extend(struct.pack('<I', word ^ key))
        key = (key + 0xa84e6b2e) & 0xffffffff
    return bytes(result), key


def modules(package):
    assert hashlib.sha256(package).hexdigest() == 'bc7418f9ba68d36eddfbc5b9b25a13d3f308b38780f3881e3d83b31447d4f661'
    result = {}
    offset = 0
    while offset + 16 <= len(package):
        header, key = decrypt(package[offset:offset + 16], 0x7e8a6b4c)
        size, name_offset, name_size, reserved = struct.unpack('<4I', header)
        offset += 16
        if size == 0:
            assert header == bytes(16) and offset == len(package)
            return result
        assert reserved == 0 and size % 4 == 0 and offset + size <= len(package)
        body, _ = decrypt(package[offset:offset + size], key)
        name_end = body.index(0, name_offset)
        assert name_size >= name_end - name_offset + 1
        result[body[name_offset:name_end].decode('ascii')] = body[:name_offset]
        offset += size
    raise ValueError('missing IPK terminator')


def read_address(module, address, size):
    assert module[:6] == b'\x7fELF\x01\x01'
    table = struct.unpack_from('<I', module, 32)[0]
    stride, count = struct.unpack_from('<HH', module, 46)
    output = bytearray(size)
    covered = bytearray(size)
    for index in range(count):
        _, kind, flags, base, offset, length = struct.unpack_from('<6I', module, table + index * stride)
        if not flags & 2:
            continue
        start, end = max(address, base), min(address + size, base + length)
        if start >= end:
            continue
        covered[start - address:end - address] = b'\x01' * (end - start)
        if kind != 8:  # NOBITS: the normal-mode pan table ends in zeroed sbss.
            output[start - address:end - address] = module[offset + start - base:offset + end - base]
    assert all(covered), (hex(address), size)
    return bytes(output)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('package', type=Path)
    parser.add_argument('output', type=Path)
    args = parser.parse_args()
    decoded = modules(args.package.read_bytes())
    tables = [
        ('SoundPan', 'sdlib.irx', 0x3788, 'h', 128),
        ('SoundVolume', 'sdlib.irx', 0x3688, 'h', 128),
        ('SoundPanCombine', 'sddrv_m.irx', 0x27f14, 'B', 4096),
        ('SoundPitchNote', 'libsd.irx', 0x5170, 'H', 12),
        ('SoundPitchFine', 'libsd.irx', 0x5188, 'H', 128),
    ]
    lines = ['// Generated from MODULE.IPK; do not edit.', '#pragma once', '#include <cstdint>', 'namespace gs_sound {']
    for name, module, address, kind, count in tables:
        raw = read_address(decoded[module], address, struct.calcsize(kind) * count)
        values = struct.unpack('<' + str(count) + kind, raw)
        ctype = {'h': 'std::int16_t', 'H': 'std::uint16_t', 'B': 'std::uint8_t'}[kind]
        lines.append(f'// {module} +0x{address:x}; SHA256 {hashlib.sha256(raw).hexdigest()}')
        lines.append(f'inline constexpr {ctype} {name}[{count}] = {{')
        for start in range(0, count, 16):
            lines.append('\t' + ', '.join(map(str, values[start:start + 16])) + ',')
        lines.append('};')
    lines.append('}')
    args.output.parent.mkdir(parents=True, exist_ok=True)
    # Write bytes directly (not write_text) so the output is LF on every
    # platform; write_text() would translate '\n' to os.linesep on Windows.
    data = ('\n'.join(lines) + '\n').encode('utf-8')
    if not args.output.exists() or args.output.read_bytes() != data:
        args.output.write_bytes(data)
    print('Verified IPK: five sound tables extracted')


if __name__ == '__main__':
    main()
