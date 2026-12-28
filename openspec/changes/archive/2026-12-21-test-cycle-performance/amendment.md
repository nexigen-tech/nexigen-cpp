# Amendment

Date: 2026-12-21
Status: Append-only correction record; historical implementation text unchanged.

## Post-archive fact correction

This change closed with `archived_changes` `346 → 347`. The follow-up change
`disambiguate-remaining-scenario-headings` archived after it and raised the
tree total to 348, so the archived-facts contract now expects:

archived_changes: 348

All other archived facts remain unchanged: modules 19, headers 620 (567 public
+ 53 detail), `source_cpp` 249, CLI tools 20, capabilities 198, requirements
1 525, scenarios 4 350, ADRs 67.

## Subsequent archive fact correction

The follow-up `quick-hygiene-closeout-wave2` then added the duplicate-heading
uniqueness scenario and archived, raising the tree totals to:

scenarios: 4351
archived_changes: 349

All other archived facts remain unchanged: modules 19, headers 620 (567 public
+ 53 detail), `source_cpp` 249, CLI tools 20, capabilities 198, requirements
1 525, ADRs 67.

## Subsequent archive fact correction

The follow-up `archive-amendment-closeout` then archived and raised the tree
total to 350 archived changes, so the archived-facts contract now expects:

archived_changes: 350

All other archived facts remain unchanged: modules 19, headers 620 (567 public
+ 53 detail), `source_cpp` 249, CLI tools 20, capabilities 198, requirements
1 525, scenarios 4 351, ADRs 67.

## Subsequent archive fact correction

The follow-up `scenario-traceability-wave3` added ADR 0069 and archived,
raising the tree totals to:

adrs: 68
archived_changes: 351

All other archived facts remain unchanged: modules 19, headers 620 (567 public
+ 53 detail), `source_cpp` 249, CLI tools 20, capabilities 198, requirements
1 525, scenarios 4 351.

## Subsequent archive fact correction

The follow-up `tidy-critical-burndown` archived and raised the tree total to 352 archived changes, so the archived-facts contract now expects:

archived_changes: 352

All other archived facts remain unchanged: modules 19, headers 620 (567 public + 53 detail), `source_cpp` 249, CLI tools 20, capabilities 198, requirements 1 525, scenarios 4 351, ADRs 68.

## Final archive fact correction

The successor archives through `mutation-wave1` raised the current tree facts. The archived-facts contract now expects:

scenarios: 4351
adrs: 69
archived_changes: 353

All other archived facts remain unchanged: modules 19, headers_total 620, headers_public 567, headers_detail 53, source_cpp 249, cli_tools 20, capabilities 198, requirements 1525.

## Successor archive correction (2026-12-21 enforce-archived-facts)

Date: 2026-12-21
Status: accepted

The successor archive `enforce-archived-facts` raised the current tree facts. Current values:

requirements: 1526
scenarios: 4356
adrs: 70
archived_changes: 354

## Successor archive correction (2026-12-21 scenario-traceability-wave4)

Date: 2026-12-21
Status: accepted

The successor archive `scenario-traceability-wave4` raised the current tree facts. Current values:

requirements: 1526
scenarios: 4356
adrs: 71
archived_changes: 355

## Final archive fact correction — logging-latency-gate-25ns

The successor archive `logging-latency-gate-25ns` raised the current tree facts. The archived-facts contract now expects:

requirements: 1526
scenarios: 4356
adrs: 72
archived_changes: 356

All other archived facts remain unchanged: modules 19, headers_total 620, headers_public 567, headers_detail 53, source_cpp 249, cli_tools 20, capabilities 198.

## Successor archive correction (2026-12-21 canview-default-timebase)

Date: 2026-12-21
Status: accepted

The successor archive `canview-default-timebase` raised the current tree facts. Current values:

adrs: 73
archived_changes: 357

## Successor archive correction (2026-12-21 shrink-module-namespace-exceptions)

Date: 2026-12-21
Status: accepted

The successor archive `shrink-module-namespace-exceptions` raised the current tree facts. Current values:

adrs: 74
archived_changes: 358

## Successor archive correction (2026-12-21 layering-review-rules-gate)

Date: 2026-12-21
Status: accepted

The successor archive `layering-review-rules-gate` raised the current tree facts. Current values:

requirements: 1527
scenarios: 4360
adrs: 75
archived_changes: 359

## Public-surface and definitions shrink correction (2026-12-21 public-surface-and-definitions-shrink)

Date: 2026-12-21
Status: accepted

The successor archive `public-surface-and-definitions-shrink` updated the current tree facts. Current values:

headers_total: 608
headers_public: 556
headers_detail: 52
requirements: 1527
scenarios: 4360
adrs: 76
archived_changes: 360

## Successor fact correction (2026-12-22 test-cycle-critical-path)

Date: 2026-12-22
Status: accepted

The change `test-cycle-critical-path` added ADR 0080 (test-cycle critical
path). Current values:

adrs: 77

## Successor fact correction (2026-12-22 test-cycle-critical-path archive)

Date: 2026-12-22
Status: accepted

The archive `2026-12-22-test-cycle-critical-path` updated the current tree facts.
Current values:

requirements: 1530
scenarios: 4368
adrs: 77
archived_changes: 361

## Successor fact correction (2026-12-22 compile-measurement-calibration ADR 0078)

Date: 2026-12-22
Status: accepted

The change `compile-measurement-calibration` added ADR 0078. Current values:

adrs: 78

## Successor fact correction (2026-12-22 compile-measurement-calibration archive)

Date: 2026-12-22
Status: accepted

The archive `2026-12-22-compile-measurement-calibration` updated the current tree facts.
Current values:

requirements: 1531
scenarios: 4371
adrs: 78
archived_changes: 362

## Successor fact correction (2026-12-22 compile-surface-wave6 ADR 0079)

Date: 2026-12-22
Status: accepted

The change `compile-surface-wave6` added ADR 0079. Current values:

adrs: 79

## Successor fact correction (2026-12-22 compile-surface-wave6 archive)

Date: 2026-12-22
Status: accepted

The archive `2026-12-22-compile-surface-wave6` updated the current tree facts.
Current values:

archived_changes: 363
- requirements: **1532**
- scenarios: **4374**
- adrs: **80**
- archived_changes: **364**

Close-out fact amendment (docs-truth-and-adr-index) lines above.

## Public-installable closeout fact correction (2026-12-22 public-installable-closeout)

Date: 2026-12-22
Status: accepted

The successor archive `public-installable-closeout` updated the current tree facts. Current values:

headers_total: 608
headers_public: 555
requirements: 1532
scenarios: 4374
adrs: 81
archived_changes: 364

## Public-installable closeout archive fact correction (2026-12-22 public-installable-closeout archive)

Date: 2026-12-22
Status: accepted

The archive `public-installable-closeout` updated the current tree facts. Current values:

headers_total: 608
headers_public: 555
requirements: 1532
scenarios: 4374
adrs: 81
archived_changes: 365

## Successor fact correction (2026-12-22 scenario-traceability-wave5)

Date: 2026-12-22
Status: accepted

The change `scenario-traceability-wave5` added ADR 0083. Current values:

adrs: 82

## Successor archive fact correction (2026-12-22 scenario-traceability-wave5 archive)

Date: 2026-12-22
Status: accepted

The archive `scenario-traceability-wave5` updated the current tree facts. Current values:

adrs: 82
archived_changes: 366

## Specifications and requirements closeout archive fact correction (2026-12-22 specs-and-requirements-closeout archive)

Date: 2026-12-22
Status: accepted

The archive `specs-and-requirements-closeout` updated the current tree facts. Current values:

headers_public: 555
headers_detail: 53
adrs: 83
archived_changes: 367

## Scenario traceability wave 6 fact correction (2026-12-22 scenario-traceability-wave6)

Date: 2026-12-22
Status: accepted

The successor archive `scenario-traceability-wave6` updated the current tree
facts. Current values:

modules: 19
headers_total: 608
headers_public: 555
headers_detail: 53
source_cpp: 249
cli_tools: 20
capabilities: 198
requirements: 1532
scenarios: 4374
adrs: 84
archived_changes: 367
archived_changes: 368

Predecessor closeout values:

adrs: 81
adrs: 82
adrs: 83
archived_changes: 365
archived_changes: 366
archived_changes: 367
archived_changes: 368
## Public-surface wave 2 current-facts correction (2026-12-22 public-surface-wave2)

Date: 2026-12-22
Status: accepted

Current tree facts after `public-surface-wave2` changes:

- headers_total: 603
- headers_public: 549
- headers_detail: 54
- requirements: 1532
- scenarios: 4374
- adrs: 85
- archived_changes: 368

## Public-surface wave 2 archive fact correction (2026-12-22 public-surface-wave2 archive)

Date: 2026-12-22
Status: accepted

The archive `public-surface-wave2` updated the current tree facts. Current values:

- headers_total: 603
- headers_public: 549
- headers_detail: 54
- requirements: 1532
- scenarios: 4374
- adrs: 85
- archived_changes: 369

## Scenario traceability soundness current-facts correction (2026-12-22 scenario-traceability-soundness)

Date: 2026-12-22
Status: accepted

The active change `scenario-traceability-soundness` added ADR 0087. Current values:

adrs: 86

## Scenario traceability soundness archive fact correction (2026-12-22 scenario-traceability-soundness archive)

Date: 2026-12-22
Status: accepted

The archive `2026-12-22-scenario-traceability-soundness` updated the current tree facts. Current values:

requirements: 1533
scenarios: 4381
adrs: 86
archived_changes: 370

## Split logging producer header archive fact correction (2026-12-22 split-logging-producer-header archive)

Date: 2026-12-22
Status: accepted

The archive `2026-12-22-split-logging-producer-header` added ADR 0088 and updated the current tree facts. Current values:

adrs: 87
archived_changes: 371

## Header-size-cost-budget archive fact amendment

Date: 2026-12-22
Status: accepted

The current tree now carries ADR 0089 (`header-size-cost-budget`). Current value:

adrs: 88

## Header-size-cost-budget closeout archive fact amendment

Date: 2026-12-22
Status: accepted

The archived expected facts remain historical; current tree values after the
`header-size-cost-budget` archive are:

requirements: 1534
scenarios: 4387
archived_changes: 372

## Zero-header-size-budget current-facts correction (ADR 0090)

Date: 2026-12-22
Status: accepted

The active `zero-header-size-budget` change added the installed
`tracing/detail/tracer_provider_impl.hpp` support header and ADR 0090. Current
tree facts recorded by this append-only `amendment.md` entry:

- modules: 19
- headers_total: 604
- headers_public: 549
- headers_detail: 55
- source_cpp: 249
- cli_tools: 20
- capabilities: 198
- requirements: 1534
- scenarios: 4387
- adrs: 89
- archived_changes: 372


## Zero-header-size-budget closeout archive fact amendment

Date: 2026-12-22
Status: accepted

The `2026-12-22-zero-header-size-budget` archive raised the current tree
archived-change count. Current value:

- archived_changes: 373

See this archive's append-only `amendment.md` record.

## Risk-based-traceability current-facts amendment (ADR 0091)

Date: 2026-12-22
Status: accepted

The active `risk-based-traceability` change added ADR 0091. Current value:

- adrs: 90

See this archive's append-only `amendment.md` record.

## Risk-based-traceability closeout archive fact amendment

Date: 2026-12-22
Status: accepted

The `2026-12-22-risk-based-traceability` archive merged the modified
`quality/definition-of-done` requirement and updated the current tree facts.
Current values recorded by this append-only `amendment.md` entry:

- modules: 19
- headers_total: 604
- headers_public: 549
- headers_detail: 55
- source_cpp: 249
- cli_tools: 20
- capabilities: 198
- requirements: 1534
- scenarios: 4394
- adrs: 90
- archived_changes: 374

## Suite-platform-orchestration architecture facts update

Date: 2026-12-22
Status: accepted

The current tree includes the suite-platform-orchestration change and records the actual architecture facts:

- headers_total: 608
- headers_public: 553
- headers_detail: 55
- source_cpp: 253
- requirements: 1534
- scenarios: 4394
- adrs: 90
- archived_changes: 374

## Suite-platform-orchestration architecture facts update

Date: 2026-12-22
Status: accepted

The current tree includes the suite-platform-orchestration change and records the actual architecture facts:

- headers_total: 608
- headers_public: 553
- headers_detail: 55
- source_cpp: 253
- requirements: 1534
- scenarios: 4394
- adrs: 91
- archived_changes: 374

## Suite-platform-orchestration archive fact amendment

Date: 2026-12-23
Status: accepted

The archived `suite-platform-orchestration` change updated the current repository facts. Current values recorded by this append-only `amendment.md` entry:

- headers_total: 608
- headers_public: 553
- headers_detail: 55
- source_cpp: 253
- requirements: 1563
- scenarios: 4491
- adrs: 91
- archived_changes: 375

## Unify-suite-settings-snapshot archive fact amendment

Date: 2026-12-23
Status: accepted

The archived `unify-suite-settings-snapshot` change updated the current repository facts. Current values recorded by this append-only `amendment.md` entry:

- headers_total: 608
- headers_public: 553
- headers_detail: 55
- source_cpp: 253
- requirements: 1564
- scenarios: 4503
- adrs: 91
- archived_changes: 376

## 2026-12-21-test-cycle-performance archive fact amendment

Date: 2026-12-23
Status: accepted

Current repository facts after later changes (append-only amendment for `2026-12-21-test-cycle-performance`):

- requirements: 1565
- scenarios: 4507
- adrs: 92
- archived_changes: 377


## 2026-12-21-test-cycle-performance archive fact amendment

Date: 2026-12-23
Status: accepted

Current repository facts after later changes (append-only amendment for `2026-12-21-test-cycle-performance`):

- adrs: 93
- archived_changes: 378

## Post-archive fact correction (2026-12-23 test-size-budget)

Date: 2026-12-23
Status: accepted

Current repository facts after the `test-size-budget` change (append-only correction):

adrs: 94

## Post-archive fact correction (2026-12-23 test-size-budget)

Date: 2026-12-23
Status: accepted

Current repository facts after the `test-size-budget` change (append-only correction):

requirements: 1566
scenarios: 4513
archived_changes: 379

## Post-archive fact correction (2026-12-23 split-test-suites-wave2)

Date: 2026-12-23
Status: accepted

Current repository facts after the `split-test-suites-wave2` change (append-only correction):

adrs: 95
archived_changes: 380

## Post-archive fact correction (2026-12-23 retire-legacy-sink-aliases)

Date: 2026-12-23
Status: accepted

Current repository facts after the `retire-legacy-sink-aliases` change (append-only correction):

adrs: 96
archived_changes: 381

## Platform daemon observability fact correction (2026-12-23)

Date: 2026-12-23
Status: accepted

Current repository facts after the platform-daemon-observability change:

- headers_total: 619
- headers_public: 563
- headers_detail: 56
- source_cpp: 263
- requirements: 1566
- scenarios: 4513
- adrs: 96
- archived_changes: 381

## 2026-12-24 run-scoped-platform-channels sync fact amendment

Date: 2026-12-24
Status: accepted

Current repository facts after `run-scoped-platform-channels` sync/archive:

- headers_total: 619
- headers_public: 563
- headers_detail: 56
- source_cpp: 263
- capabilities: 199
- requirements: 1581
- scenarios: 4595
- adrs: 96
- archived_changes: 382

## 2026-12-24 rootfg-daemon-runtime-placement sync fact amendment

Date: 2026-12-24
Status: accepted

Current repository facts after `rootfg-daemon-runtime-placement` sync/archive:

- headers_total: 619
- headers_public: 563
- headers_detail: 56
- source_cpp: 263
- capabilities: 200
- requirements: 1594
- scenarios: 4656
- adrs: 96
- archived_changes: 383

## 2026-12-24 fact refresh

- headers_total: 637
- headers_public: 581
- source_cpp: 272

## 2026-12-24 platform-status-snapshots sync fact amendment

Date: 2026-12-24
Status: accepted

Current repository facts after platform-status-snapshots sync/archive:

- capabilities: 206
- requirements: 1634
- scenarios: 4769
- archived_changes: 384

## Public-surface wave 3 current-facts correction (2026-12-24 public-surface-wave3)

Date: 2026-12-24
Status: accepted

Current repository facts after `public-surface-wave3`:

- modules: 19
- headers_total: 633
- headers_public: 575
- headers_detail: 58
- source_cpp: 272
- cli_tools: 20
- capabilities: 206
- requirements: 1634
- scenarios: 4769
- adrs: 97
- archived_changes: 384

## Public-surface wave 3 archive fact amendment (2026-12-24 public-surface-wave3 archive)

Date: 2026-12-24
Status: accepted

Current repository facts after `public-surface-wave3` archive:

- modules: 19
- headers_total: 633
- headers_public: 575
- headers_detail: 58
- source_cpp: 272
- cli_tools: 20
- capabilities: 206
- requirements: 1634
- scenarios: 4769
- adrs: 97
- archived_changes: 385

## Stale traceability floor gate archive fact correction

Date: 2026-12-24
Status: accepted

Current repository facts after the `stale-traceability-floor-gate` archive:

- adrs: 98
- archived_changes: 386

## Successor archive correction (2026-12-24 platform-daemon-observability)

Date: 2026-12-24
Status: accepted

Current repository facts after the `platform-daemon-observability` archive:

- capabilities: 210
- requirements: 1690
- scenarios: 4963
- archived_changes: 387

## Successor archive correction (2026-12-24 retire-prometheus-exposition)

Date: 2026-12-24
Status: accepted

Current repository facts after the `retire-prometheus-exposition` implementation:

- headers_total: 628
- source_cpp: 271
- requirements: 1684
- scenarios: 4948
- adrs: 99

## Successor archive correction (2026-12-24 retire-prometheus-exposition archive)

Date: 2026-12-24
Status: accepted

Current repository facts after the `retire-prometheus-exposition` archive:

- archived_changes: 388

## Successor archive correction (2026-12-24 metrics-observable-labels implementation)

Date: 2026-12-24
Status: accepted

Current repository facts after the `metrics-observable-labels` implementation:

- headers_total: 632
- headers_public: 579
- source_cpp: 272
- adrs: 100

## Successor archive correction (2026-12-24 metrics-observable-labels archive)

Date: 2026-12-24
Status: accepted

Current repository facts after the `metrics-observable-labels` archive:

- modules: 19
- headers_total: 632
- headers_public: 579
- headers_detail: 53
- source_cpp: 272
- cli_tools: 20
- capabilities: 212
- requirements: 1693
- scenarios: 4978
- adrs: 100
- archived_changes: 389

## Probe tool fact correction (2026-12-24 nexigen-probe)

Date: 2026-12-24
Status: accepted

The active successor change `nexigen-probe` adds the opt-in `tools/nexigen-probe` tool directory. Current `cli_tools` value:

cli_tools: 21


## Post-nexigen-probe archive fact correction (2026-12-25)

Date: 2026-12-25
Status: accepted

Repository facts after archiving `nexigen-probe`:

- capabilities: 215
- requirements: 1732
- scenarios: 5092
- archived_changes: 390

## Successor archive correction (2026-12-25 privileged-tools-contract)

Date: 2026-12-25
Status: accepted

Repository facts after archiving `privileged-tools-contract`:

- modules: 19
- headers_total: 632
- headers_public: 579
- headers_detail: 53
- source_cpp: 272
- cli_tools: 21
- capabilities: 216
- requirements: 1733
- scenarios: 5100
- adrs: 101
- archived_changes: 391

## 2026-12-25 nexigen-metrics-bridge fact refresh

Date: 2026-12-25
Status: accepted

Current repository facts after the `nexigen-metrics-bridge` archive:

- modules: 19
- headers_total: 633
- headers_public: 580
- headers_detail: 53
- source_cpp: 273
- cli_tools: 22
- capabilities: 217
- requirements: 1754
- scenarios: 5164
- adrs: 102
- archived_changes: 392

## 2026-12-25 platform-contracts-compatibility ADR fact refresh

Date: 2026-12-25
Status: accepted

The active `platform-contracts-compatibility` change added ADR 0104. Current value:

- adrs: 103

## 2026-12-25 platform-contracts-compatibility archive fact refresh

Date: 2026-12-25
Status: accepted

Current repository facts after the `platform-contracts-compatibility` archive:

- modules: 19
- headers_total: 633
- headers_public: 580
- headers_detail: 53
- source_cpp: 273
- cli_tools: 22
- capabilities: 218
- requirements: 1755
- scenarios: 5171
- adrs: 103
- archived_changes: 393

## 2026-12-25 logging-file-retention-placement archive fact refresh

Date: 2026-12-25
Status: accepted

Current repository facts after the `logging-file-retention-placement` archive:

- modules: 19
- headers_total: 633
- headers_public: 580
- headers_detail: 53
- source_cpp: 273
- cli_tools: 22
- capabilities: 218
- requirements: 1758
- scenarios: 5189
- adrs: 103
- archived_changes: 394

## 2026-12-25 host-metric-catalog-contract archive fact refresh

Date: 2026-12-25
Status: accepted

Current repository facts after the `host-metric-catalog-contract` archive:

- modules: 19
- headers_total: 633
- headers_public: 580
- headers_detail: 53
- source_cpp: 273
- cli_tools: 22
- capabilities: 219
- requirements: 1759
- scenarios: 5196
- adrs: 104
- archived_changes: 395


## 2026-12-25 nexigen-observe archive fact refresh

Date: 2026-12-26
Status: accepted

Current repository facts after the `nexigen-observe` change:

- modules: 19
- headers_total: 633
- headers_public: 580
- headers_detail: 53
- source_cpp: 273
- cli_tools: 23
- capabilities: 224
- requirements: 1813
- scenarios: 5422
- adrs: 104
- archived_changes: 396

## 2026-12-26 host-facts-layer archive fact refresh

Current repository facts after the `host-facts-layer` archive:

- headers_total: 633
- headers_public: 580
- source_cpp: 273
- cli_tools: 23
- capabilities: 225
- requirements: 1818
- scenarios: 5446
- adrs: 105
- archived_changes: 397

## Successor archive correction (2026-12-26 json-schema-contracts)

Date: 2026-12-26
Status: Accepted append-only correction record.

The successor archive `json-schema-contracts` raised the current tree facts. Current values:

- headers_total: 633
- headers_public: 580
- source_cpp: 273
- cli_tools: 23
- capabilities: 226
- requirements: 1823
- scenarios: 5469
- adrs: 106
- archived_changes: 398

## 2026-12-26 coverage-debt-wave5 archive fact refresh

Date: 2026-12-26
Status: accepted

Current repository facts after the `coverage-debt-wave5` change (append-only correction; see amendment.md):

- modules: 19
- headers_total: 633
- headers_public: 580
- headers_detail: 53
- source_cpp: 274
- cli_tools: 23
- capabilities: 226
- requirements: 1823
- scenarios: 5469
- adrs: 107
- archived_changes: 399

## 2026-12-26 json-schema-conformance archive fact refresh

Date: 2026-12-26
Status: accepted

Current repository facts after the `json-schema-conformance` change (append-only correction; see amendment.md):

- modules: 19
- headers_total: 633
- headers_public: 580
- headers_detail: 53
- source_cpp: 274
- cli_tools: 23
- capabilities: 227
- requirements: 1828
- scenarios: 5493
- adrs: 108
- archived_changes: 400
## Successor archive fact correction (2026-12-26 json-schema-production-validation)

Date: 2026-12-26
Status: accepted

Append-only fact correction for `2026-12-21-test-cycle-performance` after the `json-schema-production-validation` archive. Current repository facts:

- headers_total: 633
- headers_public: 580
- source_cpp: 274
- cli_tools: 23
- capabilities: 228
- requirements: 1833
- scenarios: 5517
- adrs: 109
- archived_changes: 401

## 2026-12-26 json-schema-enforcement archive fact refresh

Date: 2026-12-26
Status: accepted

Current repository facts after the `json-schema-enforcement` archive (append-only correction; see amendment.md):

- capabilities: 229
- requirements: 1838
- scenarios: 5540
- adrs: 110
- archived_changes: 402

## 2026-12-26 logging-config-encapsulation archive fact refresh

Date: 2026-12-26
Status: accepted

Current repository facts after the `logging-config-encapsulation` archive (append-only correction; see amendment.md):

- modules: 19
- headers_total: 630
- headers_public: 577
- headers_detail: 53
- source_cpp: 274
- cli_tools: 23
- capabilities: 230
- requirements: 1843
- scenarios: 5562
- adrs: 111
- archived_changes: 403

## 2026-12-26 validated-logger-config archive fact refresh

Date: 2026-12-26
Status: accepted

Current repository facts after the `validated-logger-config` change (append-only correction; see amendment.md):

- modules: 19
- headers_total: 630
- headers_public: 577
- headers_detail: 53
- source_cpp: 274
- cli_tools: 23
- capabilities: 231
- requirements: 1848
- scenarios: 5584
- adrs: 112
- archived_changes: 404

## 2026-12-26 config-api-guardrail archive fact refresh

Date: 2026-12-26
Status: accepted

Current repository facts after the `config-api-guardrail` change (append-only correction; see amendment.md):

- modules: 19
- headers_total: 630
- headers_public: 577
- headers_detail: 53
- source_cpp: 274
- cli_tools: 23
- capabilities: 232
- requirements: 1852
- scenarios: 5600
- adrs: 113
- archived_changes: 405

## 2026-12-27 metrics-config-validation archive fact refresh

Date: 2026-12-27
Status: accepted

Current repository facts after the `metrics-config-validation` archive (append-only correction; see amendment.md):

- modules: 19
- headers_total: 630
- headers_public: 577
- headers_detail: 53
- source_cpp: 274
- cli_tools: 23
- capabilities: 233
- requirements: 1857
- scenarios: 5620
- adrs: 114
- archived_changes: 406

## 2026-12-27 tracing-config-validation archive fact refresh

Date: 2026-12-27
Status: accepted

Current repository facts after the `tracing-config-validation` archive (append-only correction; see amendment.md):

- modules: 19
- headers_total: 630
- headers_public: 577
- headers_detail: 53
- source_cpp: 274
- cli_tools: 23
- capabilities: 234
- requirements: 1862
- scenarios: 5640
- adrs: 115
- archived_changes: 407

## 2026-12-27 chrono-config-validation archive fact refresh

Date: 2026-12-27
Status: accepted

Current repository facts after the `chrono-config-validation` archive (append-only correction; see amendment.md):

- modules: 19
- headers_total: 630
- headers_public: 577
- headers_detail: 53
- source_cpp: 274
- cli_tools: 23
- capabilities: 235
- requirements: 1867
- scenarios: 5660
- adrs: 116
- archived_changes: 408

## 2026-12-27 com-spool-config-validation archive fact refresh

Date: 2026-12-27
Status: accepted

Current repository facts after the `com-spool-config-validation` archive (append-only correction; see amendment.md):

- modules: 19
- headers_total: 630
- headers_public: 577
- headers_detail: 53
- source_cpp: 274
- cli_tools: 23
- capabilities: 236
- requirements: 1871
- scenarios: 5676
- adrs: 117
- archived_changes: 409

## 2026-12-27 app-settings-validation archive fact refresh

Date: 2026-12-27
Status: accepted

Current repository facts after the `app-settings-validation` archive (append-only correction; see amendment.md):

- modules: 19
- headers_total: 630
- headers_public: 577
- headers_detail: 53
- source_cpp: 274
- cli_tools: 23
- capabilities: 237
- requirements: 1876
- scenarios: 5696
- adrs: 118
- archived_changes: 410

## 2026-12-27 retire-raw-config-api archive fact refresh

Date: 2026-12-27
Status: accepted

Current repository facts after `retire-raw-config-api` (append-only correction;
see amendment.md):

- modules: 19
- headers_total: 630
- headers_public: 577
- headers_detail: 53
- source_cpp: 274
- cli_tools: 23
- capabilities: 238
- requirements: 1881
- scenarios: 5716
- adrs: 119
- archived_changes: 411

## 2026-12-27 encapsulate-loader-policy-configs archive fact refresh

Date: 2026-12-27
Status: accepted

Append-only fact correction after the `encapsulate-loader-policy-configs`
archive (see amendment.md). Current repository facts:

- modules: 19
- headers_total: 630
- headers_public: 577
- headers_detail: 53
- source_cpp: 274
- cli_tools: 23
- capabilities: 239
- requirements: 1886
- scenarios: 5736
- adrs: 120
- archived_changes: 412

## 2026-12-27 compress-public-surface archive fact refresh
Date: 2026-12-27
Status: accepted

Current repository facts after the `compress-public-surface` archive
(ADR 0122; append-only correction; see amendment.md):
- modules: 19
- headers_total: 553
- headers_public: 500
- headers_detail: 53
- source_cpp: 274
- cli_tools: 23
- capabilities: 240
- requirements: 1891
- scenarios: 5756
- adrs: 121
- archived_changes: 413

## 2026-12-27 consolidate-json-schema-runtime archive fact refresh

Date: 2026-12-27
Status: accepted

Current repository facts after the `consolidate-json-schema-runtime` archive
(append-only correction; see amendment.md):

- modules: 19
- headers_total: 553
- headers_public: 500
- headers_detail: 53
- source_cpp: 275
- cli_tools: 23
- capabilities: 241
- requirements: 1896
- scenarios: 5776
- adrs: 122
- archived_changes: 414

## 2026-12-27 split-test-suites-wave3 archive fact refresh

Date: 2026-12-27
Status: accepted

Current repository facts after the `split-test-suites-wave3` archive
(append-only correction; see amendment.md):

- modules: 19
- headers_total: 553
- headers_public: 500
- headers_detail: 53
- source_cpp: 275
- cli_tools: 23
- capabilities: 242
- requirements: 1901
- scenarios: 5796
- adrs: 123
- archived_changes: 415

## 2026-12-28 sync-stale-docs archive fact refresh

Date: 2026-12-28
Status: accepted

Current repository facts after the `sync-stale-docs` change (append-only correction; see amendment.md):

- modules: 19
- headers_total: 553
- headers_public: 500
- headers_detail: 53
- source_cpp: 275
- cli_tools: 23
- capabilities: 243
- requirements: 1906
- scenarios: 5816
- adrs: 124
- archived_changes: 416

## Successor archive correction (2026-12-28 compile-generated-schema-data)

Date: 2026-12-28
Status: accepted

The successor archive `compile-generated-schema-data` raised the current tree facts. Current values:

- modules: 19
- headers_total: 553
- headers_public: 500
- headers_detail: 53
- source_cpp: 283
- cli_tools: 23
- capabilities: 244
- requirements: 1911
- scenarios: 5836
- adrs: 125
- archived_changes: 417
