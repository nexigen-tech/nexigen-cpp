---
name: component-docs
description: Сгенерировать техническую статью/документацию по любому компоненту или namespace nexigen (include/nexigen/*, src/*, tools/*). Use when the user says "напиши документацию для <компонента>", "сгенерируй статью про <namespace>", "сделай док для X", "опиши компонент X", or asks to document a module or namespace.
---

# Документация компонента — рецепт

Как собрать техническую статью по любому компоненту или namespace — от разведки
до Word-документа. Рабочий экземпляр — компонент времени (скилл
`time-base-article`, файлы `docs/time-base*.md`, ADR 0006–0008).

## Пайплайн

1. **Определи компонент.** Уточни, что документируем: namespace (`nexigen::chrono`),
   дерево (`include/nexigen/<m>/` + `src/<m>/`), демон/инструмент (`tools/nexigen-*`).
2. **Изучи** (факты — твоя работа, не спрашивай пользователя). `graphify query`,
   читай заголовки и реализации, спеки `openspec/specs/<m>/`, `docs/*.md`,
   `GLOSSARY.md`/`GLOSSARY_RUS.md`.
3. **Зафиксируй решения**: `/grill-with-docs` → ADR в `docs/adr/` + термины в
   глоссарий. Только если решение hard-to-reverse + surprising + real trade-off.
4. **Добудь фрагменты**: `/writing-fragments` → `docs/<name>-implementation-fragments.md`.
5. **Путь по битам**: `/writing-beats`. Сначала зафиксируй аудиторию/prerequisites.
6. **Полный текст**: `/writing-shape` — с реальными сниппетами из кода (путь к
   файлу в комментарии, лишнее обрезать `// ...`).
7. **Перевод и экспорт**: RU-перевод (термины по `GLOSSARY_RUS.md`) + `.doc`.

## Что добывать (checklist)

Для любого компонента смотри:

- **Неочевидные детали реализации** — gotcha, инварианты, трюки, граничные случаи.
- **Материализация и сериализация** — как значение «становится» текстом/JSON:
  `to_string`, `to_json`/`from_json`, `std::formatter`, hot-path целочисленный
  вывод. (В исходной задаче это называлось «оптимизации рендера».)
- **Работа со стейтом** — машины состояний, что выводится vs что конфигурируется,
  fail-fast vs самолечение, идентичность (epoch/token), кэши/поколения.
- **Решения «почему»** — причины выбора и отброшенные альтернативы.
- **Канонические термины** — только из глоссария, не выдумывать.
- **Карта кода** — какой файл подпирает какой раздел (для свежих сниппетов).

## Аудитория и grounding

Всегда спроси аудиторию первым шагом. «Общий C++ системщик» ⇒ почти всё
заземлять по ходу; «контрибьютор nexigen» ⇒ prerequisites шире. Это определяет,
что читатель приносит, а что вводит статья.

## Артефакты (именование)

- `docs/<name>-implementation-fragments.md` — карьер (сырьё).
- `docs/<name>.md` — статья.
- `docs/<name>-rus.md` — перевод.
- `docs/<name>-rus.doc` — Word.

## Регенерация .doc

Готовый воспроизводимый помощник — `scripts/regenerate-rus-docs.py` (Python 3
stdlib + установленный `soffice`/LibreOffice). Он сам конвертирует markdown →
HTML (заголовки, блоки кода, инлайн-разметка, таблицы, абзацы), вызывает
LibreOffice с явным фильтром `"doc:MS Word 97"`, свежим временным профилем и
выходной директорией, проверяет OLE2-сигнатуру и `Composite Document File V2`
через `file(1)`, а затем атомарно заменяет целевые `.doc` (только после успешной
конвертации всех выбранных пар). Ручная сборка `convert.py`/`soffice` больше не
нужна.

```bash
# все пары docs/*-rus.md → docs/*-rus.doc
python3 scripts/regenerate-rus-docs.py

# только выбранные базовые имена
python3 scripts/regenerate-rus-docs.py time-base-rus

# самопроверка конвертера/валидации без LibreOffice
python3 scripts/regenerate-rus-docs.py --self-test
```

`docs/*-rus.doc` — бинарники Word, которые **не** перегенерируются быстрыми
гейтами и CI: после изменения любого `docs/*-rus.md` вручную запусти
`python3 scripts/regenerate-rus-docs.py` как шаг **release-checklist** и закоммить
обновлённые пары `docs/*-rus.doc`. Если `soffice` отсутствует в `PATH`, скрипт
падает с диагностикой до изменения целей. `--self-test` зарегистрирован в CTest
(`nexigen_regenerate_rus_docs_selftest`, метка `quality`) и проверяет рендеринг,
пары, команду и OLE2 без LibreOffice.

Пререквизиты: `python3` и `soffice` в `PATH` (пакет LibreOffice); если `soffice`
не найден, скрипт завершается с диагностикой до изменения файлов. Проверка
результата: `file docs/<name>-rus.doc` должен показывать
`Composite Document File V2 Document`.

Gotcha (почему именно так): свежий `-env:UserInstallation` и вывод во временную
директорию обязательны — перезапись существующего `.doc` напрямую из
`--outdir docs` и «убитый»/переиспользованный профиль LibreOffice дают
`SfxBaseModel::impl_store ... 0x11b`. Помощник копирует готовый файл во
временный файл в `docs/` и делает `os.replace`, поэтому не пишет через
`--outdir docs` и не ломает цели при ошибке.
