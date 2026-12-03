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

markdown → HTML → LibreOffice Word 97:

```bash
# 1) md → html. Самодельный конвертер:
#    - h1/h2 → <h1>/<h2>; ```code``` → <pre><code>;
#    - инлайн-разметку применяй в порядке ** → * → ` (иначе * съест **);
#    - таблицы: строка `| ... |`, за которой идёт разделитель `|---|`, → <table>
#      (шапка <th>, строки <td>); экранируй HTML перед разметкой.
python3 convert.py docs/<name>-rus.md /tmp/opencode/<name>-rus.html
# 2) html → .doc. ВАЖНО: `--convert-to doc` падает с "no export filter";
#    нужен явный фильтр "doc:MS Word 97".
soffice --headless -env:UserInstallation=file:///tmp/opencode/lo \
  --convert-to "doc:MS Word 97" --outdir /tmp/opencode /tmp/opencode/<name>-rus.html
mv /tmp/opencode/<name>-rus.doc docs/<name>-rus.doc
```

Gotcha: пиши в свежий `-env:UserInstallation` и в `/tmp`, а готовый `.doc`
переноси `mv` в `docs/` — перезапись существующего `.doc` из `--outdir docs` и
«убитый» профиль дают `SfxBaseModel::impl_store ... 0x11b`. Итог — настоящий
Word 97-2003 (`Composite Document File V2`, проверяется `file docs/<name>-rus.doc`).
