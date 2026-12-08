# Tasks

## 1. Mutation runtime budget (8.2)

- [x] 1.1 Run Mull over the three critical modules and record the wall-clock time. Build the mutation tree (`cmake -S . -B build/mutation -G Ninja -DCMAKE_BUILD_TYPE=Debug -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_C_FLAGS="-fpass-plugin=/usr/lib/mull-ir-frontend-18 -grecord-command-line" -DCMAKE_CXX_FLAGS="-fpass-plugin=/usr/lib/mull-ir-frontend-18 -grecord-command-line" -DNEXIGEN_ENABLE_COM=ON -DNEXIGEN_BUILD_TESTS=ON -DNEXIGEN_BUILD_TOOLS=OFF -DNEXIGEN_BUILD_EXAMPLES=OFF`, build `nexigen_core_tests nexigen_chrono_tests nexigen_com_tests`, then `scripts/run-mutation.sh build/mutation`). Verify the run completes and writes `quality/mutation.tsv` with a row per module.
- [x] 1.2 Compare the measured total runtime against the 120-minute nightly budget. Verify it fits; if it exceeds the budget, trim the mutant set (Mull exclude options) or split the job by module and re-measure.

## 2. Aggregate-gate local/CI parity (13.2)

- [x] 2.1 Run the aggregate gate locally (`python3 cmake/release_bar.py --skip-heavy`) and capture `quality/release-bar.tsv`. Verify the report lists every gate with a `PASS`/`FAIL`/`SKIP` verdict.
- [x] 2.2 Compare the local verdicts with the CI `Release bar (aggregate)` job's artifact on the same revision. Verify every gate's verdict matches; investigate and fix the source of any divergence (missing tool, dependency version, environment difference).

## 3. Close out quality-9-5

- [x] 3.1 Mark `quality-9-5` tasks 8.2 and 13.2 complete in its `tasks.md` after both verifications pass. Verify `openspec list` shows `quality-9-5` at 65/67 with only 5.2 and 8.3 open.
