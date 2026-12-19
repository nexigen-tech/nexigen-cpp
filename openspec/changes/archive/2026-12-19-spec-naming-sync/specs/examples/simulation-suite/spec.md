# Spec Delta

## MODIFIED Requirements

### Requirement: Three self-contained application executables

Проект SHALL предоставлять `ex_sim_generator`, `ex_sim_receiver` и `ex_sim_flaky_receiver` в `examples/integration/simulation_suite/`, каждый со своим `main` и без зависимости от тестового харнесса. Каждый SHALL быть зарегистрирован как CTest smoke-тест с меткой `examples` и в ограниченном режиме по умолчанию SHALL отрабатывать короткую нагрузку и завершаться с кодом 0 без пира, демона или манифеста.

#### Scenario: Default bounded mode exits zero

- **WHEN** любой из трёх бинарников запускается напрямую (или через CTest) с корректным каталогом настроек
- **THEN** он выполняет ограниченную работу, публикует свою телеметрию и завершается с кодом 0

#### Scenario: Harness-free startup

- **WHEN** бинарник запускается вне suite и вне демонов
- **THEN** он создаёт собственный `TelemetryCore` из переданных настроек и использует только публичный API `nexigen`
