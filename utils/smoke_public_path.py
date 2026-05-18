#!/usr/bin/env python3
"""
Run the smallest public-path workflow for OpenHFTBench:

1. Convert the bundled synthetic LOBSTER-format smoke CSV into the unified 32-byte binary format.
2. Configure a native xmake build.
3. Build one canonical pipeline target.
4. Run one validation pass.
"""

from __future__ import annotations

import argparse
import shutil
import subprocess
import sys
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
PARSER = ROOT / "utils" / "sample_parser" / "parse_lobster_to_bin.py"
DEFAULT_INPUT_CSV = ROOT / "data_sample" / "lobster_parser_smoke.csv"
OUTPUT_BIN = ROOT / "memory_file" / "lobster_data.bin"
OUTPUT_META = ROOT / "memory_file" / "lobster_data.meta.json"
DEFAULT_TARGET = "pipeline_hashMap_linear_native"


def run(cmd: list[str], cwd: Path | None = None) -> None:
    printable = " ".join(cmd)
    print(f"+ {printable}")
    subprocess.run(cmd, cwd=cwd or ROOT, check=True)


def main() -> None:
    parser = argparse.ArgumentParser(description="Run the public native smoke path.")
    parser.add_argument(
        "--input-csv",
        type=Path,
        default=DEFAULT_INPUT_CSV,
        help=f"LOBSTER message CSV to convert (default bundled smoke file: {DEFAULT_INPUT_CSV})",
    )
    parser.add_argument("--xmake", default="xmake", help="xmake executable (default: xmake)")
    parser.add_argument("--target", default=DEFAULT_TARGET, help=f"Target to build and run (default: {DEFAULT_TARGET})")
    parser.add_argument("--iterations", default="1", help="Iteration count passed to the benchmark binary")
    parser.add_argument("--skip-build", action="store_true", help="Only convert the sample data")
    parser.add_argument("--skip-run", action="store_true", help="Build but do not execute the binary")
    args = parser.parse_args()

    try:
        input_csv = args.input_csv if args.input_csv.is_absolute() else ROOT / args.input_csv
        if not input_csv.exists():
            raise FileNotFoundError(
                "LOBSTER input CSV not found. Use the bundled synthetic smoke file, or pass "
                "--input-csv <path> with a downloaded real LOBSTER message CSV."
            )

        if shutil.which(args.xmake) is None and not args.skip_build:
            raise FileNotFoundError(f"xmake executable not found: {args.xmake}")

        OUTPUT_BIN.parent.mkdir(parents=True, exist_ok=True)

        run(
            [
                sys.executable,
                str(PARSER),
                str(input_csv),
                str(OUTPUT_BIN),
                "--meta-out",
                str(OUTPUT_META),
            ]
        )

        if args.skip_build:
            return

        run([args.xmake, "f", "--gem5=n", "--google_bench=n", "--validation=y"])
        run([args.xmake, "build", args.target])

        if args.skip_run:
            return

        run([str(ROOT / "bin" / args.target), str(OUTPUT_BIN), args.iterations])
    except (FileNotFoundError, subprocess.CalledProcessError) as exc:
        print(f"error: {exc}", file=sys.stderr)
        sys.exit(1)


if __name__ == "__main__":
    main()
