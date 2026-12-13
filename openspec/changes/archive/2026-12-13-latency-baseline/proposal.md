# Proposal

## Why

Ten release gates cover coverage, mutation, tidy, fuzzing, traceability, vocabulary,
build, supply chain, header cost and layering. **None covers the platform's central promise:**
p99.9 latency and jitter. `benchmarks/recorder` collects throughput and a publish-path
percentile print, but there is no versioned artifact, no freshness rule, no nightly run and no
way to compare today's numbers with last week's. The tree therefore cannot answer "did this
change make the supervisor tick slower?" — the only question a realtime platform must answer
mechanically.

P3-40 in `TODO.md` already specifies the target design. This change implements its
**measurement half**: a pinned-host harness for the five declared scenarios, a versioned
artifact, a freshness/schema checker, a nightly self-hosted job and a release-bar row. It
deliberately does **not** add thresholds: a strict budget on a noisy host is a flake
generator (precedent P1-15: an environment strict-latency gate once fired on a ~130 ns
baseline shift), so the budget becomes its own change once a stable series exists.

## What Changes

- **New opt-in benchmark tree `benchmarks/latency/`** (`NEXIGEN_BUILD_LATENCY_BENCHMARKS`,
  default OFF) with a `nexigen-latency` executable that measures the five scenarios from
  P3-40 in-process:
  - `supervisor_tick` — one supervisor tick through `exec`;
  - `com_publish_receive` — publish→receive round trip (COM builds only);
  - `logging_emit_drain` — wait-free emit → consumer drain;
  - `recorder_capture_pwrite` — capture → segment write on a local file (the
    shipped `SessionWriter` segment write is `write(2)`; the row name follows
    P3-40);
  - `waitset_try_wait_drain` — wake via `try_wait` → drain.
- **Measurement method** (recorded in ADR 0038): `CLOCK_MONOTONIC_RAW`, CPU pinning through
  `sched_setaffinity` inside the harness (no external `taskset` dependency), warmup ≥ 25 % of
  the samples, `N ≥ 10 000` samples per repeat, `≥ 5` repeats per scenario, and per-repeat
  percentiles with the median of repeats as the reported value.
- **Artifact `quality/latency.tsv`** written by `scripts/run-latency.sh`:
  `# scenario	method	samples	p50_ns	p99_ns	p99_9_ns	max_ns	repeats	host	cpu	last_run`.
- **Checker `cmake/check_latency.py`**: schema, one row per declared scenario, freshness
  (≤ 7 days) and `--report` output; `--self-test` covers the rules.
- **Nightly job** in `.github/workflows/ci.yml`, schedule-only, on
  `[self-hosted, linux, nexigen-cgroup]`, uploading `quality/latency.tsv` as an artifact
  (never committed — same posture as `fuzz-status.tsv` and `mutation.tsv`).
- **Release bar row `latency`**: SKIP when the artifact is absent, PASS with the reported
  p99.9 per scenario otherwise; `--strict` requires it.
- **Records:** ADR 0038 (method, baseline numbers, why no budget yet),
  `docs/agents/quality-gates.md`, `CHANGELOG.md`, and the P3-40 checklist updated to show the
  measurement half done.

Non-goals: ratchet budgets, thresholds, the 15 %/2σ regression rule, the delay-injection test
and the observability metric `exec.supervisor.tick_jitter_us` — all of them belong to
`latency-budget`, which starts after the observation window.

## Capabilities

### New Capabilities

- `quality/latency`: the platform measures five named scenarios on a pinned host with a
  declared clock, warmup and sample count; the numbers live in a versioned, freshness-checked
  artifact that a nightly job produces; the artifact is report-only until a budget change says
  otherwise.

## Impact

- **Build:** one new opt-in benchmark target; default builds, installed artifacts and
  production headers are untouched.
- **CI:** one new schedule-only job on the self-hosted runner; no new job on pull requests.
- **Files:** `benchmarks/latency/**`, `cmake/check_latency.py`, `scripts/run-latency.sh`,
  `.github/workflows/ci.yml`, `cmake/release_bar.py`, `docs/adr/0038-*.md`,
  `docs/agents/quality-gates.md`, `CHANGELOG.md`, `TODO.md`, `openspec/specs/quality/latency/`.
- **Performance / latency / memory:** the harness is opt-in and runs outside production
  paths; it adds no runtime instrumentation and no counter.
- **APIs / package:** none.
