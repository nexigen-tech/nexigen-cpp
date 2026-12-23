# Последовательность запуска и жизненный цикл

## Целевая последовательность запуска

```mermaid
sequenceDiagram
    participant OP as Оператор/система
    participant EXEC as nexigen-exec (EM)
    participant CH as nexigen-chronod
    participant REC as nexigen-recd
    participant SM as nexigen-sm
    participant PHM as nexigen-phmd
    participant APPS as Прикладные Function Groups

    OP->>EXEC: start --config suite.json
    EXEC->>EXEC: RootFG:Startup
    EXEC->>CH: launch (RootFG, без app-флагов)
    CH-->>EXEC: time base published / ready
    EXEC->>REC: launch после chronod:running + time-base gate
    REC-->>EXEC: report Running после сессии/подписок/WaitSet
    EXEC->>SM: launch после recd:running
    EXEC->>PHM: launch после recd:running
    SM-->>EXEC: report Running
    PHM-->>EXEC: report Running
    EXEC->>EXEC: RootFG:Startup подтверждён
    SM->>EXEC: RootFG:Verify
    EXEC-->>SM: Success
    SM->>EXEC: RootFG:Run
    EXEC-->>SM: Success
    SM->>EXEC: rt-simulation: Off -> Running (guard RootFG==Run)
    EXEC->>APPS: запуск процессов rt-simulation
    SM->>EXEC: rt-simulation: Running -> Shutdown
    EXEC->>APPS: остановка процессов rt-simulation
    EXEC-->>SM: Shutdown подтверждён
    SM->>EXEC: verify-rt-simulation-result: Off -> Running (on_state Shutdown)
    EXEC->>APPS: запуск verify-result (oneshot)
    APPS-->>EXEC: exit 0 (Running подтверждён)
```

## Состояния RootFG

```mermaid
stateDiagram-v2
    [*] --> Off
    Off --> Startup: EM (начальный переход)
    Startup --> Verify: SM
    Verify --> Run: SM
    Run --> Shutdown: SM
    Shutdown --> Off: EM (финальный shutdown)
    Run --> Restart: SM
    Restart --> Startup: SM
```

- `RootFG:Startup` — EM запускает только RootFG-процессы; подтверждение
  только после `chronod`, `recd`, `sm`, `phmd`.
- `RootFG:Verify` / `RootFG:Run` — SM переводит после получения
  `InitialRootStateTransitionResult = Success`.
- Прикладные Function Groups не выходят из `Off`, пока `RootFG` не в `Run`.
- `RootFG:Shutdown` — прикладные группы уже переведены SM в `Off`;
  RootFG-процессы с конфигурацией `Shutdown` продолжают работать (recorder
  досливает сессию) и останавливаются при финальном `Off`.

## Зависимости процессов RootFG

```text
RootFG:Startup
  ├─ chronod            (нет зависимостей)
  ├─ recd               dependency: chronod:running + time_base_ready
  ├─ sm                 dependency: recd:running
  └─ phmd               dependency: recd:running
```

Все четыре процесса должны иметь одинаковые `startup_configs` для
`Startup`, `Verify`, `Run`, `Shutdown` (при необходимости `Restart`), чтобы
не перезапускаться на каждом переходе состояния.

## Зависимости Function Groups через SM

```text
RootFG:Run ──guard──> rt-simulation:Running
rt-simulation:Running -> Shutdown (подтверждение EM)
  └─ on_state Shutdown ──trigger──> verify-rt-simulation-result:Running
```

- `start_requires` проверяется SM (и LSM runtime) до перехода из off-like
  состояния.
- `on_state` действие выполняется только после подтверждения EM (`Success`);
  при `InProgress` — ожидание/повтор, при ошибке/таймауте — не выполняется.
- `verify-rt-simulation-result` имеет собственный guard
  `start_requires: [{group: "rt-simulation", state: "Shutdown"}]`, поэтому
  прямой ранний запуск отклоняется.

## Остановка

1. SM переводит прикладные группы в `Off` (штатная последовательность SM).
2. SM запрашивает `RootFG:Shutdown` (не `Off` — `Off` принадлежит EM).
3. EM останавливает приложения RootFG-групп по мере выхода из состояний;
   recorder получает SIGTERM, досливает очередь и закрывает сессию с
   `clean_close`.
4. EM переводит RootFG в `Off` своим внутренним путём.
