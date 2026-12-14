# Перенести `can_client`, `can_tool_options` и `eds_binding` в `tools`

Status: open
Type: task

## Контекст

После `extract-wire-module` (ADR 0040) CAN wire vocabulary вынесен в `wire`
ранга 1, но `include/nexigen/hw/can/com/can_client.hpp`,
`include/nexigen/hw/can/can_tool_options.hpp` и
`include/nexigen/hw/can/eds_binding.hpp` остаются в `hw`. Они относятся к
CLI/прикладному слою и тянут `hw -> app`; из-за этого `hw` не может опуститься
ниже ранга 6.

## Что сделать

- Перенести `can_client`, `can_tool_options` и `eds_binding` (вместе с их
  `.cpp`/тестами) в `tools` или в отдельный tool-support слой, сохранив
  публичный контракт и wire-пути из `nexigen::wire::can`.
- Убрать соответствующие заголовки из `FILE_SET HEADERS` цели `hw` и
  перенастроить ссылки инструментов (`nexigen-canmon`, `nexigen-canrx`,
  `nexigen-cantx`, `nexigen-canview` и т.д.).
- Проверить исчезновение ребра `hw -> app` и возможность снижения ранга `hw`
  по ADR 0015; зафиксировать решение отдельным ADR.

## Критерии готовности

- [ ] Три заголовка (и их реализации/тесты) перенесены из `hw` в `tools`.
- [ ] `cmake/check_layering.py` и `cmake/check_link_graph.py` проходят,
  ребро `hw -> app` удалено, ранг `hw` пересмотрен.
- [ ] Инструменты и их smoke/e2e-тесты зелёные.

## Комментарии

- 2026-12-14: follow-up зафиксирован в ADR 0040 (`extract-wire-module`), не
  реализован в рамках переноса CAN wire vocabulary.
