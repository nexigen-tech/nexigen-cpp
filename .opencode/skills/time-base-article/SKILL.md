---
name: time-base-article
description: Воспроизвести или обновить статью о базе времени nexigen-chronod (docs/time-base.md, docs/time-base-rus.md, docs/time-base-rus.doc). Use when the user says "перегенерируй/обнови статью про время", "напиши статью про базу времени", "time-base article", "time-base-rus", or "сделай time-base-rus.doc".
---

# Статья про базу времени — рецепт воспроизведения

Как заново собрать (или обновить) статью о компоненте времени
`tools/nexigen-chronod` + `include/nexigen/chrono` + `src/chrono` по уже
добытому материалу, не повторяя разведку с нуля.

Общий пайплайн, checklist и регенерация `.doc` — в скилле `component-docs`;
здесь только специфика chrono (структура, хребет, карта кода, артефакты).

## Артефакты — single source of truth

Не дублируй их содержимое в скилле, только указывай на файлы:

| Артефакт | Файл | Роль |
|---|---|---|
| Карьер (сырьё) | `docs/chrono-implementation-fragments.md` | 30 фрагментов-наблюдений |
| Решения | `docs/adr/0001-*.md`, `0006`, `0007`, `0008` | «почему» |
| Статья EN | `docs/time-base.md` | итог |
| Статья RU | `docs/time-base-rus.md` | перевод |
| Word | `docs/time-base-rus.doc` | сгенерирован |
| Терминология | `GLOSSARY.md`, `GLOSSARY_RUS.md` | канонические термины |

## Аудитория и grounding

Читатель — «общий C++ системщик» (без знания nexigen). Prerequisites тонкие:
C++/системное программирование, `clock_gettime` и различие wall vs monotonic,
идея `mmap`/shm, грубое представление о TSC. Всё остальное статья заземляет по
ходу: домен, карта, seqlock, flock, fixed-point, min-residual, Kalman,
holdover, epoch, boot token, fail-fast.

## Пайплайн

См. `component-docs` (шаги 1–7). Для chrono разведка и ADR уже сделаны: стартуй
с `/writing-fragments` → `/writing-beats` (план ниже) → `/writing-shape`
(сниппеты из «Карты кода») → перевод → `.doc`.

## Структура (16 битов, в порядке зависимости)

1. Два часа (вступление) — стена шагает/плывёт, монотонный только вперёд.
2. База времени = один демон → все часы.
3. Домен = карта: якорь + масштаб (Q32), `ns = anchor + ((ticks-anchor)*scale)>>32`.
4. UTC — не вещь: обратная карта строки `realtime`.
5. Почему RAW: `CLOCK_MONOTONIC` тоже slew-ится.
6. Как измеряют масштаб: correlation pair, min-residual (латентность только добавляет).
7. Два фильтра: device-fit (min-residual) vs Kalman (системные смещения).
8. Разброс остатков → неопределённость → lock state (locked/holdover).
9. Блок 5120 байт + seqlock (чтение = `memcpy` + сравнение).
10. flock-владение: ядро = crash-cleanup.
11. Pointer-free: `char name[16]`, static_assert-офсеты, version bump.
12. Heartbeat + fail-fast клиент (attached/holdover/lost).
13. Sync mode выводится, а не конфигурируется.
14. Эпоха + boot token: «когда счётчик тот же?».
15. Продюсерский штамп (TSC, Q20, re-anchor).
16. Финал: одна идея на трёх масштабах.

Разделы финальной статьи: вступление → «Домены и карты» (2–3) → «UTC — это не
вещь» (4) → «Почему хаб никогда не плывёт» (5) → «Как измеряют масштаб» (6–8) →
«Блок и seqlock» (9, 11) → «Кто имеет право писать» (10) → «Свежесть, удержание
и fail-fast» (12–13) → «Идентичность: эпоха и токен загрузки» (14) →
«Собственные часы продюсера» (15) → финал (16).

## Хребет (leading words)

- «UTC — не вещь, а направление через строку таблицы».
- «Штамп — калиброванная модель часов, а не чтение часов».
- «Карта = якорь + масштаб; масштаб измеряют, а не знают».
- «Min-residual: латентность только добавляет».
- «Два фильтра, разница — латентность, а не предпочтение».
- «Lock state — вердикт о измерении, а не измерение».
- «Fail-fast, не самолечение».

## Карта кода (раздел → где брать свежие сниппеты)

| Раздел | Файл |
|---|---|
| Домены/карты | `include/nexigen/chrono/time_domain.hpp`, `detail/domain_map.hpp` |
| UTC | `src/chrono/time_base_clock.cpp` (`utc_from_canonical`) |
| RAW | `include/nexigen/chrono/timestamp.hpp` (`Timestamp::now`) |
| Масштаб/оценка | `src/chrono/time_base_estimator.cpp`, `detail/kalman2.hpp` |
| Блок/seqlock | `include/nexigen/chrono/time_base_block.hpp`, `detail/time_base_seqlock.hpp`, `domain_coefficient.hpp` |
| flock | `src/chrono/time_base_segment.cpp` |
| Свежесть/sync | `include/nexigen/chrono/time_base_client.hpp`, `src/chrono/time_base_publisher.cpp` |
| Эпоха/boot | `include/nexigen/chrono/time_base_client.hpp`, `tools/nexigen-chronod/main.cpp` |
| Штамп | `include/nexigen/chrono/stamp_source.hpp` |

## Регенерация .doc

Команда и gotcha (`--convert-to "doc:MS Word 97"`) — в скилле `component-docs`;
подставь имя `time-base-rus`.
