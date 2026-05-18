#!/usr/bin/env python3
"""
Analyze an OpenHFTBench binary trace and summarize its order-book footprint.

The input format is the repository's unified 32-byte HftMessage layout:

    uint64_t timestamp
    uint64_t order_id
    uint64_t price
    uint32_t qty
    uint8_t  type
    uint8_t  side
    uint8_t  pad[2]

This utility is primarily meant to answer two public-release questions:

1. How large does the live active set get?
2. How large does the total order-id footprint get?

Those two numbers matter differently for the shipped LOB realizations:

- the lower-fidelity baseline tracks the peak live set more closely
- the hash-map realization uses tombstones and therefore depends on the total
  unique order-id footprint as well
"""

from __future__ import annotations

import argparse
import json
import math
import struct
import sys
from collections import defaultdict
from pathlib import Path


STRUCT_FMT = "<QQQIBB2x"
STRUCT_SIZE = 32

MSG_OTHER = 0
MSG_ADD = 1
MSG_CANCEL = 2
MSG_EXECUTE = 3
MSG_MODIFY = 4
MSG_CLEAR = 5
MSG_HALT = 6

MSG_NAMES = {
    MSG_OTHER: "OTHER",
    MSG_ADD: "ADD",
    MSG_CANCEL: "CANCEL",
    MSG_EXECUTE: "EXECUTE",
    MSG_MODIFY: "MODIFY",
    MSG_CLEAR: "CLEAR",
    MSG_HALT: "HALT",
}


def next_power_of_two(value: int) -> int:
    if value <= 0:
        return 1
    return 1 << (value - 1).bit_length()


def analyze_bin_file(filepath: Path, sample_interval_msgs: int = 10_000) -> dict[str, object]:
    file_size = filepath.stat().st_size
    total_messages = file_size // STRUCT_SIZE

    if file_size % STRUCT_SIZE != 0:
        print(
            f"[warning] File size ({file_size}) is not a multiple of {STRUCT_SIZE}; trailing bytes will be ignored.",
            file=sys.stderr,
        )

    active_orders: dict[int, int] = {}
    seen_order_ids: set[int] = set()

    current_active = 0
    peak_active = 0
    peak_active_msg_idx = 0
    peak_active_ts = 0

    type_counts: dict[int, int] = defaultdict(int)
    samples: list[dict[str, int]] = []

    with filepath.open("rb") as f:
        for idx in range(total_messages):
            raw = f.read(STRUCT_SIZE)
            if len(raw) < STRUCT_SIZE:
                break

            ts, oid, _price, qty, msg_type, _side = struct.unpack(STRUCT_FMT, raw)
            type_counts[msg_type] += 1
            seen_order_ids.add(oid)

            if msg_type == MSG_ADD:
                if active_orders.get(oid, 0) == 0:
                    current_active += 1
                active_orders[oid] = qty

            elif msg_type in {MSG_CANCEL, MSG_EXECUTE}:
                if active_orders.get(oid, 0) > 0:
                    if active_orders[oid] <= qty:
                        active_orders[oid] = 0
                        current_active -= 1
                    else:
                        active_orders[oid] -= qty

            elif msg_type == MSG_CLEAR:
                current_active = 0
                active_orders.clear()

            if current_active > peak_active:
                peak_active = current_active
                peak_active_msg_idx = idx
                peak_active_ts = ts

            if idx % sample_interval_msgs == 0:
                samples.append(
                    {
                        "msg_index": idx,
                        "timestamp_ns": ts,
                        "active_orders": current_active,
                    }
                )

    final_active = current_active

    return {
        "file": filepath.name,
        "file_size_mb": round(file_size / 1024 / 1024, 2),
        "total_messages": total_messages,
        "message_type_distribution": {
            MSG_NAMES.get(key, f"UNKNOWN({key})"): value
            for key, value in sorted(type_counts.items())
        },
        "peak_concurrent_active_orders": peak_active,
        "peak_at_message_index": peak_active_msg_idx,
        "peak_at_timestamp_ns": peak_active_ts,
        "final_active_orders": final_active,
        "unique_order_ids_seen": len(seen_order_ids),
        "samples": samples,
    }


def compute_recommendations(
    stats: dict[str, object],
    linked_list_safety_factor: float,
    hash_load_factor: float,
) -> dict[str, object]:
    peak_active = int(stats["peak_concurrent_active_orders"])
    unique_order_ids = int(stats["unique_order_ids_seen"])

    linked_list_capacity = math.ceil(peak_active * linked_list_safety_factor)
    linked_list_pow2 = next_power_of_two(linked_list_capacity)

    if not 0 < hash_load_factor <= 1:
        raise ValueError("hash_load_factor must be within (0, 1].")

    hash_raw_capacity = math.ceil(unique_order_ids / hash_load_factor)
    hash_pow2 = next_power_of_two(hash_raw_capacity)

    return {
        "linked_list": {
            "peak_concurrent_active_orders": peak_active,
            "safety_factor": linked_list_safety_factor,
            "raw_capacity": linked_list_capacity,
            "recommended_capacity_pow2": linked_list_pow2,
            "estimated_memory_mb": round(linked_list_pow2 * 24 / 1024 / 1024, 2),
            "cpp_constant": f"static constexpr size_t LINKEDLIST_LOB_SIZE = {linked_list_pow2};",
        },
        "hash_map": {
            "unique_order_ids_seen": unique_order_ids,
            "target_load_factor": hash_load_factor,
            "raw_capacity": hash_raw_capacity,
            "recommended_capacity_pow2": hash_pow2,
            "estimated_memory_mb": round(hash_pow2 * 24 / 1024 / 1024, 2),
            "cpp_constant": f"static constexpr size_t HASHMAP_LOB_SIZE = {hash_pow2};",
        },
    }


def print_report(stats: dict[str, object], recommendations: dict[str, object]) -> None:
    print("=" * 72)
    print("OpenHFTBench LOB Footprint Report")
    print("=" * 72)
    print(f"File:            {stats['file']}")
    print(f"Size:            {stats['file_size_mb']} MB")
    print(f"Total messages:  {stats['total_messages']:,}")

    print("\nMessage type distribution:")
    for name, count in stats["message_type_distribution"].items():
        pct = count / stats["total_messages"] * 100 if stats["total_messages"] else 0
        print(f"  {name:>10s}: {count:>12,} ({pct:5.1f}%)")

    print("\nOrder-footprint summary:")
    print(f"  Unique order IDs seen:        {stats['unique_order_ids_seen']:,}")
    print(f"  Peak concurrent active:       {stats['peak_concurrent_active_orders']:,}")
    print(f"  Peak at message index:        {stats['peak_at_message_index']:,}")
    print(f"  Final active orders:          {stats['final_active_orders']:,}")

    linked_list = recommendations["linked_list"]
    hash_map = recommendations["hash_map"]

    print("\nSuggested lower-fidelity baseline sizing:")
    print(f"  Raw capacity:                 {linked_list['raw_capacity']:,}")
    print(f"  Rounded capacity:             {linked_list['recommended_capacity_pow2']:,}")
    print(f"  Estimated memory:             {linked_list['estimated_memory_mb']} MB")
    print(f"  C++ constant:                 {linked_list['cpp_constant']}")

    print("\nSuggested hash-map sizing:")
    print(f"  Raw capacity:                 {hash_map['raw_capacity']:,}")
    print(f"  Rounded capacity:             {hash_map['recommended_capacity_pow2']:,}")
    print(f"  Estimated memory:             {hash_map['estimated_memory_mb']} MB")
    print(f"  C++ constant:                 {hash_map['cpp_constant']}")
    print("=" * 72)


def main() -> None:
    parser = argparse.ArgumentParser(
        description="Analyze an OpenHFTBench .bin trace and estimate LOB sizing requirements."
    )
    parser.add_argument("bin_file", type=Path, help="Path to the HftMessage .bin file")
    parser.add_argument(
        "--output",
        choices=["text", "json"],
        default="text",
        help="Output format (default: text)",
    )
    parser.add_argument(
        "--sample-interval",
        type=int,
        default=10_000,
        help="Record active-order samples every N messages (default: 10000)",
    )
    parser.add_argument(
        "--linked-list-safety-factor",
        type=float,
        default=1.7,
        help="Safety factor applied to the peak live set for the lower-fidelity baseline (default: 1.7)",
    )
    parser.add_argument(
        "--hash-load-factor",
        type=float,
        default=0.50,
        help="Target load factor for the hash-map realization (default: 0.50)",
    )
    args = parser.parse_args()

    if not args.bin_file.is_file():
        print(f"error: file not found: {args.bin_file}", file=sys.stderr)
        sys.exit(1)

    print(f"[info] Analyzing: {args.bin_file}", file=sys.stderr)
    stats = analyze_bin_file(args.bin_file, sample_interval_msgs=args.sample_interval)
    recommendations = compute_recommendations(
        stats=stats,
        linked_list_safety_factor=args.linked_list_safety_factor,
        hash_load_factor=args.hash_load_factor,
    )

    if args.output == "json":
        output = {
            "statistics": {k: v for k, v in stats.items() if k != "samples"},
            "recommendations": recommendations,
            "trend_samples": stats["samples"],
        }
        print(json.dumps(output, indent=2))
    else:
        print_report(stats, recommendations)


if __name__ == "__main__":
    main()
