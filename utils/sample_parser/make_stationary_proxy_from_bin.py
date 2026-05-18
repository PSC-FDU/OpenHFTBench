#!/usr/bin/env python3
"""
Generate a simplified proxy trace from an existing HftMessage .bin file.

Default mode:
  - keep message contents unchanged
  - preserve intra-chunk ordering
  - randomly permute chunk order with a deterministic seed

This is useful for constructing a "stationary-ish" proxy baseline that
retains local event structure while disrupting the global temporal evolution
and state buildup pattern of the original trace.
"""

from __future__ import annotations

import argparse
import json
import math
import random
from pathlib import Path


MESSAGE_SIZE = 32
ROOT = Path(__file__).resolve().parents[2]


def resolve_under_root(path: Path) -> Path:
    if path.is_absolute():
        return path
    return ROOT / path


def chunk_count(num_messages: int, chunk_messages: int) -> int:
    if num_messages == 0:
        return 0
    return math.ceil(num_messages / chunk_messages)


def permute_chunks(
    input_path: Path,
    output_path: Path,
    chunk_messages: int,
    seed: int,
) -> dict[str, object]:
    if chunk_messages <= 0:
        raise ValueError("chunk_messages must be positive")

    file_size = input_path.stat().st_size
    if file_size % MESSAGE_SIZE != 0:
        raise ValueError(
            f"Input file size {file_size} is not a multiple of {MESSAGE_SIZE} bytes"
        )

    total_messages = file_size // MESSAGE_SIZE
    chunk_bytes = chunk_messages * MESSAGE_SIZE

    chunks: list[bytes] = []
    with input_path.open("rb") as f:
        while True:
            buf = f.read(chunk_bytes)
            if not buf:
                break
            chunks.append(buf)

    indices = list(range(len(chunks)))
    rng = random.Random(seed)
    rng.shuffle(indices)

    output_path.parent.mkdir(parents=True, exist_ok=True)
    with output_path.open("wb") as out:
        for idx in indices:
            out.write(chunks[idx])

    return {
        "input_path": str(input_path),
        "output_path": str(output_path),
        "total_messages": total_messages,
        "message_size_bytes": MESSAGE_SIZE,
        "chunk_messages": chunk_messages,
        "chunk_count": chunk_count(total_messages, chunk_messages),
        "seed": seed,
        "mode": "permute_chunks",
    }


def main() -> None:
    parser = argparse.ArgumentParser(
        description="Create a simplified proxy trace by permuting message chunks."
    )
    parser.add_argument("input_bin", type=Path, help="Input HftMessage .bin file")
    parser.add_argument("output_bin", type=Path, help="Output proxy .bin file")
    parser.add_argument(
        "--chunk-messages",
        type=int,
        default=10000,
        help="Messages per chunk before permutation (default: 10000)",
    )
    parser.add_argument(
        "--seed",
        type=int,
        default=42,
        help="Deterministic RNG seed (default: 42)",
    )
    parser.add_argument(
        "--meta-out",
        type=Path,
        help="Optional JSON metadata output path",
    )
    args = parser.parse_args()

    metadata = permute_chunks(
        input_path=resolve_under_root(args.input_bin),
        output_path=resolve_under_root(args.output_bin),
        chunk_messages=args.chunk_messages,
        seed=args.seed,
    )

    if args.meta_out:
        meta_out = resolve_under_root(args.meta_out)
        meta_out.parent.mkdir(parents=True, exist_ok=True)
        meta_out.write_text(json.dumps(metadata, indent=2), encoding="utf-8")

    print(json.dumps(metadata, indent=2))


if __name__ == "__main__":
    main()
