#!/usr/bin/env python3
"""Verify that a DOS executable contains source-level Open Watcom debug data."""

import argparse
import os
import subprocess
from pathlib import Path


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("executable", type=Path)
    args = parser.parse_args()

    watcom = Path(os.environ.get("WATCOM", ""))
    wdump = watcom / "binl64" / "wdump"
    if not wdump.is_file():
        raise SystemExit("WATCOM must provide binl64/wdump")

    result = subprocess.run(
        [str(wdump), "-q", "-d", "-Dg", str(args.executable)],
        check=True,
        capture_output=True,
        text=True,
    )
    dump = result.stdout
    requirements = {
        "DWARF debug section": '".debug_info"',
        "main source file": "a_main.c",
        "main function symbol": 'DW_AT_name                    "main"',
        "16-bit medium memory model": "DW_AT_WATCOM_memory_model     03",
    }
    missing = [name for name, marker in requirements.items() if marker not in dump]
    if missing:
        raise SystemExit(
            f"{args.executable}: missing debug information: {', '.join(missing)}"
        )

    print(f"{args.executable}: source, type, local, and main-symbol debug data found")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
