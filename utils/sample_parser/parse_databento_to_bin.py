#!/usr/bin/env python3
"""
Convert a Databento MBO CSV into OpenHFTBench's 32-byte HftMessage format.

The repository bundles a small synthetic Databento-format CSV for parser smoke
testing. For more realistic experiments, replace it with your own downloaded
Databento CSV.

Expected Databento download settings:

- delivery format: CSV
- schema: MBO
- timestamps: Unix / nanoseconds
- numeric encoding: fixed-point

Recommended local layout:

- place the raw Databento CSV under `data_sample/databento_sample/`
- let the parsed `.bin` output live under `memory_file/`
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
STRUCT_FMT = "<QQQIBB2x"
MESSAGE_SIZE = 32
DEFAULT_INPUT = ROOT / "data_sample" / "databento_parser_smoke.csv"
RECOMMENDED_INPUT_DIR = ROOT / "data_sample" / "databento_sample"

HFT_TYPE_NAMES = {
    1: "ADD",
    2: "CANCEL",
    3: "EXECUTE",
    4: "MODIFY",
    5: "CLEAR",
}


def resolve_under_root(path: Path) -> Path:
    if path.is_absolute():
        return path
    return ROOT / path


def default_output_for(input_csv: Path) -> Path:
    stem = input_csv.stem.replace(".mbo", "")
    return ROOT / "memory_file" / f"{stem}.bin"


def map_databento_action(action: str, order_id: int) -> int | None:
    if action == "A":
        return 1
    if action == "C":
        return 2
    if action == "M":
        return 4
    if action == "R":
        return 5
    if action == "F":
        return 3
    if action == "T" and order_id != 0:
        return 3
    return None


def parse_side(raw_side: str) -> int:
    return 1 if raw_side == "B" else 0


def convert_databento_csv_to_bin(
    input_csv: Path,
    output_bin: Path,
    max_messages: int = 0,
) -> dict[str, object]:
    input_csv = input_csv.resolve()
    output_bin = output_bin.resolve()

    if max_messages < 0:
        raise ValueError("max_messages must be non-negative")
    if input_csv.suffix.lower() != ".csv":
        raise ValueError("Databento input must be provided as a .csv file")

    total_rows = 0
    written_messages = 0
    skipped_rows = 0
    raw_action_counts: Counter[str] = Counter()
    mapped_type_counts: Counter[str] = Counter()

    output_bin.parent.mkdir(parents=True, exist_ok=True)

    with input_csv.open("r", encoding="utf-8", newline="") as src, output_bin.open("wb") as dst:
        reader = csv.DictReader(src)
        required_fields = {"ts_event", "order_id", "price", "size", "action", "side"}
        missing_fields = required_fields.difference(reader.fieldnames or [])
        if missing_fields:
            missing = ", ".join(sorted(missing_fields))
            raise ValueError(f"Input CSV is missing required columns: {missing}")

        for row in reader:
            total_rows += 1
            action = row["action"]
            raw_action_counts[action] += 1

            try:
                order_id = int(row["order_id"])
                timestamp = int(int(row["ts_event"]) % 86_400_000_000_000)
                price = int(int(row["price"]) // 100000)
                qty = int(row["size"])
            except ValueError:
                skipped_rows += 1
                continue

            msg_type = map_databento_action(action, order_id)
            if msg_type is None:
                skipped_rows += 1
                continue

            payload = struct.pack(
                STRUCT_FMT,
                timestamp,
                order_id,
                price,
                qty,
                msg_type,
                parse_side(row["side"]),
            )
            dst.write(payload)
            written_messages += 1
            mapped_type_counts[HFT_TYPE_NAMES[msg_type]] += 1

            if max_messages > 0 and written_messages >= max_messages:
                break

    output_size = output_bin.stat().st_size
    if output_size % MESSAGE_SIZE != 0:
        raise ValueError(f"Output file size {output_size} is not a multiple of {MESSAGE_SIZE} bytes")

    return {
        "input_csv": str(input_csv),
        "output_bin": str(output_bin),
        "message_size_bytes": MESSAGE_SIZE,
        "message_limit": max_messages,
        "total_rows": total_rows,
        "written_messages": written_messages,
        "skipped_rows": skipped_rows,
        "output_file_size_bytes": output_size,
        "raw_action_counts": dict(sorted(raw_action_counts.items())),
        "mapped_type_counts": dict(mapped_type_counts),
    }


def main() -> None:
    parser = argparse.ArgumentParser(
        description="Convert a Databento MBO CSV into OpenHFTBench's 32-byte binary event format."
    )
    parser.add_argument(
        "input_csv",
        nargs="?",
        type=Path,
        default=DEFAULT_INPUT,
        help=(
            "Input Databento MBO CSV. Default bundled smoke file: "
            f"{DEFAULT_INPUT}. Recommended real-data path: {RECOMMENDED_INPUT_DIR}/<file>.csv"
        ),
    )
    parser.add_argument(
        "output_bin",
        nargs="?",
        type=Path,
        help="Output binary file (default: memory_file/<input-stem>.bin)",
    )
    parser.add_argument(
        "--max-messages",
        type=int,
        default=0,
        help="Maximum number of valid messages to emit. Use 0 for the full input (default: 0).",
    )
    parser.add_argument("--meta-out", type=Path, help="Optional JSON metadata output path")
    args = parser.parse_args()

    input_csv = resolve_under_root(args.input_csv)
    output_bin = resolve_under_root(args.output_bin) if args.output_bin else default_output_for(input_csv)

    try:
        metadata = convert_databento_csv_to_bin(
            input_csv,
            output_bin,
            max_messages=args.max_messages,
        )
    except (FileNotFoundError, ValueError) as exc:
        print(f"error: {exc}", file=sys.stderr)
        print(
            "hint: use the bundled synthetic smoke file, or download Databento as CSV with MBO schema, "
            "Unix timestamps, and fixed-point numbers; place the raw file under "
            "data_sample/databento_sample/ if you want to follow the repository layout.",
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
