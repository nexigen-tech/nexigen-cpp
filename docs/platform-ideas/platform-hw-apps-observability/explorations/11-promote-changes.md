# Заход 11 — Promote prerequisite changes и `nexigen-observe`

**Status:** `done`
**Дата:** 2026-12-23

**Цель захода:** превратить решения захода 10 в полный набор OpenSpec changes
(proposal/specs/design/tasks), включая prerequisite changes, не реализуя код.

## Созданные / связанные changes

1. [`platform-daemon-observability`](../../../../openspec/changes/platform-daemon-observability/proposal.md) —
   существующий change захода 09 (платформенная телеметрия, spool/replay,
   `RecorderStatus`, `exec`/`chronod`/`sm`/`phmd` observability).
2. [`run-scoped-platform-channels`](../../../../openspec/changes/archive/2026-12-24-run-scoped-platform-channels/proposal.md) —
   prerequisite (archived 2026-12-24): обязательный безопасный
   `SuiteManifest.run_id`, единый `com::RunScope`, все suite
   control-plane/observability/status/telemetry каналы
   `Nexigen/<run_id>/...`, удаление global fallback в suite mode
   (standalone explicit/unscoped names сохранены).
3. [`platform-status-snapshots`](../../../../openspec/changes/platform-status-snapshots/proposal.md) —
   prerequisite: `SuiteStatusSnapshot`/`EM/Status`, `ApplicationPhase`/
   `ApplicationLifecycleEvent`, `PhmStatusSnapshot`/`PHM/Status` с
   checkpoint-freshness и PHM health listeners, `SmStatusSnapshot`/`SM/Status`
   вместо per-group Fields, `recorder::SessionTail`, accounting cgroups для всех
   suite-приложений.
4. [`rootfg-daemon-runtime-placement`](../../../../openspec/changes/archive/2026-12-24-rootfg-daemon-runtime-placement/proposal.md) —
   prerequisite (archived 2026-12-24): единый `ThreadSpec`-контракт
   `main_thread`/`bg_thread`/`lock_memory` для `chronod`/`recd`/`sm`/`phmd`,
   defaults/legacy overrides, `NEXIGEN_BACKGROUND_CPUS`, проверка
   `ThreadApplyReport`, `mlockall`, resource envelope и reference-конфигурация.
5. [`nexigen-probe`](../../../../openspec/changes/nexigen-probe/proposal.md) —
   опциональный привилегированный L2 probe: PMU/`perf_event_open`, resctrl,
   eBPF per-cgroup accounting, NVMe SMART/admin, GPU, локальный
   authenticated/query-only protocol к observer, offline snapshots; фиксирует
   `tools/probe-protocol`/`nexigen_probe_protocol` до observer.
6. [`nexigen-observe`](../../../../openspec/changes/nexigen-observe/proposal.md) —
   read-only консоль: live-модель/ring/history, host/HW L1, потребляет
   `nexigen_probe_protocol` как client для L2, версионированный HTTP/SSE API,
   English embedded Web UI, auth/TLS, offline/`--snapshot-json`.

## Что зафиксировано в артефактах

- Все новые/изменённые capabilities имеют testable WHEN/THEN scenarios;
  новые enum/struct/class получили требования на `to_string()`,
  `std::formatter` и non-throwing `nlohmann::json`; design фиксирует
  `alignas(64)`/размеры/`std::memory_order` для concurrent-структур; tasks
  включают проверки Debug/Release/TSan/ASan, Doxygen и Mermaid-обновления.
- Решены открытые детали захода 10:
  - PHM health service: опциональное поле `health_service` у supervised process,
    default `<service_name>/health` (изменение `phm/manifest` в
    `platform-status-snapshots`);
  - claim gating остаётся явным opt-in по `expected_uid` + application claim
    settings, без нового default;
  - `HealthState::Error`/`Critical` не меняют supervision/recovery/watchdog
    policy (только отображение/логирование);
  - layouts новых POD-снимков/`NEXIGEN_BACKGROUND_CPUS` формат и run-scoped
    accounting hierarchy закреплены в design changes.
- Границы между changes: `platform-daemon-observability` остаётся change захода
  09; при координации в его specs/design/tasks убраны устаревшие unscoped
  fallback и глобальные имена каналов, добавлен compatibility follow-up на новые
  prerequisite changes. `run-scoped-platform-channels` владеет именами каналов,
  включая переход `app/supervision` на `Nexigen/<run_id>/SM/Status`;
  `platform-status-snapshots` владеет payload-контрактом `SmStatusSnapshot` и
  accounting cgroups; `rootfg-daemon-runtime-placement` —
  размещением/лимитами демонов; `nexigen-observe`/`nexigen-probe` — консолью/L2.
  Дубли `MODIFIED`-блоков между активными changes устранены (в частности,
  `sm/ipc` и `phm/identity`).

## Проверка

`openspec validate <change> --strict --json` проходит для всех шести changes
(включая существующий `platform-daemon-observability`); общий
`openspec validate --all --strict` — без ошибок (204/204). Код и существующие
specs в `openspec/specs/` не изменялись.

## Следующий шаг

Ревью и последовательный apply prerequisite changes
(`run-scoped-platform-channels`, `platform-status-snapshots`,
`rootfg-daemon-runtime-placement`), затем `nexigen-probe` (фиксирует
`tools/probe-protocol`/`nexigen_probe_protocol` и серверную часть), затем
`nexigen-observe`, который потребляет `nexigen_probe_protocol` как client.
Оставшиеся широкие вопросы (корреляция уровней, L3 Phase 2, глобальная
матрица COM-free) — на следующие заходы идеи.
