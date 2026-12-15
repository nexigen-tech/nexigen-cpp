# Вынести `recorder/schema_layout.hpp` в будущий `wire::schema`

Status: done
Type: task

## Контекст

После `extract-wire-module` (ADR 0040) кан-словарь живёт в модуле `wire`
ранга 1. `include/nexigen/recorder/schema_layout.hpp` содержит только
описание раскладки полей (field descriptor, `offsetof`/`sizeof` helpers) и
используется адаптерами `hw` и `synchro`, из-за чего в графе связей остаются
рёбра `hw -> recorder` и `synchro -> recorder`.

## Что сделать

- Вынести `schema_layout.hpp` (и связанные с ним только layout-типы) в новый
  модуль или подпространство `wire::schema` с рангом не выше 1/2, чтобы
  потребители не зависели от `recorder`.
- Обновить `include/nexigen/hw/can/com/can_*_schema.hpp`,
  `include/nexigen/synchro/*schema*.hpp` и тесты на новые пути/namespace;
  shim не добавлять (релиза нет).
- После переноса проверить, что рёбра `hw -> recorder` и
  `synchro -> recorder` исчезли из `cmake/check_link_graph.py` и можно
  поднять/опустить ранги по ADR 0015.
- Записать решение отдельным ADR (номер после 0040).

## Критерии готовности

- [x] `recorder/schema_layout.hpp` перенесён в `wire::schema` (`include/nexigen/wire/schema/schema_layout.hpp`, namespace `nexigen::wire::schema`), потребители обновлены.
- [x] `cmake/check_layering.py` и `cmake/check_link_graph.py` проходят, рёбра
  `hw -> recorder` и `synchro -> recorder` отсутствуют.
- [x] Тесты `wire`/`hw`/`synchro`/`recorder`/packaging зелёные.

## Комментарии

- 2026-12-14: follow-up зафиксирован в ADR 0040 (`extract-wire-module`), не
  реализован в рамках переноса CAN wire vocabulary.

- 2026-12-15: реализовано изменением `wire-schema` (ADR 0043). `nexigen_recorder` получил
  `PRIVATE nexigen_wire`; `nexigen_hw_can_com` и `nexigen_synchro` больше не линкуют
  `nexigen_recorder`; `nexigen_synchro` получил `PUBLIC nexigen_wire`. Граф: 70 -> 69
  рёбер, `wire` объявляет 11 заголовков, `recorder` — 22.
