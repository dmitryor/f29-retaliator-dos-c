#!/usr/bin/env python3
"""Verify loader-marked DOS arena regions in a Watcom map and MZ image."""

import argparse
import re
import struct
from pathlib import Path


EXPECTED = [
    ("SEG5", 0x2EE0),
    ("SEG2", 0x10000),
    ("SEG6", 0x9240),
    ("SEG7", 0x8C80),
    ("SEG3", 0x10000),
    ("SEG8", 0x1EA0),
    ("SEG4", 0xF780),
    ("CSCRATCH", 0x10000),
]
SEGMENT_RE = re.compile(
    r"^(\S+)\s+(\S+)\s+(\S+)\s+"
    r"([0-9a-fA-F]{4}):([0-9a-fA-F]{4})\s+([0-9a-fA-F]{8})$"
)


def fail(message: str) -> None:
    raise SystemExit(f"DOS arena check failed: {message}")


def read_regions(map_path: Path) -> list[tuple[str, int, int]]:
    wanted = {name for name, _ in EXPECTED}
    regions = []
    for line in map_path.read_text().splitlines():
        match = SEGMENT_RE.match(line.strip())
        if not match or match.group(1) not in wanted:
            continue
        name, class_name, group = match.group(1, 2, 3)
        segment = int(match.group(4), 16)
        offset = int(match.group(5), 16)
        size = int(match.group(6), 16)
        if class_name != "FAR_DATA" or group != "AUTO":
            fail(f"{name} is {class_name}/{group}, expected FAR_DATA/AUTO")
        if offset != 0:
            fail(f"{name} starts at frame offset 0x{offset:04x}")
        regions.append((name, segment, size))
    return regions


def mz_layout(executable: Path) -> tuple[int, int]:
    data = executable.read_bytes()
    if len(data) < 28 or data[:2] != b"MZ":
        fail(f"{executable} is not an MZ executable")
    last_page_bytes, pages = struct.unpack_from("<HH", data, 2)
    header_paragraphs = struct.unpack_from("<H", data, 8)[0]
    minalloc = struct.unpack_from("<H", data, 10)[0]
    file_bytes = (pages - 1) * 512 + (last_page_bytes or 512)
    if file_bytes != len(data):
        fail(
            f"{executable} header says {file_bytes} bytes, file has {len(data)}"
        )
    load_bytes = file_bytes - header_paragraphs * 16
    granted_bytes = ((load_bytes + 15) // 16 + minalloc) * 16
    return load_bytes, granted_bytes


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("map", type=Path)
    parser.add_argument("executable", type=Path)
    args = parser.parse_args()

    regions = read_regions(args.map)
    expected_names = [name for name, _ in EXPECTED]
    if [name for name, _, _ in regions] != expected_names:
        fail(
            "region order is "
            + ", ".join(name for name, _, _ in regions)
            + "; expected "
            + ", ".join(expected_names)
        )
    for (name, segment, size), (_, expected_size) in zip(regions, EXPECTED):
        if size != expected_size:
            fail(f"{name} is 0x{size:x} bytes, expected 0x{expected_size:x}")
    frames = [segment for _, segment, _ in regions]
    if len(set(frames)) != len(frames):
        fail("two arena regions share a segment frame")

    load_bytes, granted_bytes = mz_layout(args.executable)
    first_start = regions[0][1] * 16
    arena_end = max(segment * 16 + size for _, segment, size in regions)
    if load_bytes > first_start:
        fail(
            f"disk image extends to 0x{load_bytes:x}, into FAR_DATA at "
            f"0x{first_start:x}"
        )
    if granted_bytes < arena_end:
        fail(
            f"MINALLOC grants through 0x{granted_bytes:x}, arena ends at "
            f"0x{arena_end:x}"
        )

    print(
        f"{args.executable}: 8 loader-marked regions, zero frame offsets, "
        f"no FAR_DATA bytes on disk"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
