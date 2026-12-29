#!/usr/bin/env python3
"""Verify that WATCOM holds one of the pinned Open Watcom builds.

Each build in toolchain.lock records the hashes of one prebuilt Open Watcom snapshot.
"""

import argparse
import hashlib
import json
import os
from pathlib import Path


def sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(block)
    return digest.hexdigest()


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("lock", type=Path)
    args = parser.parse_args()

    lock = json.loads(args.lock.read_text(encoding="utf-8"))
    watcom = Path(os.environ.get("WATCOM", ""))
    if not watcom.is_dir():
        raise SystemExit("WATCOM must name the pinned Open Watcom installation")

    failures = []
    for build, record in lock["builds"].items():
        mismatches = []
        for relative, expected in record["sha256"].items():
            binary = watcom / relative
            if not binary.is_file():
                mismatches.append(f"missing {binary}")
            elif sha256(binary) != expected:
                mismatches.append(f"hash mismatch for {binary}")
        if not mismatches:
            print(f"{watcom}: pinned Open Watcom toolchain verified ({build})")
            return 0
        failures.append(f"{build}: " + "; ".join(mismatches))

    raise SystemExit(" | ".join(failures))


if __name__ == "__main__":
    raise SystemExit(main())
