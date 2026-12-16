# Перенести `can_client`, `can_tool_options` и `eds_binding` в `tools`

Status: done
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

- [x] Три заголовка (и их реализации/тесты) перенесены из `hw` в `tools`.
- [x] `cmake/check_layering.py` и `cmake/check_link_graph.py` проходят,
  ребро `hw -> app` удалено, ранг `hw` пересмотрен.
- [x] Инструменты и их smoke/e2e-тесты зелёные.

## Комментарии

- 2026-12-14: follow-up зафиксирован в ADR 0040 (`extract-wire-module`), не
  реализован в рамках переноса CAN wire vocabulary.

- 2026-12-15: реализовано изменением `can-client-to-tools` (ADR 0044).
  `tools/can-support/include/nexigen/tools/can/{can_client,can_tool_options,eds_binding}.hpp`
  и `tools/can-support/src/{can_tool_options,eds_binding}.cpp` образуют STATIC-цель
  `nexigen_can_tool_support` в namespace `nexigen::tools::can`; `hw` потерял
  `hw -> app` и опустился с ранга 6 на ранг 3 (69 -> 68 прямых рёбер, 21 -> 18
  заголовков), `CanClient` больше не устанавливается; CAN-инструменты и
  перенесённые тесты (`nexigen_can_tool_options_tests`, `nexigen_can_client_tests`)
  зелёные.
