# Platform Ideas

Папка для идей, постановок задач и проработок по улучшению платформы nexigen.
Здесь хранятся долгоживущие проектные заметки: мотивировка, результаты
рассуждений, сравнение альтернатив, последовательности жизненного цикла и
примеры целевых манифестов/конфигураций.

## Правила размещения

1. **Одна идея — один каталог:** `docs/platform-ideas/<kebab-slug>/`.
   Имя каталога — короткое kebab-case имя идеи, например
   `suite-platform-orchestration`.
2. **Обязательные файлы идеи:**
   - `README.md` — постановка задачи, статус, краткое резюме решений и ссылки;
   - `reasoning.md` — результаты рассуждений, альтернативы и обоснование
     выбора, найденные разрывы в текущем коде.
3. **Дополнительные файлы (по необходимости):**
   - `explorations/NN-<topic>.md` — протоколы заходов проработки (один заход =
     один файл, нумерация с `01`, файлы не перезаписываются следующими
     заходами);
   - `sequence.md` — последовательности запуска, остановки и переходов
     состояний;
   - `examples/` — примеры целевых JSON-манифестов и конфигураций
     (`suite.json`, `sm.json`, `logging.json`, `metrics.json`, `tracing.json`
     и т.п.);
   - другие тематические заметки рядом с идеей.
4. **Заходы и промежуточные результаты:**
   - сложные идеи прорабатываются несколькими заходами; каждый заход
     фиксируется в `explorations/NN-<topic>.md` со `Status: draft` (промежуточно)
     или `Status: done` (завершён), датой, целью, проверенными фактами,
     вариантами/решениями, открытыми вопросами и следующим шагом;
   - `reasoning.md` — актуальный синтез (факты, решения, альтернативы, риски),
     а не сырой лог всех заходов; после захода туда переносятся только
     подтверждённые выводы;
   - `README.md` идеи — дашборд для следующего захода: статус, текущий фокус,
     краткие решения, открытые вопросы, следующий шаг и ссылки на заходы;
   - для мышления можно использовать `opsx-explore`, но в идея-режиме он не
     создаёт OpenSpec change; результаты захода сохраняются через
     `platform-ideas`; OpenSpec change создаётся только на этапе Promote.
5. **Общий индекс:** `docs/platform-ideas/README.md` содержит таблицу идей:
   `slug`, название, статус, ссылка на идею и OpenSpec change (если есть).
   При добавлении идеи строка в индексе обновляется в том же изменении.
6. **Статусы:** `idea`, `exploring`, `proposed`, `accepted`, `implemented`,
   `rejected`, `superseded`.
   - `proposed` — есть зафиксированный OpenSpec change;
   - `implemented` — изменение реализовано и проверено;
   - `superseded` — идея заменена другой, со ссылкой на новую.
7. **Не дублировать OpenSpec-артефакты.** Полные proposal/design/specs/tasks
   живут в `openspec/changes/<change-name>/`; заметка идеи ссылается на них и
   хранит рассуждения, примеры и историю обсуждения. При архивировании change
   ссылка обновляется на архивный путь.
8. **Примеры — целевые или проверенные.** Если пример описывает ещё не
   реализованную схему (например, новые поля SM-манифеста), это явно
   указывается в `README.md` идеи и/или в `examples/`.
9. **Язык заметок:** русский; имена полей, файлов, типов и команд — как в коде.
   Ссылки на исходники и документы даются относительными путями от корня
   репозитория или от файла заметки.

## Скилл

Рабочий скилл для агента: `.opencode/skills/platform-ideas/SKILL.md`
(режимы Resume / Explore / Capture-Update / Promote; подробности и шаблоны —
`.opencode/skills/platform-ideas/REFERENCE.md`). Подробное руководство с
примерами запросов — [`GUIDE.md`](GUIDE.md); краткая шпаргалка на одну
страницу — [`CHEATSHEET.md`](CHEATSHEET.md).

## Индекс идей

| Slug | Название | Статус | OpenSpec change |
|---|---|---|---|
| [`suite-platform-orchestration`](suite-platform-orchestration/README.md) | Платформенный профиль suite: вложенные sink-настройки, iceoryx2 + recorder, RootFG-инфраструктура и зависимости Function Groups | `implemented` | [`openspec/changes/archive/2026-12-23-suite-platform-orchestration`](../../openspec/changes/archive/2026-12-23-suite-platform-orchestration/proposal.md) |
| [`platform-hw-apps-observability`](platform-hw-apps-observability/README.md) | Platform&Hw&Apps Observability | `proposed` | [`platform-daemon-observability`](../../openspec/changes/archive/2026-12-24-platform-daemon-observability/proposal.md), [`run-scoped-platform-channels`](../../openspec/changes/archive/2026-12-24-run-scoped-platform-channels/proposal.md), [`platform-status-snapshots`](../../openspec/changes/archive/2026-12-24-platform-status-snapshots/proposal.md), [`rootfg-daemon-runtime-placement`](../../openspec/changes/archive/2026-12-24-rootfg-daemon-runtime-placement/proposal.md), [`retire-prometheus-exposition`](../../openspec/changes/archive/2026-12-24-retire-prometheus-exposition/proposal.md), [`metrics-observable-labels`](../../openspec/changes/archive/2026-12-24-metrics-observable-labels/proposal.md), [`nexigen-probe`](../../openspec/changes/archive/2026-12-24-nexigen-probe/proposal.md), [`nexigen-metrics-bridge`](../../openspec/changes/archive/2026-12-25-nexigen-metrics-bridge/proposal.md), [`logging-file-retention-placement`](../../openspec/changes/logging-file-retention-placement/proposal.md), [`nexigen-observe`](../../openspec/changes/nexigen-observe/proposal.md) |
