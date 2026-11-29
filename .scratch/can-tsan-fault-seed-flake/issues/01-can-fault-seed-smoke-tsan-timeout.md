# `can_fault_seed_smoke` падает по таймауту в конфигурации TSan

Status: resolved
Type: task

## Проблема

`can_fault_seed_smoke` (CTest test #22) периодически завершается не по логике
теста, а по бюджету времени:

```text
3/13 Test  #22: can_fault_seed_smoke .............***Timeout  60.08 sec
	 22 - can_fault_seed_smoke (Timeout)                    can e2e hw
```

Наблюдалось при полном прогоне `build-tsan-com` во время change
`extract-logging-logger-core`: первый полный прогон дал 145/146, имя теста
сначала не было зафиксировано (лог `Testing/Temporary/LastTestsFailed.log`
перезаписался следующим прогоном). Шесть последующих полных прогонов были
чистыми, поэтому flake удалось воспроизвести отдельно.

## Воспроизведение

Пять итераций подряд по smoke/e2e-подмножеству в `build-tsan-com`:

```bash
ctest --test-dir build-tsan-com -R "smoke|virtual_e2e"
```

| Итерация | Результат |
|---|---|
| 1–4 | 13/13 passed |
| 5 | 12/13, провал `22:can_fault_seed_smoke` → `***Timeout 60.08 sec` |

ASan, Release и Debug конфигурации этот тест не роняли.

## Причина

`tests/CMakeLists.txt` задавал `TIMEOUT 60` для скрипта
`tests/hw/can/can_fault_seed_smoke.sh`, который:

- запускает **две** полные последовательности (`run_once a`, `run_once b`);
- в каждой поднимает 5 процессов (`nexigen-canvbus`, `-canrx`, `-cantx`,
  `-canmon`, `nexigen_can_test_sender`) с фиксированными окнами
  `sleep 0.5 + 0.5 + 1.5 + 2`;
- затем `kill -TERM` + `wait` по каждому и разбирает JSON монитора через Python.

В инструментированной сборке TSan каждый из процессов стартует и завершается
существенно дольше, поэтому 60 с оказывались на грани: тест падал по
wall-clock, а не по расхождению последовательностей. Это не регрессия
логирования и не дефект самого теста.

## Решение

Таймаут теперь зависит от конфигурации сборки, а не поднимается «на всякий
случай» для всех:

```cmake
# tests/CMakeLists.txt
if(NEXIGEN_ENABLE_TSAN)
    set(NEXIGEN_SCRIPT_TEST_TIMEOUT_SCALE 3)
elseif(NEXIGEN_ENABLE_ASAN)
    set(NEXIGEN_SCRIPT_TEST_TIMEOUT_SCALE 2)
else()
    set(NEXIGEN_SCRIPT_TEST_TIMEOUT_SCALE 1)
endif()

function(nexigen_set_script_test_timeout test_name base_seconds)
    math(EXPR scaled_timeout "${base_seconds} * ${NEXIGEN_SCRIPT_TEST_TIMEOUT_SCALE}")
    set_tests_properties(${test_name} PROPERTIES TIMEOUT ${scaled_timeout})
endfunction()
```

Применено к скриптовым CAN-тестам, которые запускают инструментированные
бинари: `can_vcan_smoke`, `can_virtual_e2e`, `can_fault_seed_smoke`,
`can_heartbeat_smoke`. Поведение тестов не менялось — только бюджет времени.

Итоговые бюджеты:

| Тест | Normal / ASan / TSan |
|---|---|
| `can_vcan_smoke` | 30 / 60 / 90 с |
| `can_virtual_e2e` | 60 / 120 / 180 с |
| `can_fault_seed_smoke` | 60 / 120 / 180 с |
| `can_heartbeat_smoke` | 30 / 60 / 90 с |

## Проверка

- Конфигурации пересобраны, значения `TIMEOUT` проверены в
  `build*/tests/CTestTestfile.cmake`.
- `build-tsan-com`: 5 итераций smoke/e2e-подмножества — 5/5 чистых
  (по ~54 с на подмножество); полный прогон — **146/146**.
- `build-asan-com`: полный прогон — **146/146**.
- `build` и `build-verify-lto`: бюджеты остались номинальными (COM выключен,
  скриптовые e2e-тесты в этих конфигурациях не определены).

## Комментарии

- 2026-11-29: issue заведён по итогам верификации change
  `extract-logging-logger-core` (SUGGESTION о невоспроизведённом TSan-провале).
  Flake воспроизведён, причина локализована в бюджете времени, исправление
  внесено и проверено. Если в будущем тест снова упадёт по таймауту, читать
  `build-tsan-com/Testing/Temporary/LastTestsFailed.log` сразу после прогона —
  скрипт `scripts/validate.sh` сохраняет полный вывод в
  `build-verify*/validate-tsan-ctest.log`.
