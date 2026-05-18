#!/usr/bin/env python3
"""
Run all native strategy binaries in the build directory and compare validation
checksums across logic-equivalent variants.

This utility is meant for quick regression checks after changing runner logic,
buffering modes, or build configuration.
"""

from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
from collections import defaultdict
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
DEFAULT_BIN_DIR = ROOT / "bin"
DEFAULT_DATA_FILE = ROOT / "memory_file" / "lobster_data.bin"
CHECKSUM_PATTERN = re.compile(r"Global Checksum:\s+(0x[0-9a-fA-F]+)")


def find_executables(directory: Path) -> list[Path]:
    if not directory.exists():
        raise FileNotFoundError(f"Build directory not found: {directory}")
    return sorted(path for path in directory.iterdir() if path.is_file() and path.name.startswith("strategy_") and path.name.endswith("_native"))


def run_benchmark(executable: Path, data_file: Path, timeout: int) -> str | None:
    print(f"Running {executable.name} ...", end="", flush=True)
    try:
        result = subprocess.run(
            [str(executable), str(data_file), "1"],
            capture_output=True,
            text=True,
            timeout=timeout,
            check=False,
        )
    except subprocess.TimeoutExpired:
        print(" FAILED (timeout)")
        return None
    except OSError as exc:
        print(f" FAILED ({exc})")
        return None

    if result.returncode != 0:
        print(f" FAILED (return code {result.returncode})")
        if result.stderr.strip():
            print(result.stderr.strip())
        return None

    match = CHECKSUM_PATTERN.search(result.stdout)
    if not match:
        print(" FAILED (no checksum found)")
        return None

    checksum = match.group(1)
    print(f" OK ({checksum})")
    return checksum


def get_feature_set(filename: str) -> str:
    name = os.path.basename(filename)
    if "_full_" in name:
        return "ALPHA_PLUS_IO"
    if "_alpha_" in name:
        return "ALPHA_ONLY"
    if "_io_" in name:
        return "IO_ONLY"
    return "BASELINE_LOGIC"


def main() -> None:
    parser = argparse.ArgumentParser(description="Validate native strategy binaries by comparing deterministic checksums.")
    parser.add_argument(
        "--bin-dir",
        type=Path,
        default=DEFAULT_BIN_DIR,
        help=f"Directory containing built strategy binaries (default: {DEFAULT_BIN_DIR})",
    )
    parser.add_argument(
        "--data-file",
        type=Path,
        default=DEFAULT_DATA_FILE,
        help=f"Input .bin file passed to each executable (default: {DEFAULT_DATA_FILE})",
    )
    parser.add_argument(
        "--timeout",
        type=int,
        default=30,
        help="Per-binary timeout in seconds (default: 30)",
    )
    args = parser.parse_args()

    if not args.data_file.is_file():
        print(
            "error: input data file not found. Generate a public-path binary first, for example with:\n"
            "  python3 utils/sample_parser/parse_lobster_to_bin.py",
            file=sys.stderr,
        )
        sys.exit(1)

    if args.data_file.suffix != ".bin":
        print(f"error: expected a .bin input file, got: {args.data_file}", file=sys.stderr)
        sys.exit(1)

    executables = find_executables(args.bin_dir)
    if not executables:
        print("error: no native strategy executables found. Run xmake build first.", file=sys.stderr)
        sys.exit(1)

    print("=== Strategy Validation Suite ===")
    print(f"Binary directory: {args.bin_dir}")
    print(f"Data file:        {args.data_file}")

    results: dict[str, dict[str, list[str]]] = defaultdict(lambda: defaultdict(list))
    success_count = 0

    for exe in executables:
        checksum = run_benchmark(exe, args.data_file, args.timeout)
        if checksum:
            results[get_feature_set(exe.name)][checksum].append(exe.name)
            success_count += 1

    print("\n=== Validation Results ===")

    if success_count == 0:
        print("No strategy benchmark completed successfully.", file=sys.stderr)
        sys.exit(1)

    all_passed = True
    for group, checksums in results.items():
        print(f"\nGroup: {group}")
        if len(checksums) == 1:
            checksum = next(iter(checksums))
            files = checksums[checksum]
            print(f"  PASS: all {len(files)} binaries matched {checksum}")
        else:
            all_passed = False
            print("  FAIL: checksum mismatch detected")
            for checksum, files in checksums.items():
                print(f"    {checksum}:")
                for filename in files:
                    print(f"      - {filename}")

    sys.exit(0 if all_passed else 1)


if __name__ == "__main__":
    main()
