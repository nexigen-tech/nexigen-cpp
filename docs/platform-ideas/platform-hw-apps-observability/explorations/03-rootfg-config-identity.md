# Заход 03 — RootFG configuration and identity

**Status:** `done`
**Дата:** 2026-12-23

**Цель захода:** определить контракт конфигурации и идентичности
RootFG-демонов: как `nexigen-exec` передаёт им `app_id`, telemetry-настройки,
как генерируется конфигурация `recd`, и как устроен fail-open `chronod` при
недоступном recorder'е.

## Контекст и вход

- `docs/platform-ideas/platform-hw-apps-observability/README.md`,
  `reasoning.md`, `explorations/01-scope-and-gaps.md`,
  `explorations/02-platform-daemons.md`.
- `openspec list --json`: активных change нет.
- Решения захода 02 приняты как вход: COM-only инфраструктура, порядок
  `exec --launch--> recd -> chronod -> sm -> phmd -> apps[]`, поздняя привязка
  time base в `recd`, телеметрия `exec` «файл + дублирование в `recd`»,
  `nexigen-hub` исключён из рассмотрения.
- Проверялись:
  - `include/nexigen/exec/suite/suite_manifest.hpp`,
    `include/nexigen/exec/instance/app_spec.hpp`,
    `include/nexigen/exec/control/start_options.hpp`;
  - `src/exec/suite/suite_launch_plan.cpp`,
    `src/exec/suite/suite_manifest_validation.cpp`,
    `src/exec/control/execution_manager.cpp`,
    `src/exec/control/execution_manager_launch.cpp`,
    `src/exec/control/execution_manager_logging.cpp`,
    `src/exec/control/execution_manager_metric_sink_com.cpp`,
    `tools/nexigen-exec/main.cpp`;
  - `tools/nexigen-{recd,chronod,sm,phmd}/main.cpp`,
    `include/nexigen/recorder/recorder_daemon_config.hpp`,
    `src/recorder/recorder_daemon_config_json.cpp`,
    `include/nexigen/chrono/time_base_daemon_config.hpp`,
    `include/nexigen/sm/sm_manifest.hpp`,
    `include/nexigen/phm/phm_manifest.hpp`;
  - `include/nexigen/app/app_settings_paths.hpp`,
    `include/nexigen/app/command_line_options.hpp`,
    `include/nexigen/{logging,metrics,tracing}/settings/*.hpp`,
    `docs/exec-manifest.md`, `docs/exec-suite.md`,
    `openspec/specs/exec/{app-suite,root-function-group,process-supervision}/spec.md`,
    `openspec/specs/recorder/telemetry-capture/spec.md`,
    `openspec/specs/chrono/time-base/spec.md`,
    `docs/adr/0004-app-id-identity.md`.

## Что проверено

- **RootFG сейчас не получает app-снимок и identity-флаги.**
  `resolve_suite_launch` резолвит `app_id` для всех (`spec.app_id` или
  `spec.app`), но `plan.options.app_id` заполняет только для не-RootFG;
  `settings_snapshot_dir` выставляется только не-RootFG.
  `prepare_start_layout` для RootFG не вызывает `write_suite_settings`/
  `generate_settings`. `ExecutionManager::start` для RootFG не вызывает
  `build_argv` (`--app-name`, `--app-id`, `--settings`).
- **Env RootFG.** `apply_child_environment` выставляет всем детям
  `NEXIGEN_RUN_ID`, `NEXIGEN_EXEC_DIR`, `NEXIGEN_APP_NAME`,
  `NEXIGEN_INSTANCE_ID`, `NEXIGEN_INSTANCE_DIR`; `app_id` в env не передаётся.
- **App-снимок настроек.** Для не-RootFG `write_suite_settings` загружает
  `settings_path` (`logging.json`, `metrics.json`, `tracing.json`,
  `chrono.json`, `supervision.json`) без env EM и с проверкой
  `settings_digests`, применяет manifest-поля (`log_level`,
  `time_base.segment`, `function_group`, `background_cpus`, пути file-sink) и
  пишет шесть файлов в `<instance_dir>/settings/`; argv получает
  `--settings <dir> --app-id <id> --app-name <name>`.
- **Собственные конфиги демонов.** `chronod --settings <path>` — это
  `TimeBaseDaemonConfig`; `sm --config <path>` — `SmManifest`;
  `phmd --manifest <path>` — `PhmManifest`; `recd` — CLI-only парсер
  (`--session-root`, `--run-id`, `--service-*`, `--logs/--metrics/--traces/
  --events/--video`, `--max-bytes`, `--retention-bytes`, `--app-name`).
  `RecorderDaemonConfig` уже имеет полный `to_json`/`from_json`
  (`src/recorder/recorder_daemon_config_json.cpp`), но `--config` в
  `tools/nexigen-recd/main.cpp` не поддерживается.
- **`exec`.** Загружает `<settings_path>/logging.json` для
  `execution_manager.jsonl`; имя EM — `execution_manager_name` (default
  `nexigen-exec`), метрики публикует с жёстким `app_id = "EXEC"`; EM не входит
  в `apps[]`, поэтому проверка уникальности приложений его не учитывает.
- **`time_base`.** `SuiteManifest` содержит `time_base.process`/`segment`;
  сегмент по умолчанию `/nexigen-timebase-<suite_id>`; EM пишет его в
  `chrono.json` приложений, но в примере `chronod` получает
  `--segment` вручную в `startup_configs[].args` (дублирование).
- **ADR 0004.** `app_id` — 16-байтовый код; для обычных приложений передаётся
  через argv `--app-id`; `NEXIGEN_APP_ID` намеренно не вводится; передача
  `app_id` через settings-файлы отклонена (settings пользовательские, identity
  — рантайм-данные; один авторитетный канал).
- **Спеки RootFG.** `exec/app-suite` требует, чтобы RootFG-процессы получали
  только явные `args`/`env` и `NEXIGEN_*`, без автоматических
  `--settings`/`--app-id`/`--app-name` и app-снимка; `exec/root-function-group`
  описывает старую цепочку `chronod -> recd -> sm/phmd` и требует готовности
  всех RootFG-процессов для `RootFG:Startup`.
- **Расхождение формулировок.** `exec/process-supervision` говорит, что
  `app-name`/`app-id` передаются argv, а `NEXIGEN_APP_NAME`/`NEXIGEN_APP_ID`
  отсутствуют в env; фактически код выставляет `NEXIGEN_APP_NAME` всем детям.

## Найденные факты и разрывы

1. `app_id` из `suite.json` (`CHRN`/`RECD`/`SM01`/`PHMD`) не доходит до
   RootFG-демонов; в кадрах пришлось бы использовать жёсткие теги.
2. RootFG-демоны не имеют общего telemetry-профиля; у каждого свой конфиг,
   а `recd` — только CLI-аргументы, которые дублируют `run_id`/`session_root`
   в каждом `startup_configs[].args`.
3. `chronod` получает `--segment` вручную, хотя EM уже резолвит
   `time_base.segment` из манифеста.
4. `exec` не имеет настраиваемого `app_id` (жёсткий `EXEC`) и не участвует в
   проверке уникальности по suite.
5. При недоступном `recd` жёсткая RootFG-зависимость и обязательная готовность
   всех RootFG-процессов блокируют time base и suite; fail-open требует
   ослабить готовность `recd`.
6. Реплей ранних записей `exec` потребует преобразования JSONL-строк
   `FileLogger` в формат записей `recd` и границы replay→live без дублей.

## Рассмотренные варианты

### A. Идентичность RootFG-демонов

- **A1 — argv `--app-id` для RootFG (выбран):** EM резолвит `app_id` и
  передаёт его всем RootFG-демонам; соответствует ADR 0004, один авторитетный
  канал, переиспользует валидацию уникальности. Требует обновления
  `exec/app-suite` и strict-CLI парсеров/тестов демонов.
- **A2 — `NEXIGEN_APP_ID` в env:** противоречит ADR 0004 и
  process-supervision; второй канал рядом с argv.
- **A3 — compile-time теги демонов:** второй источник правды рядом с
  `suite.json`, ломает смену `app_id`/несколько экземпляров; допустим только
  как standalone fallback.
- **A4 — `app_id` в генерируемом профиле/settings:** ADR 0004 отдельно
  отклонял передачу identity через settings.

### B. Telemetry-настройки RootFG

- **B1/B3 в форме B1 (выбран):** переиспользовать существующие
  `logging.json`/`metrics.json`/`tracing.json` и их env-изолированные
  загрузчики; EM создаёт **один общий suite-level telemetry-профиль** (каталог)
  и передаёт RootFG-демонам новый общий флаг `--telemetry-settings <path>`;
  статические domain-конфиги остаются отдельными (`chronod --settings`,
  `sm --config`, `phmd --manifest`, `recd --config`).
- **B2 — секция `telemetry` в каждом daemon-конфиге:** не нужны новые флаги,
  но дублирование sink-настроек в четырёх схемах и риск расхождения.
- **B3 в отдельном формате `platform-telemetry.json`:** новый формат и
  дублирование существующих схем.
- **B4 — только узкие env-overrides:** недостаточно для структурных
  sink-настроек.

### C. Конфигурация `recd`

- **C1 (выбран):** секция `recorder` в `SuiteManifest` по аналогии с
  `time_base`; `recorder.process` обязателен и должен указывать на app в
  `RootFG`; EM резолвит `run_id`/сервисы/сессию и генерирует
  `<instance_dir>/settings/recd.json` из `RecorderDaemonConfig`; `recd`
  получает `--config <path>` (новый загрузчик, precedence «config → CLI
  overrides»).
- **C2 — операторский `settings_path/recorder.json` + EM-подстановки:**
  возможно как источник defaults, но process/session/retention — suite-run
  policy, валидировать в манифесте.
- **C3 — CLI-аргументы в `startup_configs[].args`:** дублирование и
  расхождение с EM.

### Fail-open `chronod` при недоступном `recd`

- **Вариант 1 — hard-fail:** `recd`/sink обязательны; проблема recorder'а
  блокирует time base и suite; противоречит observability fail-open.
- **Вариант 2 — деградация без буфера:** `chronod` работает без телеметрии,
  пишет диагностику; гэпы за окно недоступности.
- **Вариант 3 — локальный ограниченный spool + replay:** сохраняет
  телеметрию за окно недоступности/рестарта `recd` с ограниченными потерями;
  сложнее (формат/лимиты/граница replay→live/дедупликация).
- **Вариант 4 — `recd` опционален для готовности RootFG + fail-open (2/3):**
  позволяет suite стартовать без `recd`; требует изменить семантику
  RootFG-готовности/зависимостей.

## Зафиксированные решения

1. **A1 — `--app-id` всем RootFG-демонам.** EM резолвит `app_id` из
   `suite.json` (`app_id` или `app`) с обычной проверкой валидности и
   уникальности и передаёт `--app-id <id>` всем RootFG-процессам
   (`chronod`, `recd`, `sm`, `phmd`). Канал — argv по ADR 0004; env/settings
   для `app_id` не вводятся. Спека `exec/app-suite` про RootFG и strict-CLI
   парсеры/тесты обновляются; расхождение про `NEXIGEN_APP_NAME` в
   process-supervision приводится в порядок.
2. **`exec_manager`.** В `SuiteManifest` добавляется поле `exec_manager`
   (default `exec_manager`) — `app_id` самого `nexigen-exec`; оно резолвится
   и участвует в проверке уникальности по suite вместе с `app_id` приложений
   (коллизия отклоняется).
3. **B1 — общий suite-level telemetry-профиль.** EM генерирует один общий
   каталог с telemetry-профилем из `logging.json`/`metrics.json`/
   `tracing.json` (env-изолированно от env EM, из `settings_path` с
   применением manifest-полей). `nexigen-exec` читает этот suite-level
   профиль напрямую; RootFG-демоны получают путь новым общим флагом
   `--telemetry-settings <path>`. App-снимок `supervision.json`/
   `application.json`/`chrono.json` для RootFG не создаётся; статические
   domain-конфиги демонов остаются отдельными.
4. **`recd --config`.** `nexigen-recd` получает загрузчик `--config <path>`
   для `RecorderDaemonConfig` (JSON) с precedence «config-файл → CLI
   overrides»; `--telemetry-settings` ему не нужен (достаточно `--config` и
   общего `--app-id`).
5. **C1 — секция `recorder`.** В `SuiteManifest` добавляется секция
   `recorder`; `recorder.process` обязателен и должен указывать на приложение
   в `RootFG`. EM резолвит `run_id` из `manifest.run_id`, производные
   run-scoped сервисы, генерирует `<instance_dir>/settings/recd.json` и
   запускает `recd --config <path>`. Readiness `recd` — через
   `--app-name`/`NEXIGEN_APP_NAME`. Параметры поздней привязки time base для
   `recd` (segment и attach-настройки) задаются в секции/полях `recorder`, а
   не в общем RootFG-профиле.
6. **Автоматический `--segment` для `chronod`.** EM резолвит
   `time_base.segment` и автоматически передаёт `--segment <segment>`
   приложению из `time_base.process`; ручное дублирование в
   `startup_configs[].args` убирается.
7. **Реплей `exec`.** Ранняя телеметрия `exec` до старта `recd` остаётся в
   `execution_manager.jsonl`; после готовности `recd` ранние записи
   реплеятся в `recd`, затем работает live-дублирование; файл остаётся
   durable-каналом.
8. **Fail-open: вариант 4 + вариант 3.**
   - `recorder.process` остаётся обязательным полем и указывает на app в
     `RootFG`, но `recd` становится **опциональным для готовности RootFG**:
     `RootFG:Startup` и `chronod` не блокируются недоступностью/неготовностью
     `recd`; порядок запуска `recd` первым сохраняется как ordering-попытка,
     но `chronod` не имеет жёсткой зависимости `recd:running`.
   - `chronod` реализует fail-open со **spool + replay**: всегда публикует
     time base; ведёт телеметрию в локальный ограниченный spool; при
     доступном `recd` публикует live, после появления/перезапуска `recd`
     реплеит накопленные записи с границей replay→live и дедупликацией;
     потери только при переполнении spool; деградация видима.
   - Требуется обновление `exec/root-function-group`, `exec/app-suite`/
     `exec/state-client` (RootFG-готовность и зависимости).

## Дополнительные технические решения (возобновление захода 03)

9. **Поля и defaults секции `recorder`.**
   - Секция `recorder` обязательна; `recorder.process` обязателен и указывает
     на приложение в `RootFG`.
   - `session_root` — default `<artifacts_path>/<suite_id>/sessions`
     (абсолютный путь; явный override валидируется).
   - `max_segment_bytes` — default `1 GiB`; `retention_bytes` — default `0`
     (unlimited), как в `RecorderDaemonConfig`/`StorageSettings`.
   - `logs`, `metrics`, `traces` — default `true`; `events` — default `false`;
     `video` — default `false`, `video_services`/`video_raw_services` пустые,
     `video_frame_buffer_bytes` — default `4 MiB`.
   - `service_log`/`service_metrics`/`service_traces` в манифест не входят:
     EM генерирует run-scoped имена из `run_id`
     (`Nexigen/<run_id>/Log|Metrics|Tracing`), fallback-имена — только при
     пустом `run_id`.
   - `app_name` в генерируемом `recd.json` — из `spec.app` (для readiness);
     `--app-name`/`NEXIGEN_APP_NAME` остаётся совместимым входом.
   - `time_base_segment` — default резолвится из `manifest.time_base.segment`
     при заданном `time_base.process`; иначе пусто (late attach выключен).
     `TimeBaseClientConfig` (`required_domains`/`stale_after`/`holdover`) не
     тащим: `recd` пишет сырую историю через `TimeBaseReader` +
     `TimeBaseSessionBridge` на существующем 100 ms тике, а
     `SessionWriter::bind_time_base_epoch` (новый сеттер) обновляет
     `session.json::time_base_epoch` при первой привязке к блоку. В
     `RecorderDaemonConfig` добавляется `time_base_segment` (JSON-пара и
     тесты).

10. **Spool `chronod`: формат, лимиты, доступность, replay.**
    - Локальный ограниченный spool в `<instance_dir>/telemetry-spool/`
      (у `chronod` есть `NEXIGEN_INSTANCE_DIR`); в `TimeBaseDaemonConfig`
      добавляются `telemetry_spool_path` (пусто → путь из instance_dir) и
      `telemetry_spool_max_bytes` (default `16 MiB`).
    - Формат записи: бинарный append-only журнал с заголовком
      `magic/version | stream_kind (log/metric/trace) | spool_seq u64 |
      original TransportHeader | payload_size u32 | payload_crc32c u32 |
      raw LogFrame/MetricFrame/SpanFrame`; хранятся сырые кадры и исходный
      `TransportHeader` (`app_id`, `pid`, `publisher_id`, `sequence`).
    - Кольцевой буфер: при переполнении удаляются самые старые записи,
      растёт счётчик `dropped`; на старте replay при `dropped > 0`
      публикуется предупреждающий `LogFrame`/метрика
      `chronod.telemetry_spool_dropped_total`, деградация видима.
    - Запись spool — telemetry-воркером `chronod`, не блокирует time base и
      hot path; при недоступном/незаписываемом spool `chronod` продолжает
      публиковать time base.
    - Доступность `recd`: у `com::Publisher` нет публичного
      `has_subscribers()` (`delivered` доступен только внутри
      `record_delivery`), поэтому `recd` публикует run-scoped
      heartbeat/ready-сигнал (например, `Nexigen/<run_id>/Recorder/Status`)
      после создания сессии/подписок/`WaitSet` с периодом 500 ms; `chronod`
      считает `recd` доступным, пока heartbeat свежий (TTL 2 s).
    - Replay: нет heartbeat → записи идут в spool; heartbeat появился → replay
      в порядке `spool_seq`; новые записи во время replay дописываются в spool
      и досылаются до опустошения, затем live-режим; пропал heartbeat →
      снова spool.
    - Дедупликация: spool хранит исходные `publisher_id`/`sequence`; replay
      отправляет кадры с теми же заголовками; `recd` ведёт последний виденный
      `(publisher_id, sequence)` по каналу и пропускает повторы/меньшие
      sequence. При сбое `chronod` в середине replay возможны дубли в узком
      окне — они отсекаются этим правилом; записи, отправленные в окно смерти
      `recd`, могут быть потеряны (fire-and-forget) и видны через gap-механизм
      recorder'а.

11. **Реплей `exec`.**
    - Логи: строки `execution_manager.jsonl` (`timestamp`, `mono_ns`, `boot`,
      `level`, `app`, `thread_id`, `message`) конвертируются в `LogFrame`:
      `timestamp_ns = mono_ns`, `app_id = exec_manager`, `pid` = текущий pid
      EM, `thread_id`/`log_level` из полей, `message` → `payload` с
      усечением до 211 байт (`payload_size` фактический), `context_id = 0`,
      `version = 2`, `dropped_counter = 0`.
    - Граница replay→live: по готовности `recd` EM вызывает `flush()`
      `FileLogger` и снимает `cut` = размер файла в байтах (целые строки);
      строки `[0, cut)` реплеятся, затем включается live-зеркало для новых
      записей. Дубликаты исключаются разбиением по `cut`; replay-заголовки
      детерминированы (`publisher_id` фиксированный replay-канал,
      `sequence` = номер строки), чтобы `recd` мог отбросить уже виденные
      после сбоя EM посреди replay. `execution_manager.jsonl` не удаляется и
      не переписывается.
    - Метрики: `execution_manager.jsonl` содержит только логи; ранние метрики
      `exec` сейчас теряются без `recd`, поэтому для них вводится такой же
      ограниченный raw-frame spool (`MetricFrame` + `TransportHeader`) и
      replay после готовности `recd` с последующим live-зеркалом. Будущие
      трассы `exec` (`SpanFrame`) используют ту же схему.

12. **Механизм «`recd` опционален для готовности RootFG».**
    - Валидация: `recorder.process` обязателен и обязан быть `RootFG`-app;
      зависимости других app от `recorder.process` запрещены, сам
      `recorder.process` не может зависеть от других app (избегаем случайного
      жёсткого гейта).
    - В `ExecutionStateTracker` — признак optional/non-gating для
      `recorder.process`: `run_confirmed(names)` и `transition_failed()` не
      учитывают его готовность/падение для `RootFG`-переходов.
    - `StateClient` при `RootFG`-переходе: (1) первым best-effort запускает
      `recorder.process`, (2) запускает остальные RootFG-приложения по их
      зависимостям (без зависимости от `recd`), (3) подтверждает
      `RootFG:Startup` по готовности обязательных app, даже если `recd`
      `Starting`/упал/недоступен, (4) ошибка `recd` не переводит `RootFG` в
      `Undefined`/failed, а фиксируется как degraded-телеметрия; EM может
      повторять запуск `recd` по его `restart_attempts`/`restart_delay_s` в
      фоне; при остановке/`RootFG:Off` optional-процесс всё равно
      останавливается.
    - Спекы `exec/root-function-group`, `exec/state-client`, `exec/app-suite`
      обновляются (исключение из «all RootFG ready», optional-трекинг, порядок
      запуска, валидация).

13. **COM-free матрица.**
    - В рамках этой идеи глобальные COM-free ячейки для библиотек не удаляем
      (отдельное проектное решение/ADR); инфраструктурные executable-цели
      (`nexigen-exec`, `nexigen-recd`, `nexigen-chronod`, `nexigen-sm`,
      `nexigen-phmd`) — COM-only и в COM-free сборке не собираются/не
      тестируются (`nexigen-chronod` перестаёт быть unconditionally built).
    - Полное удаление COM-free из `quality/test-matrix.tsv`/CI остаётся
      отдельным возможным изменением.

## Оставшиеся открытые вопросы (за пределы захода 03)

- Модель корреляции между уровнями (`run_id`/`instance_id`/`trace_id`/
  `span_id`/device) и границы HW-наблюдаемости.
- Владельцы и реализация метрик/трасс `SM`/`PHM`/`chronod`/`exec`,
  нормализация `PHM SecurityEvent`.
- Наблюдаемость самого `recd`, `OBS-BOOT`, сохранять ли отдельную
  `.nxrec`-сессию `chronod` (`record_session_path`).

## Следующий шаг

Технические детали платформенной части (RootFG-конфигурация/идентичность,
`recd`, spool/replay `chronod`, replay `exec`, optional `recd`) закрыты.
Дальше — либо заход 04 по оставшимся широким вопросам (корреляция/HW/сигналы
SM/PHM), либо переход к Promote платформенной части в OpenSpec change.
