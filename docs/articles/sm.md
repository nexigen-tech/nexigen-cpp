# `sm`: арбитраж состояний

`nexigen::sm` — State Manager, центральный арбитр Function Groups. Он не запускает процессы и не останавливает их; он решает, **какой переход допустим**, кто имеет право его запросить и какое состояние после этого публикуется. Исполнение перехода остаётся за `exec`.

Модуль собирается только при `NEXIGEN_ENABLE_COM=ON` и работает поверх `com`. Состояние групп публикуется одним run-scoped снимком `SmStatusSnapshot` через `com::Field<SmStatusSnapshot>` на `Nexigen/<run_id>/SM/Status` (с companion-событием `<name>/Event`) и читается приложениями, PHM и EM без опроса.

## Ответственность

- Проверка перехода по графу `SmManifest`: допустимые рёбра, приоритеты текущего держателя, startup/shutdown как явные шаги, а не рёбра.
- Публикация состояния групп: `SmStatusSnapshot`/`SmGroupStatus`, `StatePublication` (один Field на `Nexigen/<run_id>/SM/Status`, 1 Гц heartbeat, TTL 3 с; legacy `Nexigen/SM/State/<group>` удалены).
- Приём запросов: `TriggerRequest`/`TriggerResponse`, `TransitionPreparation` (handshake подготовки).
- Результат и аудит: `TransitionResult`, `TransitionRecord`, `TransitionAudit`; `SmMetrics` — метрики арбитража.
- `LightweightStateMachine`/`LsmRuntime` — декларативные таблицы переходов, действий и recovery для группы.
- `RootFG` — корневая Function Group: `Off`/`Startup`/`Verify`/`Run`/`Shutdown`/`Restart`; `RootLifecycleClient` — клиент начального перехода EM.
- `UpdateCoordinator` — UCM: `Start`/`Complete`/`Cancel`, блокировка группы, состояние `Update`, отказ `RejectedByUpdate`.
- `RecoveryHandler`/`RecoveryNotification` — обработка восстановления от PHM.

## Ключевые типы

| Тип | Роль |
|---|---|
| `SmManifest` | граф переходов, приоритеты, начальные состояния |
| `StateManager` | headless-машина на группу |
| `SmStatusSnapshot` / `SmGroupStatus` / `StatePublication` | единый снимок состояний групп в `Field` |
| `TriggerRequest` / `TriggerResponse` | входящий запрос перехода |
| `TransitionPreparation` | handshake подготовки |
| `TransitionResult` / `TransitionRecord` / `TransitionAudit` | результат и аудит |
| `SmMetrics` | метрики арбитража |
| `LightweightStateMachine` / `LsmRuntime` | декларативные таблицы и runtime |
| `RootFG` / `RootLifecycleClient` | корневая группа и клиент EM |
| `UpdateRequest` / `UpdateResponse` / `UpdateCoordinator` | UCM-обновление |
| `RecoveryHandler` / `RecoveryNotification` | восстановление от PHM |

## Правила арбитража

1. Переход проверяется по графу. Если ребра нет — отказ, независимо от того, кто просит.
2. Приоритет текущего держателя группы учитывается при конфликте запросов; более приоритетный запрос может вытеснить менее приоритетный.
3. `startup`/`shutdown` — явные шаги жизненного цикла, а не обычные рёбра графа.
4. Прикладная группа не покидает off-like состояние, пока `RootFG` не достиг `Run`.
5. `RootFG::Off` не имеет привязанных процессов; `Run` — целевое состояние; `Restart` — быстрый перезапуск без прохода через `Off`.
6. Во время UCM-обновления группа блокируется; второй update отклоняется, запросы получают `RejectedByUpdate`.
7. Recovery от PHM входит в state machine как запрос, а не как обход правил.
8. Перед выходом из off-like состояния в не-off-like проверяются `start_requires` группы; неудовлетворённый guard возвращает `InvalidGraph` без побочных эффектов. Завершение/shutdown не блокируется guard'ами.

## RootFG как платформенная инфраструктура

`chronod`, `recd`, `sm` и `phmd` — обычные `apps[]` в манифесте suite с
`function_group: "RootFG"`. Их порядок задаётся зависимостями того же
Function Group: `recd` ждёт `chronod:running` (с проверкой готовности
опубликованного time-base сегмента), `sm` и `phmd` ждут `recd:running`.
Одинаковые `startup_configs` для `Startup`/`Verify`/`Run`/`Shutdown`
удерживают процесс запущенным при последовательных переходах RootFG;
`StateClient` запускает RootFG-приложения без автоматических
`--settings`/`--app-id`/`--app-name`, передавая только явные `args`/`env` и
зарезервированные `NEXIGEN_*` переменные.

Манифест SM (`sm.json`) описывает граф групп и зависимости между ними:

```json
{
  "function_groups": [
    {
      "name": "rt-simulation",
      "states": ["Off", "Running", "Shutdown"],
      "allowed_transitions": [
        {"from": "Off", "to": "Running"},
        {"from": "Running", "to": "Shutdown"},
        {"from": "Shutdown", "to": "Off"}
      ],
      "start_requires": [{"group": "RootFG", "state": "Run"}],
      "application_group": true
    },
    {
      "name": "verify-rt-simulation-result",
      "states": ["Off", "Running"],
      "allowed_transitions": [{"from": "Off", "to": "Running"}],
      "start_requires": [{"group": "rt-simulation", "state": "Shutdown"}],
      "application_group": true
    }
  ],
  "state_machines": [
    {
      "name": "rt-simulation-lsm",
      "function_group": "rt-simulation",
      "states": ["Off", "Running", "Shutdown"],
      "initial_state": "Off",
      "actions": [
        {
          "type": "RequestFunctionGroupState",
          "function_group": "verify-rt-simulation-result",
          "target_state": "Running"
        }
      ],
      "transitions": [
        {"from": "Off", "to": "Running", "actions": []},
        {"from": "Running", "to": "Shutdown", "actions": []},
        {"from": "Shutdown", "to": "Off", "actions": []}
      ],
      "on_state": [{"state": "Shutdown", "actions": [0]}]
    }
  ]
}
```

`start_requires` валидируется при загрузке: неизвестные группы (кроме
зарезервированной `RootFG`), неизвестные состояния и циклы зависимостей
отклоняются. `on_state` в `LightweightStateMachineConfig` содержит
`{state, actions}`; действия выполняются ровно один раз после того, как EM
подтвердил переход в это состояние. При ошибке перехода или таймауте
действия `on_state` не запускаются. Это позволяет `rt-simulation` при входе
в `Shutdown` запросить `verify-rt-simulation-result:Running` только после
подтверждения EM.

## Как проходит `SetState`

```text
nexigen-sm (StateManager)
   |  SetState(group, state, requester, request_id)
   v
nexigen-exec / EM  -- access policy + request arbitration
   |  FunctionGroupRegistry: state -> processes
   v
application: stop / restart / start
   |  readiness (Run или exit 0)
   v
EM -> StateAck / StateResult -> SM
   |  publish State field + audit record
   v
application / PHM / hub
```

SM не вызывает `ChildProcess` сам. Он публикует намерение и получает результат; EM разрешает состояние в набор процессов и выполняет stop/restart/start. Это разделение не даёт State Manager превратиться во второй супервизор.

`StatePublication::create` заполняет снимок всеми группами манифеста (до 256, с
проверкой безопасной длины имени группы) и сразу публикует его; `publish(index,
state)` обновляет состояние группы и `last_change_mono_ns` и сразу пишет
`Field`, а `heartbeat()`/`maybe_heartbeat()` раз в секунду обновляют
`heartbeat_seq` и `mono_ns` без изменения состояний. Ошибка создания `Field`
проваливает инициализацию SM до начала арбитража; ошибка последующей записи
логируется как `event=sm_status_degraded`, считается в `publish_failures` и не
блокирует арбитраж. `LsmRuntime` для `PublishState` обновляет этот же снимок, а
приложения и `SupervisedEntity` читают состояние своей группы через кешированный
`FieldListener<SmStatusSnapshot>`: отсутствующий снимок, отсутствующая группа
или снимок старше 3 с дают «недоступно» без блокировки и без возврата
устаревшего состояния как текущего.

Наблюдатели (будущий `nexigen-observe`) читают только снимок
`Nexigen/<run_id>/SM/Status`, аудит-лог/его зеркало и логи/метрики SM; они не
подписываются на `TriggerIn`, `Preparation`, `RecoveryAck` или старые
per-group поля и не могут менять состояние через снимок.

## Горячий и холодный путь

SM — control plane. Переходы, аудит, UCM и подготовка — холодные операции; они могут аллоцировать и писать. Публикация состояния идёт через `Field`, а не через файл. Горячего пути в смысле наносекунд здесь нет; есть требование не блокировать `SetState` дольше, чем нужно для принятия решения.

## Связи

- `com` — публикация состояний, приём `TriggerRequest`, `Field`.
- `exec` — исполнение переходов, `StateClient`, `FunctionGroupRegistry`.
- `phm` — recovery-запросы и `RecoveryNotification`; PHM использует словари `sm` на уровне заголовков.
- `hub` — читает состояния через артефакты/телеметрию, но не управляет SM.
- `app` — приложения читают состояние группы и публикуют health/checkpoints.

## Контракты и границы

- Модуль доступен только при `NEXIGEN_ENABLE_COM=ON`.
- `StateManager` — headless-машина на группу; состояние живёт в публикации, а не в глобальном синглтоне.
- Недопустимый переход отклоняется; приоритеты и `request_id` не дают устаревшему запросу выиграть.
- `RootFG` — обязательный контекст: прикладные группы не стартуют, пока корень не в `Run`.
- UCM: один активный update; остальные — `RejectedByUpdate`.
- Аудит неблокирующий; запись перехода не должна задерживать решение.
- SM не управляет процессами напрямую и не дублирует EM.

## Capabilities

`ipc`, `lifecycle`, `lightweight-state-machine`, `lsm-runtime`, `manifest`, `recovery-handler`, `state-machine`, `telemetry`, `ucm-coordination`.

## Читать дальше

- [`docs/architecture.md`](../architecture.md), раздел 4.12 — полная карта типов и сценариев.
- [`platform.md`](platform.md) — место `sm` в плоскости управления.
- [`exec.md`](exec.md) — исполнение переходов.
- [`phm.md`](phm.md) — recovery и SafeState.
- Спецификации: `openspec/specs/sm/*`.
