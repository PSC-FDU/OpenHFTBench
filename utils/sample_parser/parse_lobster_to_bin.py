#!/usr/bin/env python3
"""
Convert a LOBSTER message CSV into the 32-byte HftMessage binary format used by
OpenHFTBench.

The repository bundles a small synthetic LOBSTER-format CSV for parser smoke
testing. For more realistic experiments, you can replace it with a downloaded
LOBSTER sample or any compatible message CSV by passing explicit paths.
"""

from __future__ import annotations

import argparse
import csv
import json
import struct
import sys
from collections import Counter
from pathlib import Path


ROOT = Path(__file__).resolve().parents[2]
DEFAULT_INPUT = ROOT / "data_sample" / "lobster_parser_smoke.csv"
DEFAULT_OUTPUT = ROOT / "memory_file" / "lobster_data.bin"

STRUCT_FMT = "<QQQIBB2x"
MESSAGE_SIZE = 32

HFT_TYPE_NAMES = {
    1: "ADD",
    2: "CANCEL",
    3: "EXECUTE",
    6: "HALT",
}


def resolve_under_root(path: Path) -> Path:
    if path.is_absolute():
        return path
    return ROOT / path


def map_message_type(raw_type: int) -> int | None:
    if raw_type == 1:
        return 1  # ADD
    if raw_type in {2, 3}:
        return 2  # CANCEL
    if raw_type in {4, 5}:
        return 3  # EXECUTE
    if raw_type == 7:
        return 6  # HALT
    return None


def convert_lobster_to_binary(
    input_csv: Path,
    output_bin: Path,
    max_messages: int = 0,
) -> dict[str, object]:
    input_csv = input_csv.resolve()
    output_bin = output_bin.resolve()

    if max_messages < 0:
        raise ValueError("max_messages must be non-negative")

    total_rows = 0
    written_messages = 0
    skipped_rows = 0
    raw_type_counts: Counter[int] = Counter()
    mapped_type_counts: Counter[str] = Counter()

    output_bin.parent.mkdir(parents=True, exist_ok=True)

    with input_csv.open("r", newline="", encoding="utf-8") as src, output_bin.open("wb") as dst:
        reader = csv.reader(src)
        for row in reader:
            total_rows += 1

            if len(row) < 6:
                skipped_rows += 1
                continue

            try:
                timestamp_ns = int(float(row[0]) * 1e9)
                raw_type = int(row[1])
                order_id = int(row[2])
                qty = int(row[3])
                price = int(row[4])
                raw_side = int(row[5])
            except ValueError:
                skipped_rows += 1
                continue

            raw_type_counts[raw_type] += 1
            msg_type = map_message_type(raw_type)
            if msg_type is None:
                skipped_rows += 1
                continue

            side = 1 if raw_side == 1 else 0
            payload = struct.pack(
                STRUCT_FMT,
                timestamp_ns,
                order_id,
                price,
                qty,
                msg_type,
                side,
            )
            dst.write(payload)
            written_messages += 1
            mapped_type_counts[HFT_TYPE_NAMES[msg_type]] += 1

            if max_messages > 0 and written_messages >= max_messages:
                break

    output_size = output_bin.stat().st_size
    if output_size % MESSAGE_SIZE != 0:
        raise ValueError(
            f"Output file size {output_size} is not a multiple of {MESSAGE_SIZE} bytes"
        )

    metadata = {
        "input_csv": str(input_csv),
        "output_bin": str(output_bin),
        "message_size_bytes": MESSAGE_SIZE,
        "message_limit": max_messages,
        "total_rows": total_rows,
        "written_messages": written_messages,
        "skipped_rows": skipped_rows,
        "output_file_size_bytes": output_size,
        "raw_type_counts": dict(sorted(raw_type_counts.items())),
        "mapped_type_counts": dict(mapped_type_counts),
    }
    return metadata


def main() -> None:
    parser = argparse.ArgumentParser(
        description="Convert a LOBSTER message CSV into OpenHFTBench's 32-byte binary event format."
    )
    parser.add_argument(
        "input_csv",
        nargs="?",
        type=Path,
        default=DEFAULT_INPUT,
        help=f"Input LOBSTER message CSV (default bundled smoke file: {DEFAULT_INPUT})",
    )
    parser.add_argument(
        "output_bin",
        nargs="?",
        type=Path,
        default=DEFAULT_OUTPUT,
        help=f"Output binary file (default: {DEFAULT_OUTPUT})",
    )
    parser.add_argument(
        "--meta-out",
        type=Path,
        help="Optional JSON metadata output path.",
    )
    parser.add_argument(
        "--max-messages",
        type=int,
        default=0,
        help="Maximum number of valid messages to emit. Use 0 for the full input (default: 0).",
    )
    args = parser.parse_args()

    try:
        metadata = convert_lobster_to_binary(
            resolve_under_root(args.input_csv),
            resolve_under_root(args.output_bin),
            max_messages=args.max_messages,
        )
    except (FileNotFoundError, ValueError) as exc:
        print(f"error: {exc}", file=sys.stderr)
        print(
            "hint: use the bundled synthetic smoke file, or download a free sample from "
            "https://data.lobsterdata.com/info/DataSamples.php and pass the CSV path explicitly.",
            file=sys.stderr,
        )
        sys.exit(1)

    if args.meta_out:
        meta_out = resolve_under_root(args.meta_out)
        meta_out.parent.mkdir(parents=True, exist_ok=True)
        meta_out.write_text(json.dumps(metadata, indent=2), encoding="utf-8")

    print(json.dumps(metadata, indent=2))


if __name__ == "__main__":
    main()
