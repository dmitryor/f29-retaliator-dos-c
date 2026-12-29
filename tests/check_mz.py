#!/usr/bin/env python3
"""Verify the minimal structural contract of a 16-bit DOS MZ executable."""

import argparse
import struct
from pathlib import Path


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("executable", type=Path)
    args = parser.parse_args()

    data = args.executable.read_bytes()
    if len(data) < 28 or data[:2] != b"MZ":
        raise SystemExit(f"{args.executable}: not an MZ executable")

    relocation_count = struct.unpack_from("<H", data, 6)[0]
    header_paragraphs = struct.unpack_from("<H", data, 8)[0]
    if header_paragraphs < 2:
        raise SystemExit(f"{args.executable}: invalid MZ header size")

    print(
        f"{args.executable}: MZ, {len(data)} bytes, "
        f"{relocation_count} relocations"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
