# Шпаргалка: `platform-ideas`

Одна страница для быстрой работы с идеями в `docs/platform-ideas/`.
Полное руководство — [`GUIDE.md`](GUIDE.md), правила — [`README.md`](README.md).

## Запрос → режим

| Запрос | Режим | Результат |
|---|---|---|
| «проработаем идею `<slug>`…» / «что думаешь…» | **Explore** (`opsx-explore`) | обсуждение и факты, файлы не пишутся |
| «продолжим идею `<slug>`…» | **Resume** → Explore | поднят контекст, задан фокус захода |
| «сохрани заход / сохрани draft» | **Capture** | `explorations/NN-*.md`, дашборд, индекс |
| «обнови идею / заверши заход» | **Capture / Update** | `reasoning.md` синтез, статусы, ссылки |
| «преврати идею в change» | **Promote** | OpenSpec change, статус `proposed` + ссылка |
| «change архивирован» | **Update** | статус `implemented` + ссылка на архив |

## Файлы идеи

```text
docs/platform-ideas/<slug>/
  README.md                 # дашборд: статус, фокус, решения, вопросы, next
  reasoning.md              # актуальный синтез (не сырой лог)
  explorations/
    01-<topic>.md           # один заход = один файл; не перезаписывать
    02-<topic>.md
  sequence.md               # опционально
  examples/                 # опционально (JSON проверять!)
```

Статусы: `idea`, `exploring`, `proposed`, `accepted`, `implemented`,
`rejected`, `superseded`. Статус в `README.md` идеи = статус в индексе.

## Один заход — 5 шагов

1. **Resume:** прочитать `README.md` идеи, `reasoning.md`, последний
   `explorations/NN-*.md`, индекс и связанный OpenSpec change.
2. **Фокус:** в 3–5 строках — цель захода, что уже решено, что открыто.
3. **Explore:** `opsx-explore` думает по коду/спекам; не пишет код и не
   создаёт OpenSpec change; в конце даёт структурированное резюме.
4. **Capture pass:** новый `explorations/NN-<topic>.md` (`Status: draft|done`),
   обновить `README.md` идеи, консолидировать `reasoning.md`, проверить
   `examples/*.json` и ссылки, обновить индекс при смене статуса.
5. **Next:** записать следующий шаг/открытые вопросы в дашборд.

## Шаблон запроса на заход

> Продолжим идею `<slug>`. Заход `NN` (`<topic>`): `<цель/вопрос>`.
> Сначала Resume, затем `opsx-explore` (без создания OpenSpec change),
> в конце предложи сохранить заход в `explorations/NN-<topic>.md` и
> обновить `README.md`/`reasoning.md`/индекс.

## Будущие заходы `suite-platform-orchestration`

| Заход | Файл | Запрос / цель |
|---|---|---|
| 02 | `explorations/02-recorder-args.md` | «Продолжим `suite-platform-orchestration`. Заход 02: решить, генерировать ли `--session-root`/`--run-id` для `nexigen-recd` из манифеста или оставлять в `startup_configs[].args`; где задавать `session_root` и retention/rotation recorder'а в типовом профиле.» |
| 03 | `explorations/03-verify-shutdown.md` | «Заход 03: разобрать поведение `verify-rt-simulation-result` при глобальном shutdown, если верификация ещё выполняется; уточнить `application_group` и порядок остановки относительно `rt-simulation:Shutdown`.» |
| 04 | `explorations/04-infra-failure-policy.md` | «Заход 04: проверить политику отказа инфраструктуры — таймауты и ретраи `chronod`/`recd`/`sm`/`phmd`, `impact` при падении, что происходит с прикладными группами при неуспешном `RootFG:Startup`.» |
| 05 | `explorations/05-legacy-sink-migration.md` | «Заход 05: оценить срок жизни legacy-алиасов sink-настроек (`sink`, плоские `log_root_directory`/`max_file_size_bytes`), нужны ли предупреждения/версия схемы и когда удалять алиасы.» |

Для каждого захода: сначала Resume → `opsx-explore` → Capture pass;
OpenSpec change/артефакты не создаются, пока пользователь явно не попросит
Promote.

## Мини-чеклист

- [ ] Заход — новый `NN`-файл, прошлые не тронуты.
- [ ] `reasoning.md` — синтез, а не лог.
- [ ] `README.md` идеи и индекс синхронизированы.
- [ ] Ссылки существуют, `examples/*.json` валидны.
- [ ] В режиме идеи не появилось OpenSpec change/артефактов без Promote.
