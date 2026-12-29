#!/usr/bin/env python3
"""Rank retained code and near-data footprints in an Open Watcom linker map."""

import argparse
import re
from pathlib import Path


SEGMENT_RE = re.compile(
    r"^(\S+)\s+(\S+)\s+(\S+)\s+([0-9a-fA-F]{4}):([0-9a-fA-F]+)\s+"
    r"([0-9a-fA-F]+)"
)
SYMBOL_RE = re.compile(
    r"^([0-9a-fA-F]{4}):([0-9a-fA-F]+)([*+s ]*)\s+"
    r"([A-Za-z_][A-Za-z0-9_$?@]*)\s*$"
)


def linear_address(segment, offset):
    return segment * 16 + offset


def attribute(segments, symbols):
    """Group symbols onto the segment that contains them, in address order."""
    retained = []
    for segment_entry in segments:
        by_address = {}
        for address, segment, offset, name, owner in symbols:
            if segment_entry["start"] <= address < segment_entry["end"]:
                key = (address, segment, offset)
                entry = by_address.setdefault(key, {"names": [], "owners": []})
                entry["names"].append(name.rstrip("_"))
                entry["owners"].append(owner)
        segment_symbols = []
        for (address, segment, offset), entry in by_address.items():
            # A project module owns the bytes in preference to a linker marker
            # that happens to share the address.
            owners = entry["owners"]
            owner = next(
                (item for item in owners if ".lib(" not in item), owners[0])
            segment_symbols.append(
                (address, segment, offset, entry["names"], owner, segment_entry)
            )
        segment_symbols.sort(key=lambda item: item[0])
        retained.extend(segment_symbols)
    return retained


def parse_map(path):
    text = path.read_text(encoding="ascii", errors="replace")
    code_segments = []
    data_segments = []
    in_segments = False
    for line in text.splitlines():
        if line.strip() == (
                "Segment                Class          Group          "
                "Address         Size"):
            in_segments = True
            continue
        if in_segments and line.strip() == "Memory Map":
            break
        match = SEGMENT_RE.match(line)
        if match:
            segment = int(match.group(4), 16)
            offset = int(match.group(5), 16)
            size = int(match.group(6), 16)
            start = linear_address(segment, offset)
            entry = {
                "name": match.group(1),
                "start": start,
                "size": size,
                "end": start + size,
            }
            if match.group(2) == "CODE":
                code_segments.append(entry)
            elif match.group(3) == "DGROUP":
                # Near data: everything the small and medium models reach
                # through DS, including the reserved stack.
                data_segments.append(entry)
    if not code_segments:
        raise SystemExit("map has no CODE segments")

    symbols = []
    module = None
    in_memory_map = False
    for line in text.splitlines():
        if line.strip() == "Address        Symbol":
            in_memory_map = True
            continue
        if not in_memory_map:
            continue
        if line.startswith("Module: "):
            module = line[len("Module: "):]
            continue
        match = SYMBOL_RE.match(line)
        if match and module is not None:
            segment = int(match.group(1), 16)
            offset = int(match.group(2), 16)
            address = linear_address(segment, offset)
            symbols.append((address, segment, offset, match.group(4), module))

    return (text, code_segments, attribute(code_segments, symbols),
            data_segments, attribute(data_segments, symbols))


def data_name(name):
    if name.startswith("_") and not name.startswith("__"):
        return name[1:]
    return name


def module_name(owner):
    if ".lib(" in owner:
        return "runtime:" + owner.rsplit("(", 1)[-1].rstrip(")")
    return owner.split("(", 1)[0]


def build_rows(segments, retained):
    rows = []
    attributed = 0
    for code_segment in segments:
        symbols = [
            item for item in retained if item[5]["name"] == code_segment["name"]
        ]
        for index, item in enumerate(symbols):
            address, segment, offset, names, owner, _ = item
            next_address = (
                symbols[index + 1][0]
                if index + 1 < len(symbols)
                else code_segment["end"]
            )
            size = next_address - address
            rows.append((size, segment, offset, names, owner))
            attributed += size
    total = sum(segment_entry["size"] for segment_entry in segments)
    return rows, total - attributed


def print_rows(rows, limit):
    for size, segment, offset, names, owner in sorted(rows, reverse=True)[:limit]:
        print("%5d  %04x:%04x  %-38s  %s" %
              (size, segment, offset, "/".join(names), module_name(owner)))


def main():
    parser = argparse.ArgumentParser(
        description=(
            "Rank retained function, module, and runtime footprints in a "
            "small- or medium-model Watcom map."
        )
    )
    parser.add_argument("map", nargs="?", default="build/RETALC.map")
    parser.add_argument("--limit", type=int, default=40)
    parser.add_argument("--runtime-limit", type=int, default=20)
    parser.add_argument("--near-limit", type=int, default=20)
    parser.add_argument(
        "--module",
        help="also print every retained function in this normalized module",
    )
    args = parser.parse_args()

    (text, code_segments, retained,
     data_segments, data_retained) = parse_map(Path(args.map))
    rows, unattributed_bytes = build_rows(code_segments, retained)
    near_rows, unattributed_near = build_rows(data_segments, data_retained)
    app_rows = [row for row in rows if ".lib(" not in row[4]]
    runtime_rows = [row for row in rows if ".lib(" in row[4]]
    total_code = sum(code_segment["size"] for code_segment in code_segments)
    app_bytes = sum(row[0] for row in app_rows)
    runtime_bytes = sum(row[0] for row in runtime_rows)
    removed_count = sum(
        1 for line in text.splitlines()
        if line.startswith("symbol ") and line.endswith(" removed")
    )
    symbol_matches = [
        SYMBOL_RE.match(line) for line in text.splitlines()
        if SYMBOL_RE.match(line)
    ]
    static_count = sum(1 for match in symbol_matches if "s" in match.group(3))
    module_totals = {}
    for size, _, _, _, owner in rows:
        module = module_name(owner)
        module_totals[module] = module_totals.get(module, 0) + size

    code_start = min(code_segment["start"] for code_segment in code_segments)
    code_end = max(code_segment["end"] for code_segment in code_segments)
    code_span = code_end - code_start
    if code_span <= 0x10000:
        print("near-code span: %d bytes in %d CODE segments, "
              "%d bytes free of 65536" %
              (code_span, len(code_segments), 0x10000 - code_span))
        print("CODE payload: %d bytes" % total_code)
    else:
        print("multi-segment code: %d bytes in %d CODE segments" %
              (total_code, len(code_segments)))
    print("retained application: %d bytes" % app_bytes)
    print("retained runtime: %d bytes" % runtime_bytes)
    print("unattributed code: %d bytes" % unattributed_bytes)
    print("eliminated symbols: %d" % removed_count)
    print("retained static symbols: %d" % static_count)
    if static_count == 0:
        print("warning: map has no static symbols; link with OPTION STATICS")
    print()
    print("Top retained modules:")
    for module, size in sorted(
            module_totals.items(), key=lambda item: item[1], reverse=True
    )[:args.limit]:
        print("%5d  %s" % (size, module))
    print()
    print("Top retained application footprints "
          "(function plus alignment to next symbol):")
    print_rows(app_rows, args.limit)
    print()
    print("Top retained runtime footprints:")
    print_rows(runtime_rows, args.runtime_limit)

    if data_segments:
        near_total = sum(entry["size"] for entry in data_segments)
        near_start = min(entry["start"] for entry in data_segments)
        near_end = max(entry["end"] for entry in data_segments)
        near_span = near_end - near_start
        attributed_near = sum(row[0] for row in near_rows)
        print()
        print("DGROUP span: %d bytes in %d segments, %d bytes free of 65536" %
              (near_span, len(data_segments), 0x10000 - near_span))
        print("DGROUP segment payload: %d bytes" % near_total)
        print("near data attributed to objects: %d bytes" % attributed_near)
        print("unattributed near: %d bytes "
              "(padding and symbol-less segments such as STACK)" %
              unattributed_near)
        print()
        print("DGROUP segments:")
        for entry in sorted(
                data_segments, key=lambda item: item["size"], reverse=True):
            if entry["size"]:
                print("%5d  %s" % (entry["size"], entry["name"]))
        near_module_totals = {}
        for size, _, _, _, owner in near_rows:
            module = module_name(owner)
            near_module_totals[module] = near_module_totals.get(module, 0) + size
        print()
        print("Top modules by near data:")
        for module, size in sorted(
                near_module_totals.items(), key=lambda item: item[1],
                reverse=True
        )[:args.near_limit]:
            print("%5d  %s" % (size, module))
        print()
        print("Top near objects (object plus alignment to next symbol):")
        for size, segment, offset, names, owner in sorted(
                near_rows, reverse=True)[:args.near_limit]:
            print("%5d  %04x:%04x  %-38s  %s" %
                  (size, segment, offset,
                   "/".join(data_name(name) for name in names),
                   module_name(owner)))

    if args.module:
        module_rows = [
            row for row in app_rows if module_name(row[4]) == args.module
        ]
        if not module_rows:
            raise SystemExit("module not found in retained code: " + args.module)
        print()
        print("All retained footprints in %s (%d bytes):" %
              (args.module, sum(row[0] for row in module_rows)))
        print_rows(module_rows, len(module_rows))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
