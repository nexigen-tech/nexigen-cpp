---
name: architecture-quality-review
description: Оценить качество архитектуры проекта по канонической 14-критериальной рубрике и выдать таблицу критериев с оценками в тысячных долях и изменениями. Use when the user says "оцени качество архитектуры", "оценка архитектуры проекта", "architecture quality", "architecture review", "критерии качества архитектуры", "оцени архитектуру после change", or asks for a before/after architecture score table.
---

# Оценка качества архитектуры проекта

Единственный источник правил оценки — раздел **Architecture quality
evaluation** в `docs/agents/quality-gates.md`. Прочитай его перед оценкой:
там закреплены 14 критериев, их evidence anchors, шкала 0–10, правило
тысячных долей, cap `10.000`, формула среднего и разделение enforced-гейтов
и report-only бюджетов. Этот skill задаёт порядок сбора доказательств и формат
ответа; не дублируй и не переписывай рубрику по памяти.

## Правила оценки

- Оценка — read-only обзор: не правь код, тесты, документацию, рубрику,
  бюджеты и артефакты; не запускай тяжёлые сборки/тесты параллельно.
- Если в разговоре есть предыдущая таблица, бери её значения как «До».
  Если предыдущей таблицы нет, не выдумывай базу: укажи «одна оценка,
  Δ = н/д» или явно назови выбранный commit/точку сравнения.
- Значения критериев — строго `X.XXX` (тысячные доли), среднее — `X.XXXX`.
  Улучшение выше `10.000` не создаёт положительной дельты: `10.000 -> 10.000`
  даёт `0.000`, а фактическое подтверждение описывается в «Основании».
- Критерий **Engineering gates and evidence** оценивается только по
  enforced-доказательствам: static gates, coverage floors/tiers,
  release-bar verdicts, полный matrix PASS с результатами, traceability/spec/
  facts и воспроизводимые текущие evidence. Статус report-only бюджетов
  (`cmake/report_test_cycle.py`) — отдельная нештрафующая диагностика; `OVER`
  никогда не снижает критерий и среднее, но фиксируется рядом с таблицей.
- Каждое изменение оценки и каждое значение ниже `10.000` подкрепляй
  наблюдаемым фактом из репозитория: файл, команда, метрика, дата/свежесть.
  Нет доказательства изменения — дельта `0.000`, а не догадка.
- Сначала исправляй методологию/доказательства, а не подгоняй балл: если
  артефакт устарел относительно `HEAD` или гейт недоступен, отметь пробел в
  доказательствах и не выдавай шум за регрессию.

## Порядок работы

1. **Зафиксируй состояние и контекст.** Выполни `git status --short --branch`,
   `git log --oneline -5`, `openspec list --json`; отметь active/archived
   change’и, untracked-файлы пользователя и базовый commit предыдущей оценки.
   Прочитай `docs/agents/quality-gates.md#architecture-quality-evaluation` и
   таблицу фактов в `docs/architecture.md` / `docs/agents/quality-gates.md`.
   Проверь свежесть evidence: сравни даты/коммиты `HEAD`, матрицы, coverage,
   release-bar и header-cost; устаревшее помечай как ограничение доказательств.

2. **Собери фактические доказательства.** Выполняй команды последовательно и
   читай существующие артефакты; не перезаписывай их во время обзора.
   - Структура/границы/API:
     ```sh
     python3 cmake/check_layering.py --root .
     python3 cmake/check_link_graph.py --root .
     python3 cmake/check_build_budget.py --root .
     python3 cmake/check_header_closure.py --root . --report
     python3 cmake/check_config_api.py --root . --report
     ```
   - Контракты/трассируемость/гейты:
     ```sh
     python3 cmake/check_traceability.py --root .
     python3 cmake/check_ratchet.py --root .
     python3 cmake/check_json_schema_compatibility.py --root . --report
     python3 cmake/check_json_schema_field_coverage.py --root . --report
     python3 cmake/check_json_schema_enforcement.py --root . --report
     ```
   - Матрица, coverage, release-bar и стоимость:
     читай `build-matrix/test-matrix-summary.tsv`,
     `build-coverage*/validate-coverage*.log`,
     `quality/release-bar.tsv`, `quality/header-cost.tsv` и
     `quality/test-cycle-budget.tsv`; при необходимости запусти read-only
     `python3 cmake/report_test_cycle.py --root .` и посчитай max
     median/p95/spread по `header-cost.tsv`.
   - Документация/факты/спеки:
     ```sh
     python3 cmake/check_docs_links.py --root .
     python3 cmake/check_quality_gates_docs.py --root .
     python3 cmake/check_architecture_docs.py --root .
     ```
     Проверь `docs/adr/README.md`, активные спеки и, если менялся change,
     его `expected-facts.tsv`/статус архивации.
   - При необходимости полный `scripts/run-quality-gates.sh` запускай
     последовательно, но не принимай его за доказательство свежей матрицы:
     heavy-ячейки не перезапускай без запроса пользователя. Для свежих
     измерений следуй `docs/agents/quality-gates.md` (ADR 0068/0138/0137).

3. **Оцени все 14 критериев.** Для каждого критерия сопоставь факты с его
   evidence anchor из рубрики, определи «До» из предыдущей таблицы и «После»
   из текущих доказательств; посчитай `Δ = После - До` в тысячных долях.
   Для `Engineering gates and evidence` отдельно зафиксируй enforced verdicts
   и отдельной строкой — report-only budget diagnostic (`within`/`OVER`), не
   включая его в штраф. Проверь арифметику среднего:
   `sum(После) / 14` с четырьмя знаками.

4. **Выдай отчёт.** Формат ответа на русском:
   - 1–3 предложения: какой change/состояние оценивается, что реально
     изменилось и какова свежесть доказательств;
   - таблица строго с колонками:
     `№ | Критерий качества архитектуры | До | После | Δ | Основание`
     (14 строк + строка **Среднее по 14 критериям**; значения критериев
     `X.XXX`, среднее `X.XXXX`, дельты `±0.XXX`/`0.000`);
   - краткий блок подтверждающих метрик (гейты, matrix/coverage, факты,
     бюджеты, header-cost, docs/ADR);
   - остаточные риски/пробелы доказательств и, если нужно, следующий
     минимальный шаг. Не предлагай рефакторинг ради роста балла, если
     критерий уже на потолке `10.000`.

## Критерий завершения

Работа завершена, когда все 14 критериев имеют значения «До/После/Δ» в
тысячных долях, среднее арифметически проверено, каждое отличие от `10.000`
и каждый ненулевой Δ подкреплены конкретным файлом/командой/метрикой,
report-only бюджеты не попали в штраф, а рабочее дерево репозитория осталось
неизменённым (кроме случаев, когда пользователь отдельно попросил внести
исправления).
