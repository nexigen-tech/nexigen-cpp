# Fuzz targets

Six libFuzzer targets cover the parser and wire-format surfaces of the
release bar. They build only with Clang and `-DNEXIGEN_BUILD_FUZZERS=ON`; the
ordinary test build does not link libFuzzer.

| Target | Harness | Corpus | Surface |
|---|---|---|---|
| `http_parse` | `http_parse_fuzz.cpp` | `corpus/http_parse/` | request line, headers, URL decoding, query values |
| `eds_sdo` | `eds_sdo_fuzz.cpp` | `corpus/eds_sdo/` | CiA 306 EDS text and SDO expedited/segmented assembly |
| `nxrec_reader` | `nxrec_reader_fuzz.cpp` | `corpus/nxrec_reader/` | bare `.nxrec` segment reader and `.nxvid` frame read |
| `mcap_chunk` | `mcap_chunk_fuzz.cpp` | `corpus/mcap_chunk/` | MCAP reader: summary and chunk decoding |
| `settings_json` | `settings_json_fuzz.cpp` | `corpus/settings_json/` | chrono settings JSON loader and merge |
| `schema_descriptor` | `schema_descriptor_fuzz.cpp` | `corpus/schema_descriptor/` | `nexigen.pod.v1`/JSON schema descriptors and payload decode |

## Build

```sh
cmake -S . -B build/fuzz -G Ninja \
  -DCMAKE_BUILD_TYPE=Debug \
  -DCMAKE_CXX_COMPILER=clang++ \
  -DNEXIGEN_BUILD_FUZZERS=ON \
  -DNEXIGEN_BUILD_TESTS=OFF \
  -DNEXIGEN_BUILD_EXAMPLES=OFF \
  -DNEXIGEN_BUILD_TOOLS=OFF \
  -DNEXIGEN_ENABLE_MCAP=ON
cmake --build build/fuzz --parallel 2
```

`NEXIGEN_ENABLE_MCAP=ON` adds the `mcap_chunk` target (the MCAP dependency is
fetched by CMake). Without it the other five still build.

## Replay the committed corpus

Every target replays its corpus in CI:

```sh
./build/fuzz/nexigen_http_parse_fuzz   tests/fuzz/corpus/http_parse
./build/fuzz/nexigen_eds_sdo_fuzz      tests/fuzz/corpus/eds_sdo
./build/fuzz/nexigen_nxrec_reader_fuzz tests/fuzz/corpus/nxrec_reader
./build/fuzz/nexigen_mcap_chunk_fuzz   tests/fuzz/corpus/mcap_chunk
./build/fuzz/nexigen_settings_json_fuzz tests/fuzz/corpus/settings_json
./build/fuzz/nexigen_schema_descriptor_fuzz tests/fuzz/corpus/schema_descriptor
```

Add `-max_total_time=300` to fuzz beyond the seeds.

## Reproduce a crash

libFuzzer writes the crashing input as `crash-<hash>` in the working directory
and prints the target name. Re-run it against the same target:

```sh
./build/fuzz/nexigen_eds_sdo_fuzz crash-<hash>
```

The sanitizer report (AddressSanitizer/UBSan) names the failing frame. A crash
reproduced from a committed input follows the same command with the seed path.
To verify the gate itself, any temporary harness that traps on a one-byte input
(e.g. `if (size == 1 && data[0] == '!') __builtin_trap();`) is reproduced by
`printf '!' > /tmp/crash && ./build/fuzz/<target> /tmp/crash`; remove the trap
after the check.

## Corpus layout

`tests/fuzz/corpus/<target>/` holds one seed per file. Seeds are small,
hand-minimized inputs; libFuzzer may add new files during a local run, but only
reviewed/minimized inputs are committed. Binary seeds are raw bytes (no
encoding). Keep the directories small enough to replay in seconds.

## Nightly matrix and status

```sh
scripts/run-fuzz-matrix.sh build/fuzz 30
python3 cmake/check_fuzz_status.py --root .
```

The matrix writes `quality/fuzz-status.tsv`
(`target`, `last_run`, `last_crash_date`, `corpus_size`). The gate fails when a
target did not run in the last 48 hours or when its newest crash is younger
than 30 days, so a target cannot silently disappear from the matrix.
