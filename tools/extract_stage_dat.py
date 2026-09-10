#!/usr/bin/env python3
"""Extract Guy Savage's STAGE.DAT archive."""

from __future__ import annotations

import argparse
import hashlib
import json
import struct
import sys
import zlib
from pathlib import Path


SECTOR_SIZE = 2048
SECTION_END = 0x7F000000
SECTION_BINARY = 0x7F010000
SECTION_NAMES = {
    0x7F000001: "nocache",
    0x7F000002: "cache",
    0x7F000003: "resident",
    0x7F000010: "sound",
    SECTION_BINARY: "overlay",
}

# Unknown resource types retain a typeXX suffix.
RESOURCE_EXTENSIONS = {
    0x01: "bin",
    0x02: "gcx",
    0x03: "tri",
    0x04: "mdh",
    0x05: "mds",
    0x06: "lt2",
    0x07: "cv2",
    0x08: "mtar",
    0x09: "mtsq",
    0x0A: "far",
    0x0B: "mtcm",
    0x0C: "geom",
    0x0D: "mdl",
    0x0E: "row",
    0x0F: "nav",
    0x10: "cvd",
    0x11: "eft",
    0x12: "zon",
    0x13: "rpd",
    0x14: "row",
    0x15: "hzd-node",
    0x16: "hz2",
    0x19: "hzd-node",
    0x1A: "trap",
    0x1D: "cvd",
    0x20: "lod",
    0x21: "efg",
    0x24: "array",
}


def align_sector(value: int) -> int:
    return (value + SECTOR_SIZE - 1) // SECTOR_SIZE * SECTOR_SIZE


def strcode(text: str) -> int:
    value = 0
    for byte in text.encode("ascii"):
        value = ((value << 5) | (value >> 19)) & 0xFFFFFF
        value = (value + byte) & 0xFFFFFF
    return value or 1


def crypt_words(data: bytearray, key: int, step: int) -> tuple[int, int]:
    if len(data) % 4:
        raise ValueError("encrypted region is not word aligned")
    for offset in range(0, len(data), 4):
        word = struct.unpack_from("<I", data, offset)[0]
        struct.pack_into("<I", data, offset, word ^ key)
        key = (key * 48828125 + step) & 0xFFFFFFFF
    return key, step


def decode_compressed(source: bytes, decoded_size: int) -> bytes:
    encoded = bytearray(source)
    encoded_word = struct.unpack_from("<H", encoded)[0]
    seed = encoded_word ^ 0x9385
    key = seed | ((seed ^ 0x6576) << 16)
    step = seed * 278
    crypt_words(encoded, key, step)
    header = (struct.unpack_from("<H", encoded)[0] + (0x9C78 - 0x9385)) & 0xFFFF
    struct.pack_into("<H", encoded, 0, header)
    result = zlib.decompress(encoded)
    if len(result) != decoded_size:
        raise ValueError(
            f"decoded section size {len(result)} does not match {decoded_size}"
        )
    return result


def sha256(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def section_name(control_id: int) -> str:
    if control_id in SECTION_NAMES:
        return SECTION_NAMES[control_id]
    if 0x7F000100 <= control_id <= 0x7F0001FF:
        return f"block-{control_id & 0xFF:02x}"
    return f"section-{control_id:08x}"


def resource_extension(resource_id: int, payload: bytes) -> str:
    magic = payload[:4]
    if magic == b"MDC ":
        return "mdc"
    if magic == b"MDB ":
        return "mdb"
    if magic == b"CVD ":
        return "cvd"
    if magic == b"CLON":
        return "clon"
    if magic == b"IPSQ":
        return "sdx"
    return RESOURCE_EXTENSIONS.get(resource_id >> 24, f"type{resource_id >> 24:02x}")


def write_bytes(path: Path, data: bytes) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(data)


def parse_index(archive: bytes) -> tuple[dict[str, int], list[dict[str, object]]]:
    if len(archive) < SECTOR_SIZE:
        raise ValueError("archive is smaller than one sector")
    seed = struct.unpack_from("<I", archive)[0]
    encrypted_header = bytearray(archive[4:16])
    key, step = crypt_words(encrypted_header, seed, seed ^ 0xF0F0)
    version, sectors, stage_count, padding, install_size = struct.unpack(
        "<hhhhI", encrypted_header
    )
    if version != 1 or sectors <= 0 or stage_count <= 0:
        raise ValueError("invalid STAGE.DAT index header")
    entry_bytes = bytearray(archive[16 : 16 + stage_count * 12])
    crypt_words(entry_bytes, key, step)
    entries: list[dict[str, object]] = []
    for index in range(stage_count):
        name_raw, sector_offset = struct.unpack_from("<8si", entry_bytes, index * 12)
        name = name_raw.split(b"\0", 1)[0].decode("ascii")
        entries.append({"name": name, "sector_offset": sector_offset})
    header = {
        "seed": seed,
        "version": version,
        "index_sectors": sectors,
        "stage_count": stage_count,
        "padding": padding,
        "install_size": install_size,
    }
    return header, entries


def decode_directory(
    archive: bytes, stage_name: str, stage_start: int, table_seed: int
) -> tuple[bytes, list[tuple[int, int]]]:
    first_sector = bytearray(archive[stage_start : stage_start + SECTOR_SIZE])
    stage_id = strcode(stage_name)
    key = (0xA78925D9 + stage_id * 129 + table_seed) & 0xFFFFFFFF
    step = (0x7A88FB59 + stage_id * 129) & 0xFFFFFFFF
    key, step = crypt_words(first_sector, key, step)
    tag_count = struct.unpack_from("<i", first_sector)[0]
    if tag_count <= 0:
        raise ValueError(f"{stage_name}: invalid tag count {tag_count}")
    directory_size = align_sector(4 + tag_count * 8)
    directory = first_sector
    if directory_size > SECTOR_SIZE:
        remainder = bytearray(
            archive[stage_start + SECTOR_SIZE : stage_start + directory_size]
        )
        crypt_words(remainder, key, step)
        directory.extend(remainder)
    tags = [struct.unpack_from("<II", directory, 4 + index * 8) for index in range(tag_count)]
    return bytes(directory), tags


def resource_records(
    tags: list[tuple[int, int]], section_index: int, payload: bytes
) -> list[dict[str, object]]:
    if tags[section_index][0] == SECTION_BINARY:
        return []
    index = section_index + 1
    if index < len(tags) and tags[index][0] & 0xFF000000 == 0x7E000000:
        index += 1
    records: list[dict[str, object]] = []
    while index < len(tags):
        resource_id, offset = tags[index]
        if resource_id == SECTION_END:
            return records
        if resource_id & 0xFF000000 == 0x7F000000:
            raise ValueError("section is missing its end marker")
        if resource_id & 0xF0000000 == 0x70000000:
            index += 1
            continue
        if index + 1 >= len(tags):
            raise ValueError("resource is missing its terminal offset")
        next_offset = tags[index + 1][1]
        if next_offset < offset or next_offset > len(payload):
            raise ValueError(f"invalid resource range for {resource_id:08x}")
        records.append(
            {
                "id": resource_id,
                "type": resource_id >> 24,
                "offset": offset,
                "size": next_offset - offset,
            }
        )
        index += 1
    raise ValueError("section is missing its end marker")


def extract_stage(
    archive: bytes,
    output_root: Path,
    header: dict[str, int],
    entry: dict[str, object],
    end_sector: int,
) -> dict[str, object]:
    name = str(entry["name"])
    start_sector = int(entry["sector_offset"])
    start = start_sector * SECTOR_SIZE
    end = end_sector * SECTOR_SIZE
    directory, tags = decode_directory(archive, name, start, header["seed"])
    stage_root = output_root / name
    stage_root.mkdir(parents=True, exist_ok=True)
    write_bytes(stage_root / "package.raw.bin", archive[start:end])
    write_bytes(stage_root / "directory.decrypted.bin", directory)

    tag_manifest = [
        {"index": index, "id": tag_id, "id_hex": f"{tag_id:08x}", "offset": offset}
        for index, (tag_id, offset) in enumerate(tags)
    ]
    (stage_root / "tags.json").write_text(
        json.dumps(tag_manifest, indent=2) + "\n", encoding="utf-8"
    )

    section_position = len(directory)
    sections: list[dict[str, object]] = []
    for index, (tag_id, decoded_size) in enumerate(tags):
        if tag_id == SECTION_END or tag_id & 0xFF000000 != 0x7F000000:
            continue
        stored_size = decoded_size
        compressed = False
        if index + 1 < len(tags) and tags[index + 1][0] & 0xFF000000 == 0x7E000000:
            stored_size = tags[index + 1][0] & 0xFFFFFF
            compressed = True
        aligned_size = align_sector(stored_size)
        section_source = archive[
            start + section_position : start + section_position + aligned_size
        ]
        if len(section_source) != aligned_size:
            raise ValueError(f"{name}: section {tag_id:08x} extends beyond its package")
        payload = (
            decode_compressed(section_source, decoded_size)
            if compressed
            else section_source[:decoded_size]
        )
        label = section_name(tag_id)
        section_root = stage_root / f"section-{len(sections):02d}-{label}"
        write_bytes(section_root / "payload.bin", payload)
        if tag_id == SECTION_BINARY:
            write_bytes(stage_root / "overlay.bin", payload)
        resources = resource_records(tags, index, payload)
        for resource in resources:
            offset = int(resource["offset"])
            size = int(resource["size"])
            data = payload[offset : offset + size]
            resource_id = int(resource["id"])
            extension = resource_extension(resource_id, data)
            filename = f"{resource_id & 0xFFFFFF:08x}.{extension}"
            write_bytes(section_root / filename, data)
            resource["filename"] = filename
            resource["sha256"] = sha256(data)
        sections.append(
            {
                "control_id": tag_id,
                "control_id_hex": f"{tag_id:08x}",
                "name": label,
                "archive_offset": start + section_position,
                "stored_size": stored_size,
                "aligned_stored_size": aligned_size,
                "decoded_size": decoded_size,
                "compressed": compressed,
                "sha256": sha256(payload),
                "resources": resources,
            }
        )
        section_position += aligned_size

    package_size = end - start
    if section_position != package_size:
        raise ValueError(
            f"{name}: decoded package consumes {section_position} bytes, "
            f"expected {package_size}"
        )

    manifest: dict[str, object] = {
        "name": name,
        "strcode": strcode(name),
        "sector_offset": start_sector,
        "package_size": package_size,
        "directory_size": len(directory),
        "tag_count": len(tags),
        "sections": sections,
    }
    (stage_root / "manifest.json").write_text(
        json.dumps(manifest, indent=2) + "\n", encoding="utf-8"
    )
    return manifest


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(
        description="Extract Guy Savage's encrypted STAGE.DAT"
    )
    parser.add_argument("archive", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--stage", action="append", help="extract only this stage")
    return parser.parse_args()


def main() -> int:
    args = parse_args()
    if args.output.exists() and any(args.output.iterdir()):
        print(f"error: output directory is not empty: {args.output}", file=sys.stderr)
        return 2
    archive = args.archive.read_bytes()
    if len(archive) % SECTOR_SIZE:
        raise ValueError("archive size is not sector aligned")
    header, entries = parse_index(archive)
    wanted = set(args.stage or [])
    unknown = wanted.difference(str(entry["name"]) for entry in entries)
    if unknown:
        print(f"error: unknown stage(s): {', '.join(sorted(unknown))}", file=sys.stderr)
        return 2
    args.output.mkdir(parents=True, exist_ok=True)
    archive_sectors = len(archive) // SECTOR_SIZE
    manifests: list[dict[str, object]] = []
    for entry in entries:
        if wanted and entry["name"] not in wanted:
            continue
        start_sector = int(entry["sector_offset"])
        end_sector = min(
            (
                int(candidate["sector_offset"])
                for candidate in entries
                if int(candidate["sector_offset"]) > start_sector
            ),
            default=archive_sectors,
        )
        manifests.append(extract_stage(archive, args.output, header, entry, end_sector))
    index_manifest = {
        "archive": str(args.archive.resolve()),
        "archive_size": len(archive),
        "sha256": sha256(archive),
        "header": header,
        "entries": entries,
        "extracted_stages": [manifest["name"] for manifest in manifests],
    }
    (args.output / "index.json").write_text(
        json.dumps(index_manifest, indent=2) + "\n", encoding="utf-8"
    )
    section_count = sum(len(manifest["sections"]) for manifest in manifests)
    resource_count = sum(
        len(section["resources"])
        for manifest in manifests
        for section in manifest["sections"]
    )
    print(
        f"extracted {len(manifests)} stages, {section_count} sections and "
        f"{resource_count} resources to {args.output}"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
