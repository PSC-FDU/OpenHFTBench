# OpenHFTBench

OpenHFTBench is a benchmark framework for temporal structure in stateful event
processing. This repository contains the benchmark core, parser-compatible
smoke inputs, native build targets, and benchmark-side gem5 build targets used
by the paper artifact.

## Scope

Included here:

- Benchmark source code under `include/` and `src/`
- Parser and validation utilities under `utils/`
- Bundled synthetic CSV smoke inputs under `data_sample/`
- Native build targets
- gem5-targeted benchmark executables
- Public-path smoke-test workflow

Deliberately not included here:

- A patched gem5 checkout
- gem5 branch history
- gem5-side event-profiling backend implementation
- simulator patches for custom stat hooks or related event-profiling support
- vendor-licensed raw datasets beyond what you explicitly choose to redistribute

The intended release split is:

- This repository: benchmark core, utility scripts, parser smoke inputs,
  public-path reproduction, benchmark-side gem5 build support
- Separate repository: patched gem5, event-profiling backend, simulator
  configuration, and any custom pseudo-op support

## Quick Start

### Native smoke path

Convert the bundled synthetic LOBSTER-format CSV:

```bash
python3 utils/sample_parser/parse_lobster_to_bin.py
```

Build one canonical native target:

```bash
xmake f --gem5=n --google_bench=n --validation=y
xmake build pipeline_hashMap_linear_native
```

Run one validation pass:

```bash
./bin/pipeline_hashMap_linear_native memory_file/lobster_data.bin 1
```

Or run the same end-to-end path with one helper:

```bash
python3 utils/smoke_public_path.py
```

### gem5-targeted build path

This repository can also compile gem5-targeted executables, but it expects an
external gem5 environment.

Prepare gem5 from the official repository plus the release patch:

```bash
git clone https://github.com/gem5/gem5
cd gem5
git checkout v25.1
git rev-parse --short HEAD   # expected: 7a2b0e4
git apply /path/to/gem5-OpenHFTBench.patch
```

The `gem5-OpenHFTBench.patch` file is provided in this repository's release
assets. After applying it, build gem5 in the usual upstream way:

```bash
scons build/X86/gem5.fast -j$(nproc)
```

Then build `libm5.a` from `util/m5`:

```bash
cd util/m5
scons build/x86/out/libm5.a
```

That produces:

- `build/X86/gem5.fast`
- `util/m5/build/x86/out/libm5.a`

Once that gem5 tree is ready, point OpenHFTBench at it:

```bash
xmake f --gem5=y --gem5_root=/path/to/gem5 --per_event_stats=y
xmake build pipeline_hashMap_linear_gem5
```

gem5 builds expect:

- `<gem5/m5ops.h>`
- `libm5`
- any custom `m5_read_stat()` identifiers required by the benchmark

## Data and Release Policy

### Bundled smoke inputs

The repository bundles two small synthetic parser-smoke CSVs under
`data_sample/`:

- `lobster_parser_smoke.csv`
- `databento_parser_smoke.csv`

They match the expected file formats but do not correspond to real market data.
They are intended to validate parser compatibility and the end-to-end public
path, not to support performance or realism claims.

### LOBSTER path

For realistic small-scale validation, LOBSTER provides free sample data here:

- [LOBSTER Data Samples](https://data.lobsterdata.com/info/DataSamples.php)

Recommended use:

- verify that the converters work
- validate a native build
- run a small public smoke test with real-format public data

### Databento path

For richer single-day experiments, Databento is the recommended vendor-backed
path:

- [Databento](https://databento.com)

Practical notes:

- The bundled `data_sample/databento_parser_smoke.csv` is only for parser smoke
  testing.
- As of May 18, 2026, Databento's public pricing page lists USD 125 in signup
  credits.
- For a single Nasdaq symbol, one trading day of MBO data is usually around or
  below USD 1.
- You must download the raw data in CSV format.
- Download MBO data only.
- In the download page's extra options, select Unix timestamps and fixed-point
  numeric representation.
- The recommended local layout is `data_sample/databento_sample/*.csv` for raw
  inputs and `memory_file/*.bin` for parsed outputs.

### Redistribution guidance

- Do not assume Databento raw files can be mirrored publicly.
- Do not commit large derived `.bin` files from licensed traces to a public
  release branch without an audit.
- Keep scripts and regeneration instructions even when raw data cannot be
  shipped.
- Derived outputs under `memory_file/*.bin` and parser metadata JSON should
  usually stay local or be regenerated on demand.

### Release checklist

1. Re-check every file under `data_sample/`.
2. Re-check every derived artifact under `memory_file/`.
3. Remove or relocate anything that depends on vendor redistribution approval.
4. Keep scripts and regeneration instructions even when raw data cannot be
   shipped.

## Parsers and Utilities

Recommended public entry points:

- `utils/smoke_public_path.py`
  Run the end-to-end public native smoke path using the bundled synthetic
  LOBSTER-format CSV.
- `utils/sample_parser/parse_lobster_to_bin.py`
  Convert a LOBSTER message CSV into the benchmark's 32-byte binary format.
  Supports `--max-messages`.
- `utils/sample_parser/parse_databento_to_bin.py`
  Convert a Databento MBO CSV into the benchmark's 32-byte binary format.
  Supports `--max-messages`.
- `utils/sample_parser/make_stationary_proxy_from_bin.py`
  Build a deterministic chunk-permuted proxy trace from an existing binary
  trace.
- `utils/analyze_lob_profile.py`
  Inspect a benchmark binary trace and estimate order-id footprint and live-set
  growth.
- `utils/validate_strategy.py`
  Run the native strategy binaries and compare validation checksums across
  variants.

Developer-facing helper:

- `utils/validate_mem.cpp`
  Lightweight binary inspector for the first N messages of a generated trace.

## Build Model

Native targets build by default. When `--gem5=y` is enabled, equivalent
`_gem5` targets are also generated.

Canonical application targets:

- `lob_hashMap_native`
- `lob_linkedList_native`
- `strategy_linear_native`
- `strategy_ring_native`
- `pipeline_hashMap_linear_native`
- `pipeline_hashMap_ring_native`
- `pipeline_linkedList_linear_native`
- `pipeline_linkedList_ring_native`

Optional DMA variants are added when `--dma=y` is enabled.

Optional Google Benchmark targets are added when `--google_bench=y` is enabled:

- `lob_throughput_google`
- `lob_latency_google`
- `strategy_google`
- `pipeline_google`

Build-time feature flags:

- `--validation=y|n`
- `--gem5=y|n`
- `--gem5_root=/path/to/gem5`
- `--google_bench=y|n`
- `--dma=y|n`
- `--alpha_calc=y|n`
- `--doorbell_io=y|n`
- `--per_event_stats=y|n`
- `--phase_profiling=y|n`
- `--book_scan_depth=<N>`

## Repository Layout

```text
include/
  common/      shared message, loader, and validation code
  lob/         order book implementations and dispatch
  strategy/    strategy state, dispatch, and runners
  pipeline/    integrated pipeline runners and profiling
  gem5/        gem5-facing stat and control wrappers
src/
  lob/         LOB applications and benchmarks
  strategy/    strategy applications and benchmarks
  pipeline/    pipeline applications and benchmarks
data_sample/
  lobster_parser_smoke.csv
  databento_parser_smoke.csv
utils/
  sample_parser/   public and licensed trace conversion scripts
  smoke_public_path.py
  analyze_lob_profile.py
  validate_strategy.py
  validate_mem.cpp
```

## Current Recommendations

- Use the bundled synthetic CSVs for parser smoke tests.
- Switch to downloaded real CSVs for realistic experiments.
- Treat Databento-backed workflows as optional, licensed extensions.
- Keep gem5-facing source code here, but publish the patched simulator
  separately.
- Finalize the repository license before making the public mirror live.
