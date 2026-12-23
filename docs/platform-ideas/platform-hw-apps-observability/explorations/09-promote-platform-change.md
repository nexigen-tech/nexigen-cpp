# Заход 09 — Promote платформенной части

**Status:** `done`
**Дата:** 2026-12-23

**Цель захода:** превратить решения заходов 01–08 по платформенным
компонентам в OpenSpec change, не реализуя код.

## Контекст и вход

- `docs/platform-ideas/platform-hw-apps-observability/{README.md,reasoning.md}`
  и `explorations/01-…08-*.md`;
- `openspec list --json` (активных change нет), `openspec/config.yaml`,
  релевантные спеки `exec/*`, `recorder/telemetry-capture`, `logging/*`,
  `metrics/iceoryx2-metric-sink`, `chrono/time-base`, `sm/*`, `phm/*`,
  `packaging`;
- штатный `openspec new change platform-daemon-observability` и
  `openspec instructions ... --json`.

## Что сделано

- Создан change `openspec/changes/platform-daemon-observability/`:
  - `proposal.md` — границы платформенной части, новые/изменяемые
    capability, impact (включая perf/memory/COM-only и breaking changes);
  - `design.md` — D1–D8: suite identity/profile/recd.json, общий
    `com::TelemetrySpool` (формат файла, shards/атомики, mode machine,
    replay), `recd` self-log/`RecorderStatus`/dedup/events/late time base,
    `exec` replay/live mirror/metrics, `chronod`, `sm`, `phmd`, layering/тесты;
  - `specs/` — 4 новых capability (`com/telemetry-spool`, `exec/telemetry`,
    `chrono/chronod-observability`, `phm/observability`) и 13 изменяемых
    (`exec/app-suite`, `exec/root-function-group`, `exec/state-client`,
    `exec/logging`, `logging/iceoryx2-logger`, `metrics/iceoryx2-metric-sink`,
    `logging/composite-logger`, `recorder/telemetry-capture`, `sm/telemetry`,
    `sm/manifest`, `phm/identity`, `phm/manifest`, `packaging`);
  - `tasks.md` — 8 групп задач от общего spool до документации/quality gates.
- Проверка: `openspec validate platform-daemon-observability --strict --json`
  — `valid: true`, `issues: []`; planning artifacts `done`.

## Зафиксированные уточнения при Promote

- `SuiteManifest.recorder.events` default — `true` (по решению захода 04;
  ранний draft захода 03 с `false` исправлен).
- Канонический `SecurityEvent` event code —
  `security_event_code = 0x50484D01U`, схема —
  `nexigen.phm.SecurityEvent`/`nexigen.pod.v1`.
- Общий spool живёт в `com` (rank 2), формат записи 64 B header + payload,
  4 producer shard × 32 slots × 4608 B, replay chunk ≤64 записей.
- Инфраструктурные executable-цели вынесены в отдельную delta `packaging`
  (COM-only); глобальная COM-free матрица остаётся отдельным решением.

## Открытые вопросы

Вынесены из change и остаются в идее: модель корреляции между уровнями
(`run_id`/`instance_id`/`trace_id`/`span_id`/device), границы
HW-наблюдаемости и владельцы сводных сигналов.

## Следующий шаг

Ревью change; при согласии — `/opsx-apply` для `platform-daemon-observability`.
