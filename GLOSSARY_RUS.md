# nexigen — глоссарий (русская версия)

Платформа C++ для систем жёсткого реального времени и симуляторов. Этот язык описывает исполнение сьюта (как приложения группируются, запускаются, супервизируются и отчитываются), платформенные процессы, которые поставляют время, здоровье, состояние, телеметрию и наблюдаемость, и словарь, которым эти процессы обмениваются с приложениями.

## Язык

Одно каноническое имя на концепцию; конкурирующие имена перечислены в `_Избегать_`. `_Спорное_` отмечает имя, которое несёт более одного смысла в этой кодовой базе или в спеках — читайте примечание, прежде чем полагаться на него.

### Исполнение suite

**Suite** (сьют, набор приложений):
Набор Applications и Function Groups, описанный одним манифестом, запускаемый и супервизируемый как единое целое.
_Избегать_: run, job

**Supervisor** (супервизор):
Detached-процесс, который запускает Applications и Function Groups сьюта и отслеживает их до остановки сьюта.
_Избегать_: runner, orchestrator
_Спорное_: `phm::Supervisor` — другая сущность: per-process health state machine внутри демона PHM, а не процесс сьюта.

**Execution Manager (EM)** (менеджер исполнения, EM):
Front-end-процесс исполнения сьюта (`nexigen-exec` / `nexigen-em`), чей supervisor владеет Suite, его экземплярами и состоянием.
_Спорное_: «EM» называет и этот процесс, и компонент дочернего процесса внутри него, который запускает и собирает Applications; «EM lifecycle» в PHM и «канал PHM→EM» относятся к процессу.

**Application** (приложение):
Объявленный исполняемый файл вместе со стартовыми конфигурациями, под которыми он может запускаться.
_Избегать_: binary, program

**App ID** (идентификатор приложения):
Задаваемый манифестом 16-байтовый код, который штампуется в каждый кадр телеметрии (`CN_LOOP_1`), уникален в пределах suite, по умолчанию равен имени приложения и передаётся ребёнку как `--app-id`. Это метка атрибуции, а не учётные данные для аутентификации.
_Избегать_: tag, app tag, app name

**Application Runtime** (рантайм приложения):
Фасад `app::Application<Policy>`, который владеет загрузкой настроек, режимом базы времени, жизненным циклом `TelemetryCore`, опциональным надзором PHM/SM/EM, метриками, одним входом, опциональным выходом и завершением минимального приложения.
_Избегать_: app class, application framework

**Instance** (экземпляр):
Идентичность одного Application в рамках запуска, владеющая своей директорией, сгенерированными настройками, метаданными ресурсов и выхода.
_Избегать_: process, copy

**Attempt** (попытка):
Одна попытка запуска Instance со своей директорией артефактов и идентичностями потоков; рестарт начинает следующую попытку, а не дописывает предыдущую.
_Спорное_: хаб представляет attempts как директории, а suite supervisor считает их против restart budget; оба говорят об одном запуске.

**Function Group** (функциональная группа):
Именованное подмножество Applications, разделяющих один словарь состояний; состояние группы выбирает, под какой стартовой конфигурацией работает каждое привязанное Application.
_Избегать_: group, mode

**RootFG** (корневая Function Group):
Зарезервированная Function Group, состояния которой описывают Suite целиком, а не подмножество Applications.
_Избегать_: root group

**RootFG daemon runtime placement** (размещение рантайма RootFG-демонов):
Единый холодный контракт размещения четырёх RootFG-демонов (`chronod`, `recd`, `sm`, `phmd`): поля `main_thread`, `bg_thread`, `lock_memory`, порядок старта «сначала фоновые worker'ы», разбор `ThreadApplyReport` с семантикой `required`/`best_effort` и структурированные события (`event=thread_spec_warning`, `event=thread_spec_failed`, `event=mlockall_failed`, `event=runtime_placement`).
_Избегать_: RT config, thread tuning

**Background CPU pool** (`NEXIGEN_BACKGROUND_CPUS`):
Разрешённый `background_cpu_affinity` RootFG-приложения, экспортируемый Execution Manager как канонический отсортированный JSON-массив `CpuSet` (например `[0,2,3]`) и применяемый RootFG-демонами к telemetry, spool, schema, audit и storage worker'ам после `bg_thread.cpus` и до унаследованного baseline.
_Избегать_: background mask, worker env

**Resting state** (состояние покоя):
Неактивное состояние, в которое Function Group возвращается после сброса: всегда `Off`.
_Избегать_: initial state, idle state
_Спорное_: SM стартует каждую группу в её первом объявленном состоянии, которое не обязано быть `Off`; «resting» — это представление неактивного состояния на стороне EM, а не начальное состояние каждой группы.

**Suite-start state** (стартовое состояние suite):
Состояние, запрашиваемое для Function Group при старте Suite: объявленное начальное состояние, иначе первое не-`Off` состояние, а для `RootFG` — `Startup`.
_Избегать_: initial state

**Off**:
Каноническое неактивное состояние Function Group, в котором её привязанные Applications не запущены. Любая группа может покоиться в `Off`, объявляет она `Off` или нет.
_Избегать_: stopped, disabled
_Спорное_: EM также считает `Stopped`, `Shutdown` и `Update` off-like, поэтому `Off` — каноническое неактивное состояние, но не единственное.

**SetState**:
Запрос перевести Function Group в именованное состояние, идентифицируемый request id и подтверждаемый acknowledgement.
_Избегать_: command, transition (transition — это то, что происходит, а не запрос)

**Restart budget** (бюджет рестартов):
Число попыток рестарта, разрешённых Application до того, как Suite сообщит о его отказе.
_Избегать_: retry limit

**Impact on Suite operability** (влияние на работоспособность suite):
Декларация в манифесте о том, что аварийное завершение одного Application делает с Suite: `failure` перезапускает весь Suite, `degrade` повторяет только это Application и деградирует Suite, `not_impact` повторяет его и оставляет состояние Suite без изменений.
_Избегать_: criticality, priority

**`SuiteState`**:
Агрегированный жизненный цикл Suite, записанный в состоянии suite: `Running`, `Degraded`, `Failed`, `Stopped`, `Unknown`.
_Избегать_: suite status (это имя проекции, а не словаря)

**Unrecoverable state** (невосстановимое состояние):
Терминальное состояние, в котором Execution Manager останавливает все управляемые процессы и запускает проектный hook; последующие записи игнорируются.
_Избегать_: fatal error

**Trusted executable** (доверенный исполняемый файл):
Application, допущенное к запуску только после совпадения объявленного SHA-256 дайджеста с исполняемым файлом, когда политика платформы требует дайджесты.
_Избегать_: verified binary

**Resource group** (группа ресурсов):
Именованная cgroup, к лимитам и бюджету которой Application присоединяется при запуске.
_Избегать_: pool, partition

**Execution-time budget violation** (нарушение бюджета времени исполнения):
Тик супервизора, на котором продвинулись throttled-счётчики `cpu.stat` бюджетной группы ресурсов, то есть ядро ограничило группу за превышение `cpu_quota_us`; сообщается как монотонный счётчик `exec.cpu.throttled_usec.<group>` и одна edge-triggered запись `execution_time_budget_violation` в лог.
_Избегать_: CPU overrun (это причина, а не наблюдаемое throttling)

### Состояние приложения

**`AppState`**:
Что Suite сообщает об Application: `Running`, `Restarting`, `Exited`, `Stopped`, `Failed`, `Unknown`.
_Избегать_: process state, status

**`ProcessState`**:
Собственный учёт жизненного цикла процесса в Execution Manager: `Idle`, `Starting`, `Running`, `Terminating`, `Terminated`.
_Избегать_: app state

**Process type** (тип процесса):
Объявленный контракт завершения Application: `daemon` работает всю привязанную фазу и обязан сообщить готовность; `oneshot` сам завершается, и код выхода 0 означает успех.
_Избегать_: process kind

**Readiness** (готовность):
Сообщение Application о том, что он достиг `Running` на своих условиях; зависимый по порядку запуск опирается на него, а не на опрос артефактов.
_Избегать_: health, heartbeat

### Runtime приложения

**TelemetryCore** (ядро телеметрии):
Ядро телеметрии и времени на стороне приложения, которое владеет логгером, провайдером метрик, провайдером трассировки, привязкой к базе времени и обработкой сигналов и завершает их в фиксированном порядке.
_Избегать_: infrastructure, runtime, context

**Bootstrap**:
Буфер преддиагностики до появления логгера, который собирает предупреждения инициализации, а затем передаёт их.
_Избегать_: startup log

**Stop reason** (причина остановки):
Первая зафиксированная причина завершения приложения — requested, SIGINT, SIGTERM или потеря базы времени; последующие причины её не заменяют.
_Избегать_: exit code

**Run scope** (область запуска):
Валидированная идентичность запуска suite (`com::RunScope`), владеющая префиксом `Nexigen/<run_id>`; все control-, status-, telemetry-, event-, schema- и recorder-каналы suite выводятся из неё, а явные override вне префикса отклоняются с `InvalidArgument`. Standalone-инструменты без suite run scope могут сохранять явные/unscoped имена.
_Избегать_: глобальный префикс, namespace без run id

**Run identity** (идентичность запуска):
Идентичность, которую приложение получает из окружения: run id, директория запуска, instance id и директория экземпляра.
_Избегать_: instance identity
_Спорное_: «run» здесь — это исполнение suite, к которому принадлежит приложение, а не run root хаба.

**Telemetry layout** (раскладка телеметрии):
Правило, которое определяет, куда попадает каждый поток телеметрии, из явных настроек или из run identity, чтобы обсерватория могла атрибутировать каждый поток.
_Избегать_: paths, naming

**Deterministic client** (детерминированный клиент):
Цикловой тактовый генератор без аллокаций и seeded pseudo-random sequence, которые использует приложение симулятора вместо wall time и системной энтропии.
_Избегать_: mock clock

### Язык конфигурации

**Settings** (настройки):
Сохранённая, слитая пользовательская конфигурация, которую приложение или демон читает при старте (JSON по пути настроек), включая значения, внедрённые suite.
_Избегать_: config, options
_Спорное_: `Settings` и `Config` оба встречаются для одной подсистемы; код последовательно оставляет `Settings` за сохранённым документом.

**Config** (конфигурация):
Разрешённые параметры времени конструирования, производные от Settings (таймауты, ёмкости, имена сервисов), которые компонент получает как plain value.
_Избегать_: settings
_Спорное_: некоторые компоненты называют свои разрешённые параметры `Options`, другие — `Config`; отличие от Settings последовательно, а выбор между двумя именами — нет.

**Options** (опции):
Набор настраиваемых ручек, переданных одному конструктору или командной строке (`PublishSubscribeOptions`, `LoggerOptions`, `CommandLineOptions`).
_Избегать_: settings, config
_Спорное_: пересекается с Config; предпочитайте `Options` для ручек одного компонента и `Config` для разрешённой конфигурации подсистемы.

**Release bar** (релизная планка):
Десять именованных гейтов качества (coverage, measurement, flake, static depth, fuzzing, mutation, traceability, safety, maintainability, supply chain), которые обязан пройти релиз; все пороги читаются из `quality/ratchet.tsv`.
_Избегать_: quality score, quality number

**Host capacity** (ёмкость хоста):
Число онлайн-CPU и физическая память физического хоста, на котором выполняется Suite; `HostCapacity::query()` запрашивает их, а Machine Manifest может переопределить любое поле для целевой машины развёртывания.
_Избегать_: machine capacity, machine_capacity, MachineCapacity

**Deployment manifest** (манифест развёртывания):
Согласованное целевое имя для Machine Manifest (P3-38(b)); в коде пока используется `machine_manifest` до отдельного переименования.
_Избегать_: machine manifest, machine_manifest
_Спорное_: AUTOSAR называет документ Machine Manifest; код сохраняет это написание, пока переименование не выполнено.

**Manifest** (манифест):
Декларативный JSON-документ, читаемый один раз при старте, который конфигурирует топологию подсистемы.
_Спорное_: четыре разных документа называют манифестом — Suite manifest (Applications, Function Groups, states), Machine manifest (машины развёртывания и их процессы), SM manifest (state machines, transitions, priorities) и PHM health manifest (наблюдаемые процессы, checkpoints, recovery rules). Всегда уточняйте, какой именно.

**Immutable policy value** (неизменяемое значение политики):
Один из семи классов политик с приватным хранилищем (`LoggerPolicyConfig`, `FileLogPolicy`, `RotationConfig`, `ThrottleConfig`, `SpamProtectionConfig`, `MetricCapacityConfig`, `HardwareDomainConfig`), настраиваемый вложенным `Builder`/`with_*` и доступный только через read-only accessor'ы; публичных полей и сеттеров не осталось (ADR 0121).
_Избегать_: mutable policy struct, policy option DTO

**Loader snapshot** (снимок результата загрузчика):
Один из неизменяемых best-effort классов результатов загрузки (`logging::Settings`/`Sinks`/`LoggerOptions`, `metrics::Settings`/`Options`/`Sinks`, `tracing::Settings`/`Options`/`Sinks`, `chrono::Settings`/`Options`, `app::Settings`/`SupervisionSettings`/`Claim`), заполняемый через модульно-приватный staging или builder'ы владельца и читаемый через accessor'ы/`with_*` (ADR 0121).
_Избегать_: loader DTO, mutable Settings

**Private config staging** (приватный staging конфигов):
Модульно-приватный изменяемый буфер слияния (`src/<module>/settings_staging.hpp`, `detail::*SettingsStaging`), объявленный другом владельца immutable policy/loader-типов, чтобы best-effort загрузчики сохраняли частичные значения и диагностику без публичных полей (ADR 0121).

**Policy** (политика):
Именованное правило, решающее один поведенческий выбор, либо как compile-time template argument, либо как startup setting.
_Спорное_: metrics policies (`access`, `concurrency`, `reset`) — compile-time свойства инструментов; synchronization policies (`start`, `late event`, `past target`) — runtime-стратегии; а `Policy` у `TelemetryCore` — stateless список типов телеметрических компонентов. Три несвязанных употребления слова.

### Время

**Time base** (база времени):
Единый опубликованный авторитет времени платформы: одна каноническая монотонная шкала плюс таблица отображений доменов, публикуемая `nexigen-chronod` в shared memory и потребляемая read-only.
_Избегать_: clock, timer

**Published base** (опубликованная база):
Блок shared memory, который ведёт демон базы времени; «attached» означает, что потребитель привязан к нему, «lost» — что требуемый домен или его heartbeat не удалось соблюсти.
_Избегать_: segment (это storage artifact, а не контракт)

**Heartbeat** (пульс):
Канонический instant последней успешной публикации; потребитель, видящий его старше своего staleness window, считает базу потерянной, хотя память ещё читается.
_Избегать_: keepalive

**Canonical** (канонический):
Хаб-шкала базы времени: monotonic-raw наносекунды, в которые отображается каждый другой домен. Это прилагательное, никогда не тип.
_Избегать_: canonical domain, hub
_Спорное_: wire format называет ту же концепцию «canonical», а ADR 0001 запрещает повторно вводить класс `Canonical` или пользовательское имя домена «canonical».

**Time domain** (домен времени):
Один источник часов, отображённый в каноническую шкалу — например monotonic raw, TAI, realtime или hardware counter.
_Избегать_: clock, source
_Спорное_: «domain» также встречается как generic DDS-style partition и как `timestamp_domain` на transport messages; в chrono это всегда clock domain.

**Domain class** (класс домена):
Тип источника домена времени: `system_clock`, `cycle_counter` или `device_clock`.
_Избегать_: domain type

**Declared domain** (объявленный домен):
Домен времени, который приложение или демон требует по имени; отсутствующий или незахваченный объявленный домен деградирует базу, а не исчезает молча.
_Избегать_: required clock

**Domain coefficient row** (строка коэффициентов домена):
Одна строка опубликованной таблицы: пара якорей, прямые и обратные Q32-масштабы, неопределённость, lock state и границы валидности, отображающие домен в каноническое время и обратно.
_Избегать_: coefficient, map entry

**Lock state** (состояние захвата):
Насколько хорошо домен отслеживает каноническую шкалу: `locked`, `holdover`, `free_run`, `unsupported`.
_Избегать_: sync state

**Holdover** (удержание):
Период, в течение которого ранее синхронизированный домен продолжает экстраполировать после потери опоры, ограниченный holdover window.
_Избегать_: fallback, drift

**Uncertainty** (неопределённость):
Опубликованная граница в наносекундах того, насколько отображение домена может отличаться от канонической шкалы.
_Избегать_: error, accuracy

**Generation** (поколение):
Слово seqlock, которое увеличивается при каждой публикации базы; потребители перечитывают таблицу доменов только когда оно меняется.
_Избегать_: version
_Спорное_: «generation» также нумерует записи time-base history и сегменты recorder; на consumer path читается только seqlock-слово.

**Time-base history** (история базы времени):
Append-only поток опубликованных изменений, который демон пишет рядом с базой и использует после факта для разрешения сохранённых instant в UTC.
_Избегать_: log, journal

**Boot token** (токен загрузки):
64-битный префикс идентичности загрузки ядра, который несёт опубликованная база, чтобы потребитель мог отличить рестарт демона от перезагрузки.
_Избегать_: boot id, boot uuid

**Service flags** (флаги сервиса):
Набор наблюдаемых возможностей платформы, публикуемых с базой (PHC present, TAI available, host counter synchronized, RT scheduling applied, memory locked, declared domains complete и т.п.).
_Избегать_: capabilities

**Sync mode** (режим синхронизации):
Объявленная поза синхронизации базы: `standalone`, `ptp_synced` или `holdover`.
_Избегать_: clock state

**`TimeBaseStatus`**:
Готовность опубликованной базы: `NotReady` (инициализация или калибровка), `Ready` (все объявленные домены захвачены), `Degraded` (каноническая шкала пригодна, но объявленный домен отсутствует, free-running или в holdover), `Lost` (нет пригодной базы).
_Избегать_: base state, clock status

**Time-base client** (клиент базы времени):
Read-only привязка на стороне приложения к опубликованной базе; кэширует требуемые строки, обновляется при смене generation и применяет политику holdover и fail-fast.
_Избегать_: clock reader

**Stamp source / Stamper** (источник штампа / stamper):
Объект на продюсера, который преобразует самые быстрые доступные часы в канонические наносекунды; chrono provider выдаёт фиксированный банк таких объектов.
_Избегать_: clock, sampler

**Provider** (провайдер):
В chrono — авторитет UTC одного процесса: выдаёт stampers, снимает смещение wall-clock относительно канонического времени и доставляет снимки смещения в привязанный sink.
_Спорное_: имя переиспользовано для несвязанных фабрик — `MetricProvider` (владеет meters) и `TracerProvider` (владеет tracers). Никогда не предполагайте, что «provider» означает одну и ту же роль в разных модулях.

**Service snapshot** (сервисный снимок):
В chrono — значение 1 Гц, которое база публикует для потребителей, которым нужны текущий штамп и смещение wall-clock за одно чтение.
_Избегать_: snapshot
_Спорное_: ещё три артефакта называют snapshot; см. Snapshot в разделе telemetry delivery. Service snapshot — единственный, что является частью опубликованной базы.

**Time-sync monitor** (монитор синхронизации времени):
Cold-path детектор нарушений realtime-часов — шагов, обратных скачков и чрезмерного slew относительно монотонной шкалы.
_Избегать_: clock watchdog

**PHC**:
Аппаратные часы PTP, принадлежащие сетевому интерфейсу; когда присутствуют, публикуются как обычный device domain со своей измеренной картой.
_Избегать_: hardware clock

### Транспорт

**Node** (узел):
Членство процесса в транспорте; каждый порт (publisher, subscriber, client, server, event и field endpoint) создаётся через него.
_Избегать_: context, participant

**Service** (сервис):
Именованный транспортный endpoint, идентифицируемый `ServiceName`; producers и consumers встречаются по имени, а не по адресу.
_Избегать_: topic, channel
_Спорное_: «service» также называет демон («log service») и recovery endpoint; на транспорте это всегда `ServiceName`.

**Publisher / Subscriber** (публикатор / подписчик):
Два конца publish-subscribe: publisher пишет payload на месте в shared memory, subscriber читает те же байты как read-only view.
_Избегать_: writer, reader
_Спорное_: «publisher» также используется для time-base publisher, claim publisher и state Field writer.

**Sample** (сэмпл):
Read-only view подписчика на один опубликованный payload; аналог продюсера — mutable loan, который пишется перед отправкой.
_Избегать_: message, packet
_Спорное_: «sample» также называет измерение в chrono и metrics; на транспорте это zero-copy view.

**Field**:
Одноместная ячейка shared memory, всегда хранящая последнее значение, так что поздний читатель видит текущее состояние без request-response round trip.
_Избегать_: variable, blackboard
_Спорное_: recorder datasets и metrics snapshots тоже говорят о fields, имея в виду именованные члены значения.

**Event** (событие):
Транспортное уведомление с id, доставляемое 1:N, которое будит consumers, не неся payload; hardware-originated events могут нести дополнительную метадату.
_Избегать_: signal, notification
_Спорное_: `DiagnosticEvent`, `SecurityEvent` и process-lifecycle events — структурированные отчёты, а не transport events.

**Event channel** (событийный канал):
Сконфигурированный event service, связывающий producer с его consumers, включая notification options; не создаёт transport service, пока не открыт порт.
_Избегать_: topic

**Waitset**:
Мультиплексор, который ждёт несколько transport endpoints сразу и сообщает, какие стали готовы.
_Избегать_: poller, selector

**Request-response** (запрос-ответ):
Коррелированный шаблон вызова: client отправляет request и получает один response от server, с максимум одним pending response на client.
_Избегать_: RPC, command

**Loss** (потеря):
Обнаруженный разрыв в transport sequence, сообщаемый с причиной, а не молча пропускаемый.
_Избегать_: drop

**Publish outcome** (результат публикации):
Более тонкий результат успешной отправки: доставлено с wake-up или принято без него.
_Избегать_: status

**Message contract** (контракт сообщения):
Путь payload'а фиксированного размера: payload trivially copyable и pointer-free — именно это делает zero-copy transport возможным.
_Избегать_: serializable payload, POD

**Variable-size payload** (payload переменного размера):
Bounded publish-subscribe sample, у которого длина в байтах передаётся вместе с ним: publisher объявляет `max_payload_bytes`, а subscriber получает ровно байты sample'а. Используется для больших или сжатых потоков, например видео-кадров.
_Избегать_: dynamic payload, resizable message

**Video drain** (видео-drain):
Путь recorder'а, который подписывается на настроенные видео-топики как на `com` variable-size payload'ы, разбирает заголовок каждого кадра и пишет битстрим в `.nxvid`.
_Избегать_: video push, encoder callback

**Named video stream** (именованный видео-поток):
Видео-поток с объявленным producer'ом именем `safe_id` (`[A-Za-z0-9._-]`, непустым, без `..`, ограниченным), который публикуется на собственном сервисе `Nexigen/<run_id>/Video/<stream_name>` и повторяется в per-epoch descriptor'е `VideoStreamConfig`.
_Избегать_: video channel, camera id

**Stream registry** (реестр потоков):
Упорядоченный live+offline инвентарь viewer'а: live-записи истекают по TTL после последнего анонса, offline-записи живут, пока открыта сессия, а display-алиасы разрешаются в wire-имена.
_Избегать_: stream cache, camera list

**Latest-frame hand-off** (hand-off последнего кадра):
Wait-free single-producer/single-consumer путь, который переносит только слот с самым свежим декодированным кадром из capture/decode в render; перезаписанные кадры считаются drops, поэтому медленный consumer виден, а не блокирует источник.
_Избегать_: frame queue, double buffer

**ECO mode** (режим ECO):
Пониженная частота отрисовки viewer'а (15 fps по умолчанию), включаемая, когда sampled CPU или входящий rate превышает настроенный предел, и снимаемая с гистерезисом при падении давления.
_Избегать_: throttle, low-power mode

**Schema announcer** (анонсер схемы):
Компонент, принадлежащий producer'у, который открывает run-scoped сервис `Nexigen/<run_id>/Schema` и периодически повторно анонсирует descriptor одного payload-типа, чтобы поздно стартовавший recorder узнал раскладку без handshake. Он payload-type-agnostic: принимает descriptor, а не тип payload'а.
_Избегать_: schema publisher (это только worker периодического повторного анонса), schema registry

### Wire-словарь

**Wire** (проводной словарь):
Модуль ранга 1 (`nexigen::wire`, цель `nexigen_wire`), владеющий чистыми wire-значениями, общими для протокольного модуля, транспортных адаптеров и инструментов, — начиная с CAN-словаря (`nexigen::wire::can`: `CanMessage`, `CanMessageBatch`, `CanChannelStatus`, enum'ы, флаги и event codes). Зависит только от `core`, не содержит телеметрии и сохраняет бинарную раскладку и исторические строки `IOX2_TYPE_NAME`. Граница: `com` отвечает за транспорт, `wire` — за проводной формат шины, `hw` — за драйверы, конфигурацию каналов, кольца/фильтры и транспортные адаптеры.
_Избегать_: communication module, hw can model

### CANopen

**PDO configuration tracker** (трекер конфигурации PDO):
Объект ядра, который интерпретирует успешные SDO-записи в объекты маппинга и коммуникации PDO и хранит активные маппинги, COB-ID и эпоху одного узла.
_Избегать_: runtime, decoder, remapper
_Спорное_: «runtime» также называет per-node состояние декодирования decode-слоя (`CoNodeRuntime`) — кольцо прошлых конфигураций, а не сам трекер.

**Configuration epoch** (эпоха конфигурации):
Монотонный счётчик, увеличиваемый каждой успешной записью конфигурации PDO, так что записанный кадр называет конфигурацию, активную в момент захвата.
_Избегать_: version, generation

**Passive monitor** (пассивный монитор):
Объект ядра, который потребляет CAN-кадры в порядке поступления, разрешает маршруты, собирает SDO, применяет завершённые записи к конфигурации PDO и возвращает один структурированный результат на кадр, не владея транспортом, потоком или телеметрией.
_Избегать_: decoder, parser, runtime

**Decode layer** (слой декодирования):
Переиспользуемый слой композиции модуля canopen (`nexigen::canopen::decode`, цель `nexigen_canopen_decode`): модель декодированного кадра (`CoDecoded`), декодеры SDO/PDO/NMT/EMCY, реестр узлов, перестройка COB-ID router'а и EDS-кэш. Зависит только от `canopen`, `wire` и `core`, поэтому CLI или демон декодирует кадры без viewer'а.
_Избегать_: viewer decoder, canview canopen

**Decode binding** (привязка декодирования):
Одна пара `--eds <channel>:<node>:<path>`, связывающая канал монитора и узел CANopen с одним EDS-словарём; монитор разрешает и валидирует её до открытия шины.
_Избегать_: EDS config, node config

### Доставка телеметрии

**Telemetry** (телеметрия):
Четыре потока, которые эмитит приложение — logs, metrics, traces и recorded transport events — в отличие от diagnostics, которые сообщают состояние самой телеметрической машинерии.
_Избегать_: observability
_Спорное_: «diagnostics» не является синонимом telemetry в этой платформе.

**Record** (запись):
Неизменяемое значение фиксированного размера, произведённое в источнике и удерживаемое в in-process buffer.
_Избегать_: event, entry
_Спорное_: также сохранённая строка recorder; квалификатор (`LogRecord`, `MetricRecord`, `SpanRecord`, recorder record) решает, какая именно.

**Frame** (кадр):
Кросс-процессное зеркало Record: закодированное, pointer-free и отправленное через transport демону или рекордеру.
_Избегать_: packet, message

**Snapshot** (снимок):
Неизменяемая копия состояния, снятая в один instant.
_Спорное_: слово называет четыре несвязанных артефакта — chrono 1 Hz service snapshot внутри published base, metric snapshot (один instrument на harvest), persisted trace artifact trace daemon (также dump) и tree read model хаба. Всегда уточняйте, какой именно.

**Sink** (сток):
Потребитель готовой телеметрии, живущий в эмитящем процессе (console, file, transport или composite из нескольких).
_Избегать_: target, output
_Спорное_: четыре несвязанных семейства контрактов используют имя — log sinks, metric sinks, trace sinks и chrono offset sink; они разделяют форму жизненного цикла, а не payload.

**Batch boundary** (граница батча):
Необязательная точка `on_batch_end()`, которую logging-воркер сигнализирует после непустого bounded-дренажа и после shutdown-дренажа, чтобы sink мог амортизировать запись готовых строк или event-уведомления.
_Избегать_: flush point, checkpoint

**Binding** (привязка):
Не владеющая, type-erased ссылка, соединяющая producer с sink или logger и не должна переживать его.
_Избегать_: hook, callback
_Спорное_: SM также привязывает Function Groups к applications, а time base публикует binding coefficients; это разные отношения.

**Session** (сессия):
Один ограниченный период работы, владеющий ресурсом на своё время.
_Спорное_: recorder session — артефакт (один набор файлов с коррелированным timeline); trace-daemon session — время жизни процесса демона. Никогда не предполагайте, какой именно.

**Worker** (воркер):
Фоновый поток, которым владеет компонент, чтобы дрейнть или публиковать по каденции.
_Спорное_: generic `WorkerThread`, chrono `ChronoWorker`, logging worker, metrics harvester и tracing consumer — все «workers» с разными обязанностями.

**Harvester** (харвестер):
Метрик-сайд воркер, который периодически превращает состояние инструментов в batch и передаёт его sinks.
_Избегать_: collector, aggregator

**Quiescence** (квиесценция):
Контракт логирования: логгер перестаёт принимать записи, дрейнит уже поставленное продюсерами и только затем сообщает о завершении shutdown.
_Избегать_: flush, drain (оба — шаги внутри quiescence)

**Dropped stats** (статистика потерь):
Подсчитанные и отчётные потери телеметрического потока (полные rings, отброшенные batches, подавленные строки), чтобы разрыв никогда не был молчаливым.
_Избегать_: drops, errors

**Overflow policy** (политика переполнения):
Что жертвует ограниченный logging buffer при заполнении — входящую запись или самую старую непрочитанную.
_Избегать_: drop policy
_Спорное_: transport overflow по дизайну non-blocking и сообщает loss вместо выбора жертвы; именованный `OverflowPolicy` принадлежит logging.

### Логирование

**Logger** (логгер):
Application-facing sink `LogRecord`: console, file, transport (iceoryx2), composite или no-op.
_Избегать_: log, output

**`LogRecord`**:
Одно структурированное log event в источнике: level, source location, format string и его типизированные аргументы, хранимые без аллокации.
_Избегать_: log line, message

**Log frame** (кадр лога):
Фиксированный wire envelope, несущий `LogRecord` демону логов; демон рендерит финальную строку.
_Избегать_: packet

**Log level** (уровень логирования):
Словарь важности, общий для records, filters и settings.
_Избегать_: verbosity

**Rotation schedule** (расписание ротации):
Политика, которая закрывает log file и открывает следующий: по истёкшему периоду, по размеру или обоим.
_Избегать_: rollover

**Spam protection** (защита от спама):
Подавление повторяющихся идентичных записей на вызывающего, с token budget и подсчитанной сводкой вместо потопа.
_Избегать_: rate limit, dedup

**Log daemon** (демон логов):
`nexigen-logd`, центральный процесс, который подписывается на log frames, рендерит финальную JSON-строку и владеет ротацией и disk I/O.
_Избегать_: log server

**Flush diagnostic** (диагностика барьера):
Причина последней попытки, которую `flush_diagnostic()` отдаёт у асинхронных логгеров — not initialized, busy, timeout или `ErrorCode` стока; очищается следующим успешным flush.
_Избегать_: flush error, flush status

**Logger policy config** (`LoggerPolicyConfig`):
Общая вложенная неизменяемая политика конструирования (`initial_level()`, `worker_poll_interval_us()`, `spam_protection()`), которую компонует каждый асинхронный конфиг логгера через вложенный `Builder`, статические `from_json`/`to_json` и `with_*`-хелперы.
_Избегать_: flat logger fields

**File log policy** (`FileLogPolicy`):
Вложенная политика файлового логгера, объединяющая `rotation`, `max_file_size_bytes`, `max_files` и `max_total_bytes`, доступная через `ValidatedFileLoggerConfig::file()` и настраиваемая вложенным `Builder`.
_Избегать_: retention members

**Config API registry**:
`quality/config-api.tsv` (`# config_api 3`) — единый строгий реестр публичной поверхности конфигов: validated-конфиги и их `Builder`, неизменяемые policy-значения, неизменяемые снимки loader-результатов и точные методы builder с модулем, заголовком, ролью и ADR; проверяется `cmake/check_config_api.py` (`MODULE_RULES`, извлечение вложенных builder'ов, проверки неизменяемости и запрет старых member-строк/сырых API/шимов, ADR 0120/0121).

**Политика ёмкостей метрик** (`MetricCapacityConfig`): неизменяемое сгруппированное значение восьми ёмкостей с read-only accessor'ами `max_meters()` … `max_observable_counters()`, вложенным `Builder`, статическими `from_json`/`to_json` и `with_*`-хелперами, настраиваемое в `ValidatedMetricProviderConfig::Builder` и доступное через `capacity()`; плоские JSON-ключи `max_*` остаются совместимыми (ADR 0115/0121).

**Валидированные конфиги метрик** (`ValidatedMetricProviderConfig`, `ValidatedMetricDaemonConfig`, `ValidatedIceoryx2MetricSinkConfig`): неизменяемые значения с приватным хранилищем, создаваемые через вложенные `Builder`, валидированный `from_json` или фабрику настроек `make_validated_metric_provider_config` из `src/metrics/metric_config_validation.hpp`; потребляются `MetricProvider`, `Iceoryx2MetricSink` и `nexigen-metricsd`. Бывшие сырые DTO и перегрузки удалены (ADR 0115/0120).

**Схемы конфигов метрик**: зарегистрированные JSON-диалекты `metric-provider-config`, `metric-daemon-config` и `iceoryx2-metric-sink-config` с golden-примерами, профилями `partial`, сгенерированными валидаторами в `src/metrics/generated/json_schema_validation.hpp`, покрытием полей и conformance/parity тестами (ADR 0115).

**Валидированные конфиги трассировки** (`ValidatedTracerProviderConfig`, `ValidatedTraceDaemonConfig`, `ValidatedIceoryx2TraceSinkConfig`): неизменяемые значения с приватным хранилищем, создаваемые через вложенные `Builder`, валидированный `from_json` или фабрику настроек `make_validated_tracer_provider_config` из `src/tracing/tracing_config_validation.hpp`; потребляются `TracerProvider`, `Iceoryx2TraceSink` и `nexigen-traced`. Бывшие сырые DTO и перегрузки удалены (ADR 0116/0120).

**Валидированные конфиги chrono** (`ValidatedProviderConfig`, `ValidatedTimeBaseDaemonConfig`): неизменяемые значения с приватным хранилищем, создаваемые через вложенные `Builder`, валидированный `from_json`, `load_validated_time_base_daemon_config` или фабрику `make_validated_provider_config` из `src/chrono/chrono_config_validation.hpp`; вложенный `HardwareDomainConfig` валидируется и копируется вместе с родительским конфигом демона; потребляются `Provider`, `TimeBasePublisher` и `nexigen-chronod`. Бывшие сырые DTO и перегрузки удалены (ADR 0117/0120).

**Валидированные настройки приложения и надзора** (`ValidatedAppSettings`, `ValidatedSupervisionSettings`): неизменяемые значения с приватным хранилищем, создаваемые через вложенные `Builder`, валидированный `from_json` или `make_validated_app_settings`/`make_validated_supervision_settings` и строгие обёртки `load_validated_app_settings`/`load_validated_supervision_settings` поверх сохранённых best-effort загрузчиков; потребляются в `resolve_supervision_channels` и старте `Application`/`ApplicationSupervision`/`TelemetryCore`; best-effort loader DTO остаются, документированные перегрузки `initialize(const Settings&)` валидируют внутри, а `suite_telemetry_profile` сохраняет best-effort исключение (ADR 0119/0120).

**Валидированный конфиг spool** (`ValidatedTelemetrySpoolConfig`): неизменяемое значение с приватным хранилищем, создаваемое через вложенный `Builder` или валидированный `from_json` из `src/com/telemetry_spool_config_validation.hpp`; потребляется `TelemetrySpool::open` и вызывающими spool. Бывшие сырой `TelemetrySpoolConfig` DTO и сырая перегрузка открытия удалены (ADR 0118/0120). `telemetry-spool-config` — зарегистрированная структурная JSON-схема (ADR 0118).

**Схемы конфигов трассировки**: зарегистрированные JSON-диалекты `tracer-provider-config`, `trace-daemon-config` и `iceoryx2-trace-sink-config` с golden-примерами, профилями `partial`, сгенерированными валидаторами в `src/tracing/generated/json_schema_validation.hpp`, покрытием полей и conformance/parity тестами (ADR 0116).

**Validated logger config**: `ValidatedFileLoggerConfig`, `ValidatedConsoleLoggerConfig`, `ValidatedIceoryx2LoggerConfig` и `ValidatedLogDaemonConfig` — неизменяемые значения с приватным хранилищем, создаваемые через вложенные `Builder`, валидированный `from_json` или фабрики `make_validated_*_config` из единого приватного блока инвариантов `src/logging/logger_config_validation.hpp`; потребляются перегрузками `initialize(const Validated*Config&)` логгеров и демона (сохранённые `initialize(const Settings&)` convenience-перегрузки валидируют внутри через фабрики). Бывшие сырые DTO и перегрузки удалены (ADR 0113/0120).
_Избегать_: config allowlist

### Метрики

**Meter** (измеритель):
Handle на компонент, который создаёт instruments и несёт producer identity, используемую в каждой метрике, которую он сообщает.
_Избегать_: registry, factory

**Instrument** (инструмент):
Один измеримый объект, принадлежащий meter — counter, gauge, state gauge, observable counter, explicit или exponential histogram, descriptive statistics.
_Избегать_: metric
_Спорное_: metric — это сообщаемая identity плюс значение; instrument — то, в что пишут.

**Metric identity** (идентичность метрики):
Стабильный ключ сообщаемой метрики: владеющий meter (application), name, unit и bounded канонические labels; уникальность — `(meter_name, metric_name, labels)`.
_Избегать_: key, label set (метки — bounded измерения внутри идентичности)

**Metric labels** (метки метрики):
`contracts::MetricLabels`: до 8 отсортированных уникальных пар key/value (key ≤ 15, value ≤ 127 байт); зарезервированные канонические ключи `app`, `meter`, `metric`, `version`, `pid`, `unit` запрещены.
_Избегать_: tags, Prometheus labels

**ObservableCounter**:
Инструмент абсолютных наблюдений для `uint64_t`/`double` sampler/probe; `observe(value)` заменяет текущее значение и отдаёт `MetricKind::ObservableCounter` с cumulative семантикой.

**Metric gap metadata** (gap-метаданные метрики):
`MetricValidity` (`Valid`/`Gap`/`Unavailable`) и `MetricGapReason` плюс `gap_start_ns`, `gap_end_ns`, `lost_count` в `MetricRecord`; gap-записи сохраняют identity/labels и не подменяют значение нулём.

**Statistics last value** (последнее значение статистики):
`StatisticsSnapshot::last_value` — последний принятый конечный sample: `Cumulative` его хранит, `ResetOnRead` сбрасывает с окном, в `MultiThreaded` действует документированная аппроксимация по порядку слотов.

**Metric snapshot** (снимок метрики):
Значение одного instrument на момент harvest, с kind-specific payload и политиками, с которыми instrument был создан.
_Избегать_: sample, reading

**Metric batch** (батч метрик):
Набор metric snapshots, произведённых одним harvest, переданный sinks как единый bounded view.
_Избегать_: buffer, chunk

**Supervisor tick jitter** (джиттер тика супервизора):
Длительность обслуживания тика супервизора в микросекундах, сообщаемая как `exec.supervisor.tick_jitter_us` — `MultiThreaded`/`Readable`/`Cumulative` `ExplicitBucketHistogram` (p99.9, unit `us`), единственным владельцем которого является `exec`/`nexigen_exec_supervision` на meter `exec`/`1.0.0`; записывается wait-free на каждом тике и не дублируется `com` или `logging`.
_Избегать_: tick counter, duplicate exec tick metric

**Access / concurrency / reset policy** (политики доступа / конкурентности / сброса):
Compile-time свойства instrument: могут ли читатели его наблюдать, пишут ли в него несколько потоков и сбрасывает ли чтение накопленное окно.
_Избегать_: mode, flags

**Metrics daemon** (демон метрик):
`nexigen-metricsd`, центральный процесс, который подписывается на поток `MetricFrame` и пишет ограниченную квотой JSON-lines историю для платформенного обозревателя.
_Избегать_: aggregator

### Трассировка

**Trace** (трасса):
Одно причинно связанное дерево spans, идентифицируемое trace id, который путешествует с исходящими сообщениями.
_Избегать_: transaction

**Span** (спан):
Одна измеряемая операция внутри trace, с kind, status, attributes и parent; записывается один раз при старте и завершается один раз.
_Избегать_: segment, operation

**Scoped span** (scoped-спан):
RAII-гард, который владеет активным span и завершает его ровно один раз при выходе из scope, если не завершён явно.
_Избегать_: span guard

**Trace header** (заголовок трассы):
Фиксированное значение, прикреплённое к исходящему сообщению, которое связывает его с текущей trace и активным span и несёт publisher sequence.
_Избегать_: context header

**Sampling decision** (решение о сэмплировании):
Выбор на span — отбросить его или записать и сэмплировать, сделанный один раз при старте span.
_Избегать_: filter
_Спорное_: «sampling» также называет clock sampling в chrono и metric harvesting в metrics; только tracing решает sampling decision.

**Span frame** (кадр спана):
Кросс-процессное зеркало span record: те же данные с хэшами вместо source pointers, плюс publisher identity и format version.
_Избегать_: span record (это in-process значение)

**Trace daemon** (демон трассировки):
`nexigen-traced`, центральный flight recorder, который сливает span traffic в bounded in-memory ring и сохраняет snapshot только когда health layer сообщает об инциденте.
_Избегать_: collector

**Dump** (дамп):
Сохранённый trace artifact, записанный при срабатывании демона.
_Избегать_: snapshot
_Спорное_: тот же артефакт называют «snapshot» в спецификации trace-daemon и «dump» в конфигурации и failure counters демона; это один и тот же файл.

### Управление здоровьем (PHM)

**PHM**:
Platform Health Management — `nexigen-phmd`, демон, который супервизирует liveness процессов и применяет recovery.
_Избегать_: health monitor, watchdog

**Supervised entity** (наблюдаемая сущность):
Application-side client, через который приложение эмитит checkpoints, health faults и свою identity claim.
_Избегать_: client, agent

**Checkpoint** (контрольная точка):
Сигнал, который приложение эмитит, чтобы доказать конкретное свойство прогресса или порядка; это активация, а не сохранённое состояние.
_Избегать_: marker, save point

**Alive / logical / deadline supervision** (супервизия по живости / логике / дедлайну):
Три контракта liveness: достаточно checkpoints за окно, легальный порядок checkpoints включая fork/join branches, и завершение в дедлайн.
_Избегать_: watchdog, heartbeat

**Supervision status** (статус супервизии):
Агрегированный вердикт одного наблюдаемого процесса после цикла: `Ok`, `Failed` (в пределах допуска), `Expired` (за пределами) или `Exhausted` (попытки recovery исчерпаны).
_Избегать_: health

**Health state** (состояние здоровья):
Уровень, который приложение публикует о себе: `Ok`, `Warning`, `Error`, `Critical`.
_Избегать_: supervision status

**Health channel** (канал здоровья):
Event endpoint, на котором приложение публикует переход health state.
_Избегать_: alert channel

**Claim** (заявка идентичности):
Идентичность, которую приложение публикует о себе (name, process id, user id), чтобы демон мог проверить её по манифесту без handshake.
_Избегать_: registration, handshake

**Fault kind** (вид отказа):
Метка записанного отказа, называющая, какая проверка не прошла, чтобы оператор мог отделить aliveness gap от determinism violation.
_Избегать_: error type

**Security event** (событие безопасности):
Отчёт демона о том, что claim был отвергнут, несущий наблюдённое и заявленное.
_Избегать_: alarm

**Watchdog** (сторожевой таймер):
Аппаратный таймер, который демон кормит, пока все наблюдаемые процессы здоровы; кормление прекращается при expiry или по требованию, так что reset устройства — последнее безопасное действие.
_Избегать_: health check

**Babbling idiot** (болтун):
Процесс, который продолжает общаться после потери права на это; супервизия должна обнаружить это, а не интерпретировать как здоровье.
_Избегать_: spammer

**Recovery** (восстановление):
Эскалация после отказа супервизии: перезапустить процесс, переключить состояние Function Group или вызвать watchdog reset.
_Избегать_: remediation
_Спорное_: SM также имеет error recovery внутри своих state machines, а EM выставляет recovery handler для PHM; это принимающие шаги той же эскалации, а не отдельные концепции.

**Recovery action / reason / outcome** (действие / причина / результат восстановления):
Запрошенная эскалация (`restart process`, `switch state`, `trigger watchdog reset`), почему она запрошена и принял ли адресат, ещё работает или отверг.
_Избегать_: result, reply

**SafeState**:
Зарезервированное аварийное состояние, в которое Function Group переключается, когда локальный restart не может восстановить здоровье.
_Избегать_: emergency mode, fallback

**EM lifecycle** (жизненный цикл EM):
Представление PHM о том, работает ли Execution Manager, чтобы супервизию можно было приостановить на время намеренной остановки, а не сообщать об отказе.
_Избегать_: EM state

**PHM status snapshot** (`PhmStatusSnapshot` / `PhmProcessStatus`):
Выровненный по кэш-линии POD, публикуемый `nexigen-phmd` на `Nexigen/<run_id>/PHM/Status` с heartbeat/временем, watchdog state/feeds и полями процесса: supervision, health, claim, suspension, checkpoint-freshness, fault/recovery и watchdog; TTL 3 с.
_Избегать_: PHM health file, process heartbeat

### Управление состояниями (SM)

**State Manager (SM)** (менеджер состояний, SM):
`nexigen-sm`, процесс, владеющий графами состояний Function Groups, арбитрирующий SetState requests и ведущий transitions через EM.
_Спорное_: аббревиатура пересекается с «state machine» — SM это процесс, LSM — машина состояний внутри него.

**Arbitration** (арбитраж):
Правило, разрешающее конфликтующие SetState requests по requester priority; проигравший request отвергается, а не ставится в очередь.
_Избегать_: conflict resolution

**Requester priority** (приоритет запрашивающего):
Сконфигурированный ранг requester, решающий арбитраж; PHM fault events выше hardware power signals, а diagnostics выше user applications.
_Избегать_: authority level

**Transition** (переход):
Исполнение одного разрешённого перемещения между двумя состояниями Function Group, включая его упорядоченные actions.
_Избегать_: switch, change

**`TransitionResult`**:
Результат попытки перехода: success, rejected by priority, rejected by update in progress, invalid graph edge, timeout или failed action.
_Избегать_: status

**Transition watchdog** (watchdog перехода):
Таймаут, который прерывает transition, не завершившийся в свой бюджет, и сообщает timeout вместо зависания.
_Избегать_: timer

**Trigger (TriggerIn)** (триггер, TriggerIn):
Внешний запрос начать transition с requester identity и priority, отличный от SetState command path.
_Избегать_: command
_Спорное_: tracing также имеет recovery trigger, который дампит spans; только SM-триггер — это TriggerIn request.

**LSM (Lightweight State Machine)** (лёгкая машина состояний):
Декларативный однопоточный интерпретатор таблицы переходов с упорядоченными actions и таблицей error recovery, по одному на Function Group.
_Избегать_: state machine, SM

**LSM action** (действие LSM):
Один side effect в transition: запросить состояние Function Group через EM или опубликовать состояние на state channel.
_Избегать_: step

**Error recovery (LSM)** (восстановление после ошибки, LSM):
Правило на состояние, называющее fallback state и actions, которые выполнить при отказе action; локально для одной группы.
_Избегать_: recovery (зарезервировано за PHM-эскалацией)

**State client** (клиент состояний):
EM-side endpoint, который отвечает на SetState requests, выполняет запрошенный transition и сообщает результат обратно SM.
_Избегать_: state server

**UCM**:
Путь координации single-update: держит один активный update за раз, захватывает предыдущее состояние группы и ведёт `start`, `complete` и `cancel` через EM.
_Избегать_: update manager

**Update** (обновление):
Одно координированное изменение software или state Function Group, идентифицируемое update id и либо активное, либо отсутствующее.
_Избегать_: upgrade, deployment

**State publication** (публикация состояния):
`sm::StatePublication`: единственный `com::Field<SmStatusSnapshot>` на `Nexigen/<run_id>/SM/Status` (standalone `Nexigen/SM/Status`), публикующий состояния групп при изменениях и heartbeat раз в секунду. Старые поля `Nexigen/SM/State/<group>` удалены.
_Избегать_: per-group state field, state broadcast

**SM status snapshot** (`SmStatusSnapshot` / `SmGroupStatus`):
Выровненный по кэш-линии фиксированный POD с owner id, номером heartbeat, отметкой `CLOCK_MONOTONIC_RAW` и до 256 строк групп (ограниченное имя, состояние, время изменения); снимок старше 3 с считается устаревшим.
_Избегать_: state message, state fields

**Suite status snapshot** (`SuiteStatusSnapshot` / `SuiteStatusApp`):
Выровненный по кэш-линии POD, публикуемый EM на `Nexigen/<run_id>/EM/Status`: идентичность suite, состояние, heartbeat/время и до 256 строк приложений (lifecycle, состояние, заявленная фаза, pid/start ticks, попытки/рестарты).
_Избегать_: EM state file, app status list

**Application phase** (`ApplicationPhase` / `ApplicationLifecycleEvent`):
Явный словарь фаз приложения `Created`/`Initializing`/`Initialized`/`Running`/`Terminating`/`Terminated`/`Failed` и его фиксированное событие 192 байта, публикуемое `ApplicationLifecycleReporter` на `Nexigen/<run_id>/EM/State/<app>`; EM остаётся владельцем итогового lifecycle, выхода и рестартов.
_Избегать_: application heartbeat, phase heartbeat

**Root lifecycle** (жизненный цикл RootFG):
Собственная последовательность startup и shutdown SM относительно RootFG, включая readiness report и initial-transition query.
_Избегать_: bootstrap

### Запись и наблюдаемость

**Recorder** (рекордер):
`nexigen-recd`, процесс, который записывает log, metric, trace и event streams сьюта в одну сессию.
_Избегать_: logger, collector

**Session tail** (`SessionTail`):
Ограниченный живой read-only читатель `.nxrec` с `SessionTailConfig`, буферизацией неполного хвоста, обнаружением ротации, проверкой CRC-32C, явными `TailGap` и декодированием встроенных схем; отделён от офлайн `SessionReader`/`nexigen-export`.
_Избегать_: live converter, follow export

**Accounting cgroup**:
Run-scoped cgroup v2 лист `<cgroup_root>/nexigen/<run_id>/<suite_id>/groups/<group>/apps/<app>/<instance>` (или `.../apps/<app>/<instance>`) для каждого приложения suite для учёта CPU/memory/I/O/PSI; ошибка объявленного лимита resource group фатальна, ошибка только accounting деградирует наблюдаемо, очистка удаляет только дерево suite deepest-first.
_Избегать_: resource limit cgroup, global cgroup

**Recorder session** (сессия рекордера):
Один recording artifact: набор segments, manifest и встроенные channel/schema declarations, закрываемый чисто или нет.
_Избегать_: file, capture

**Record shard** (шард записей):
Per-producer ring of framed records, который producer передаёт session writer.
_Избегать_: buffer

**Channel declaration / schema declaration** (объявление канала / схемы):
Метаданные сессии, называющие записанный stream и описывающие его payload schema, чтобы reader мог декодировать сессию без SDK продюсера.
_Избегать_: stream, schema
_Спорное_: transport services и events тоже называют channels; recorder channel — сохранённый stream, а не live endpoint.

**Time-base resolver** (резолвер базы времени):
Export-side lookup, превращающий сохранённый hub instant в UTC из записанной time-base history.
_Избегать_: converter

**Export** (экспорт):
`nexigen-export`, on-demand преобразование записанной сессии в запрошенные выходы; без daemon и follow mode.
_Избегать_: dump, replay

**Hub** (хаб):
`nexigen-hub`, локальная read-only обсерватория, которая обнаруживает run roots и отдаёт их дерево, метаданные и live streams по HTTP.
_Избегать_: dashboard, server

**Discovery** (обнаружение):
Filesystem scan хаба, который перестраивает дерево run roots, suites, instances, attempts и streams и держит его живым.
_Избегать_: indexer, scanner

**Run root** (корень запуска):
Директория, выданная suite execution и которую хаб наблюдает; содержит suite metadata и instance directories.
_Избегать_: run, job, workspace
_Спорное_: «run» в хабе означает этот artifact root, suite-глоссарий избегает «run» для Suite, а application identity использует «run id»; три разные вещи.

**Hub suite / hub instance** (suite / instance в хабе):
Read-only представление Suite или Instance в хабе, производное от тех же метаданных, которые пишет Execution Manager.
_Избегать_: mirror, copy

**Stream** (поток):
Один append-only файл, который хаб tail'ит (application stdout/stderr, metrics, traces, chrono, execution-manager log), экспонируемый со стабильным id и sequence numbers.
_Избегать_: log, feed

**Stream kind** (вид потока):
Классификация потока: `app`, `metrics`, `traces`, `chrono`, `stdout`, `stderr` или `execution_manager`.
_Избегать_: type

**Gap marker** (маркер разрыва):
Явный отчёт хаба о том, что records потеряны (слишком длинная строка отброшена или reader соскочил с bounded ring), с числом пропущенных.
_Избегать_: error, skip

**Telemetry spool** (буфер телеметрии):
Ограниченный файловый кольцевой журнал в `com`, который хранит raw `LogFrame`/`MetricFrame` с исходным `TransportHeader`, пока рекордер недоступен, и воспроизводит их в порядке `spool_seq` после свежего heartbeat `Recording`.
_Избегать_: recorder session, buffer file
_Спорное_: это не `.nxrec`-сессия рекордера; spool — fail-open очередь на стороне эмиттера.

**Recorder status** (статус рекордера):
Фиксированный POD `RecorderStatus`, публикуемый `nexigen-recd` в run-scoped `RecorderStatus`/`RecorderStatusEvent` каждые 500 мс (TTL 2 с) с `RecorderState`, id сессии, stream mask и счётчиками.
_Избегать_: readiness, health event

**SecurityEvent schema** (схема SecurityEvent):
Descriptor раскладки `nexigen.pod.v1` (`nexigen.phm.SecurityEvent`), анонсируемый в run-scoped канале `Schema` перед публикацией типизированных `SecurityEvent` в `Events`.
_Избегать_: legacy security service, PHM security channel

**Hub tree** (дерево хаба):
Текущая read model всего, что видит Discovery, перестраиваемая при каждой reconciliation и отдаваемая одним API response.
_Избегать_: index

### Встраивание наблюдаемости

**Observability embedding** (встраивание наблюдаемости):
Паттерн, при котором runtime/service-слой владеет логгером и метром, а data-plane модули остаются свободными от телеметрии и возвращают структурированные результаты.
_Избегать_: instrumentation, telemetry layer

**Observability scenario (`OBS-*`)** (сценарий наблюдаемости):
Именованный переиспользуемый паттерн встраивания телеметрии из `docs/observability-embedding.md`; ревью ссылается на имя вместо пересказа паттерна.
_Избегать_: recipe, profile

**Error episode** (эпизод ошибки):
Открытый интервал для ключа ошибки `(domain, node, code)`: от первого появления до `recovery_hold_ms` тишины, с одной записью первого отказа, ограниченными повторами и одной записью восстановления с числом подавленных.
_Избегать_: error storm, error window

**Windowed summary** (оконная сводка):
Периодическая cold-path запись на домен, агрегирующая ошибки, подавленные occurrence'ы и восстановления с прошлой сводки; выводится только после активности и затем сбрасывает окно.
_Избегать_: error rollup, periodic log

**`OBS-BOOT`**:
Bootstrap-диагностика до появления логгера: ограниченные строки в `stderr` плюс структурированная ошибка.
_Избегать_: early logging

**`OBS-COLD`**:
Подробный журнал жизненного цикла, конфигурации и загрузки EDS/DCF; диагностика парсера ограничена `max_cold_diagnostics` с трейлером числа пропущенных.
_Избегать_: verbose logging

**`OBS-EDGE`**:
Одна запись на значимый переход: смена состояния, первая ошибка эпизода, смена кода ошибки или восстановление. Никогда одна запись на каждое наблюдение.
_Избегать_: event logging

**`OBS-HOT-ERR`**:
Ограниченное hot-path событие ошибки: сначала пишется метрика, затем порог логгера и фиксированный error gate решают, будет ли запись.
_Избегать_: error log, hot logging

**`OBS-HOT-MET`**:
Metrics-first hot path: кэшированные указатели `MultiThreaded` инструментов обновляются покадрово без поиска имён, аллокаций, форматирования и блокировок.
_Избегать_: counters, stats

**`OBS-SUM`**:
Оконная cold-path сводка: одна периодическая запись на активный домен/скоуп, агрегирующая подавленное на hot path.
_Избегать_: rollup, report

**`OBS-SNAP`**:
Pull-based диагностический снимок: on-demand cold-path значение или harvest-вызов, фиксирующий текущее состояние для диагностического endpoint или теста.
_Избегать_: dump, probe

**`OBS-SPAN`**:
Низкочастотный span транзакции: один `ScopedSpan` вокруг транзакции (загрузка EDS, SDO-транзакция, сэмплированный PDO-цикл), никогда не на каждый кадр.
_Избегать_: per-frame trace

### Диагностика

**Stopwatch** (секундомер):
Cold-path handle измерения, который записывает именованные laps и выводит count, min/max/mean и текущее run state.
_Избегать_: timer, profiler

**Lap** (круг):
Один именованный интервал, записанный stopwatch, с start, duration и description.
_Избегать_: split, mark

**Scoped stopwatch** (scoped-секундомер):
RAII-форма stopwatch, измеряющая ровно один scope.
_Избегать_: timer guard

**Diagnostic event** (диагностическое событие):
Структурированный pointer-free отчёт телеметрической подсистемы о своём жизненном цикле или runtime state (initialized, degraded, conflict), доставляемый через diagnostic binding.
_Избегать_: log record, telemetry event

**Diagnostic binding** (диагностическая привязка):
Type-erased logger reference, которую provider связывает один раз в configuration mode, чтобы получать diagnostic events.
_Избегать_: callback, hook

**Diagnostic source / kind** (источник / вид диагностики):
Какая подсистема произвела diagnostic event и какой класс события это.
_Избегать_: origin, category

### Синхронизация (synchro)

**Sync generator / consumer** (генератор / потребитель синхронизации):
Два конца phase-aligned periodic activation: generator публикует одно event на grid cycle без накопленного drift, consumer валидирует и диспетчеризует его.
_Избегать_: publisher, subscriber
_Спорное_: «sync» здесь означает синхронизацию расписания, а не mutex или atomic.

**Schedule (grid)** (расписание, сетка):
Детерминированная раскладка циклов — period, phase и alignment — определяющая, когда каждая activation должна произойти.
_Избегать_: timer, clock

**Start mode** (режим старта):
Как выбирается первый цикл: `NextCycle` ждёт следующей grid boundary, `AtTarget` соблюдает явную цель с учётом past-target policy.
_Избегать_: start policy

**Past-target policy** (политика прошлой цели):
Что делать, когда явная start target лежит в прошлом: отвергнуть старт или молча realign на следующий цикл.
_Избегать_: catch-up

**Late-event policy** (политика опоздавших событий):
Что consumer делает с event, пришедшим после дедлайна: отбросить и посчитать или доставить с флагом late.
_Избегать_: drop policy

**`SyncState`**:
Жизненный цикл endpoint: `Stopped`, `WaitingForStart`, `Running`, `Faulted`.
_Избегать_: status

### Слои модулей

**Contracts module** (модуль общих контрактов):
Header-only модуль ранга 3 `nexigen::contracts` (`include/nexigen/contracts/`), который владеет plain payload'ами состояний, recovery, групп и триггеров, отправляемыми более чем одним из `exec`, `sm`, `phm`, `app` и `tracing`.
_Избегать_: shared types, common module

**Runtime module** (модуль исполнения):
STATIC-модуль ранга 1 `nexigen::runtime` (`include/nexigen/runtime/`, `src/runtime/`), который владеет примитивами потоков, worker'ов, shard-пула, SPSC-ring'ов и affinity. Все типы объявлены в `nexigen::runtime` (подпространства `affinity`, `thread_management_detail`, `settings_io`); в `nexigen::core` остаются только таблицы `EnumTraits`. Он зависит только от `core`; runtime-заголовок свободен от JSON, поэтому JSON и `std::formatter` живут в companion-заголовках `_json`/`_format`, а нешаблонные определения компилируются (ADR 0024, ADR 0026).
_Избегать_: core primitives, threading module

**JSON-free runtime header** (runtime-заголовок без JSON):
Заголовок `runtime`, который потребитель включает без разбора `nlohmann/json` (`runtime/worker_thread.hpp`, `runtime/thread_management.hpp`, `runtime/spsc_ring_buffer.hpp`, `runtime/shard_pool.hpp`, `runtime/worker_tuning.hpp`). JSON-форма runtime-типа — в соответствующем `_json`-заголовке.
_Избегать_: runtime JSON header, plain header

**Rank** (ранг):
Целочисленная позиция модуля в `cmake/layering.tsv`. Файл в `include/` или `src/` может включать только свой модуль и модули строго меньшего ранга; включение модуля того же ранга — нарушение.
_Избегать_: layer level, tier

**Shim header** (форвардинг-заголовок):
Заголовок на старом пути, всё содержимое которого — маркер `// nexigen-shim: forwards to <header>`, форвардящий include и `using`-алиасы. Shim — записанная и датированная мера совместимости: он существует только для пути, который выставил тегированный релиз, требует строки в `quality/shim-budget.tsv` и удаляется после следующего релиза. Сейчас shim'ов нет; код репозитория использует новые пути.
_Избегать_: forwarding header, alias header

**Shim budget** (бюджет shim'ов):
`quality/shim-budget.tsv` — число помеченных shim-заголовков по модулям с deadline и причиной. Число только сокращается: модуль выше строки, непонижённая строка после удаления или ненулевая строка с истёкшим deadline валят гейт слоёв.
_Избегать_: shim allowlist, compatibility quota

**Tidy baseline** (baseline clang-tidy):
`cmake/tidy-baseline.tsv` — датированный, только сокращающийся список принятых замечаний clang-tidy, по одной строке `(path, check)` с количеством. `count` — число различных мест `(path, line, check)` в файле; замечание в заголовке, повторённое множеством TU, считается один раз. Больше замечаний, чем принято, меньше замечаний, чем принято, строка без замечания и строка с истёкшим deadline валят гейт. Версия анализатора закреплена в `cmake/tidy-toolchain.txt`.
_Avoid_: ignore-список tidy, подавление предупреждений

**Tidy pin** (закрепление анализатора):
Единственный пакет `clang-tidy` и строка `--version` из `cmake/tidy-toolchain.txt` (`clang-tidy 19.1.0.1`, `LLVM version 19.1.0`). `cmake/check_tidy.py` падает до анализа, если запущенный бинарь отличается, и печатает команду установки. PCH, собранный дистрибутивным компилятором, нечитаем для закреплённой vanilla-сборки, поэтому гейт анализирует исходник PCH от CMake, а не его бинарь.
_Avoid_: подсказка о версии анализатора, рекомендация тулчейна

**Layering baseline** (baseline слоёв):
`cmake/layering-baseline.tsv` — датированный список уже существовавших rank- и foreign-`detail`-нарушений и ceilings `core/detail` по модулям, который может только сокращаться. Новое нарушение, устаревшая строка или истёкший deadline валят гейт слоёв.
_Избегать_: ignore list, exceptions file

**Link graph** (граф связей):
Объявленные CMake-связи между целями модулей; отображаются `cmake/link-targets.tsv` и проверяются против графа включений скриптом `cmake/check_link_graph.py`. Каждое межмодульное включение должно быть достижимо объявленной связью нужной видимости, и ни одна связь не может идти вверх или вбок по рангу.
_Избегать_: dependency list, import graph

**Header ownership** (владение заголовком):
Единственная цель и file set, которым принадлежит заголовок из `include/nexigen/`: публичный заголовок входит в `FILE_SET HEADERS` одной цели, `detail/`-заголовок — в private file set или во внутренние источники той же цели. `cmake/check_link_graph.py` отвергает заголовок без владельца, с двумя владельцами или с владельцем из другого модуля, а включение разрешает по цели-владельцу.
_Избегать_: header table, header map

**Viewer layer** (слой viewer'ов):
`tools/viewer-common/` — общий код десктопных viewer'ов: `nexigen_viewer_common` (без GUI: ECO trigger, resource guard, resource mode, дескриптор панели `PaneSpec` и `process_cpu_ns()`) и `nexigen_viewer_common_ui` (тема, splash image и `draw_splash`, собирается только под GUI-гейтом viewer'а). Viewer линкует слой вместо копии; `cmake/check_viewer_duplication.py` валит повторное форканье (ADR 0027, ADR 0056).
_Избегать_: viewer framework, common viewer

**Pane table** (таблица панелей):
Приватная таблица `ui/pane_table.{hpp,cpp}` конкретного viewer'а, перечисляющая его фиксированные панели рабочей области в порядке отрисовки поверх общего GUI-free `nexigen::viewer::PaneSpec` и предоставляющая `pane_specs()`/`pane_label()` для фиксированных заголовков окон и имён default dock-раскладки. Динамические per-view окна, модалки/popup'ы и условные вспомогательные панели в таблицу не входят.
_Избегать_: shared pane list, global pane registry

**Golden pane list** (эталонный список панелей):
Headless-тест viewer'а, пинящий точные метки, id и порядок отрисовки `pane_specs()` и проверяющий round-trip `pane_label()` для каждого id и пустой результат для неизвестного id.
_Избегать_: UI snapshot test, pane screenshot

**Module build file** (файл сборки модуля):
`src/<module>/CMakeLists.txt`, который определяет цели модуля, источники, header file sets, include-каталоги, определения, связи и PCH. Корневой `CMakeLists.txt` только настраивает опции, общую options-цель, поиск зависимостей, экспорт пакета и вызовы `add_subdirectory`.
_Избегать_: root build, monolithic CMake

**Primary target** (первичная цель):
Цель модуля, несущая его основную библиотеку и служащая продолжением достижимости для других модулей (`nexigen_recorder`, `nexigen_logging`). **Secondary target** (вторичная цель):
другая цель того же модуля — COM-адаптер, `state_client` или `exec_control`; её связи учитываются для модуля, но другие модули через неё не проходят.
_Избегать_: main target, extra target

**Adapter target** (цель-адаптер):
Вторичная цель, добавляющая опциональную зависимость для части заголовков модуля, например `nexigen_recorder_com` (recorder + com) или `nexigen_logging_com` (logging + com). Она сохраняет первичную цель свободной от опциональной зависимости.
_Избегать_: wrapper target, bridge target

**Public header** (публичный заголовок):
Заголовок из `include/nexigen/<module>/`, который не находится в каталоге `detail/`. Он входит в публичный `FILE_SET HEADERS` одной цели, устанавливается вместе с пакетом и не может включать `detail/`-заголовки своего модуля (`cmake/check_detail_privacy.py`). COM-зависимый заголовок `app`, `contracts` или `exec` публичен только в COM-сборке.
_Избегать_: exposed header, API file

**Detail header** (`detail/`-заголовок):
Заголовок из каталога `detail/` модуля. Он приватный для модуля и для пакета: входит в private file set (или во внутренние источники), и его включают только код самого модуля и его тесты. Он не устанавливается; единственное исключение — шесть задокументированных `app/detail/` definitions-support заголовков (см. **Definitions support**).
_Избегать_: internal header, private include

**Definitions support** (поддержка определений):
Шесть установленных, но непубличных `app/detail/`-заголовков: `application_impl_definitions.hpp`, `application_impl_state.hpp`, `application_instruments_definitions.hpp`, `telemetry_core_impl.hpp`, `policies_impl.hpp` и `iceoryx2_policy_impl.hpp`. `application_impl_state.hpp` несёт `ApplicationImpl<Policy>`, `ApplicationImplState<Policy>` и `ApplicationSupervision`. Translation unit с custom policy включает `application_impl_definitions.hpp` (плюс `application_instruments_definitions.hpp`/`application_events.hpp` только для используемых опциональных возможностей), а потребители, вызывающие хуки политик или сериализующие их, включают `policies_impl.hpp`/`iceoryx2_policy_impl.hpp`; все шесть исключены из публичного набора заголовков и его бюджета.
_Избегать_: definitions unit, definitions library

**Package surface** (поверхность пакета):
Дерево заголовков, которое релиз устанавливает в `<prefix>/include/nexigen/`, — ровно публичные заголовки модулей, собираемых конфигурацией, плюс десять задокументированных definitions-support заголовков (три `both` в обоих режимах COM, семь `com_only` только в COM; шесть из них — `app/detail/` заголовки выше). Каждый установленный публичный заголовок компилируется сам по себе; это проверяют `tests/packaging/public_headers` и `tests/packaging/smoke_test.sh` — по каждому заголовку и для каждой конфигурации сборки.
_Избегать_: installed tree, exported headers

**Demotion** (демоция):
Возврат публичного helper-заголовка в `include/nexigen/<module>/detail/` (или слияние с владельцем), потому что его тип не нужен публичной сигнатуре. Счётчик установленных заголовков падает; hot-path или шаблонный заголовок, который нельзя вынести из строки, вместо этого попадает в `cmake/public-surface.tsv`.
_Избегать_: hiding a header, unexporting

**Public surface budget** (бюджет публичной поверхности):
Shrink-only потолки в `quality/build-budget.tsv` для установленных публичных заголовков (`public_headers`), отношения заголовков к `.cpp` (`header_ratio` — справочное, без датированной цели), доли публичных заголовков, достигающих `nlohmann/json.hpp` (`json_reach_share`), числа публичных заголовков, включающих парсер напрямую (`json_direct_carriers`), и числа публичных заголовков с транзитивным замыканием больше 50 (`header_closure_over_50`), которые проверяет `cmake/check_build_budget.py`. `cmake/measure_header_cost.py` записывает выборочную стоимость включения в `quality/header-cost.tsv` для release bar. Датированные принятые исключения записаны в `cmake/public-surface.tsv`. Текущие потолки: 494 публичных заголовка, 0 `header_closure_over_50` (ADR 0132) и 42 строки в `cmake/header-closure-budget.tsv`.
_Избегать_: header cap, API budget

### Словарь без JSON

**JSON-free vocabulary** (словарь без JSON):
Заголовки, которые hot-path или JSON-независимый translation unit может включить без разбора `nlohmann/json`: `core/error_code.hpp` (`ErrorCode`, `Result`, `Status`, разбор имён) и `core/enum_engine.hpp` (`EnumTraits`, `enum_name`, `enum_value`).
_Избегать_: JSON-less API, plain vocabulary

**Umbrella header** (зонтичный заголовок):
`core/result.hpp`, который включает словарь без JSON, объявляет JSON-пару `ErrorCode` и machinery мандата сериализации. Определение пары компилируется в `nexigen_core`; unit, который форматирует или сериализует `ErrorCode`, включает зонтичный заголовок и линкует модуль.
_Избегать_: main header, aggregate header

**Out-of-line JSON pair** (вынесенная JSON-пара):
Пара `to_json`/`from_json` для нешаблонного типа, объявленная в публичном заголовке через `<nlohmann/json_fwd.hpp>` и определённая в скомпилированном юните модуля — рядом с заголовком (`src/<module>/<type>_json.cpp`) или в группирующем юните (`src/<module>/vocabulary_json.cpp`). Паттерн введён для `core` в ADR 0031 и обобщён на все модули в ADR 0032. Определение **никогда** не переносится в companion-заголовок `*_json.hpp`, который потребитель обязан включать. Потребитель, который сериализует, включает заголовок и линкует модуль; включение заголовка никогда не тянет парсер. Шаблонная пара остаётся inline и включает парсер явно.
_Избегать_: companion header, split JSON header

**JSON direct carrier** (прямой носитель JSON):
Публичный заголовок, который включает `nlohmann/json.hpp` напрямую. `json_direct_carriers` считает их; конверсия уменьшает счётчик на единицу, тогда как `json_reach_share` (замыкание) меняется ступенями по волнам. Заголовок, который обязан держать парсер — parser helper, загрузчик настроек, `Result<json>` или шаблонная пара — входит в несокращаемый остаток (ADR 0032).
_Избегать_: json header, parser user

**Out-of-line JSON wave** (волна выноса JSON):
Группа модулей, конвертируемая вместе по ADR 0032, упорядоченная по числу конвертируемых пар и измеренной дельте носителей: волна 1 — `exec`, `chrono`, `canopen`; волна 2 — `tracing`, `metrics`, `synchro`, `app`; волна 3 — `hw`, `recorder`, `logging`, `hub`, `phm`, `contracts`; волна 4 — `core`, `sm`, `runtime`, `diagnostics`. Каждая волна опускает оба JSON-потолка в той же смене; числа воспроизводит `cmake/audit_json_carriers.py`.
_Избегать_: batch, sweep

**Light header** (лёгкий заголовок):
Заголовок из `cmake/json-free-headers.txt`, транзитивное замыкание project-include которого никогда не достигает парсера `nlohmann/json.hpp` (forward-объявление `json_fwd` допустимо). Hot-path заголовок включает `error_code.hpp` / `enum_engine.hpp`, а не зонтичный.
_Избегать_: thin header, minimal header

**Header closure budget** (бюджет замыкания заголовка):
Проверяемый потолок транзитивного замыкания project-include публичного фасада из `cmake/header-closure-budget.tsv`, который обеспечивает `cmake/check_header_closure.py`. Сам заголовок не считается.
_Избегать_: include limit, fan-in budget

**Vocabulary group** (группа словаря):
Заголовки `com`, которые несут словарь значений (идентификаторы, исходы, ошибки, метки времени, заголовки) и не могут достигать `iox2/iceoryx2.hpp` или `nlohmann/json.hpp`. Их JSON-пара объявляется через `<nlohmann/json_fwd.hpp>` и определяется в скомпилированном юните `src/com/`; `to_string` и `std::formatter` остаются inline. Группа перечислена в `cmake/com-groups.tsv` и проверяется `cmake/check_com_dependencies.py`.
_Избегать_: plain-header set, DTO layer

**Transport group** (группа транспорта):
Заголовки `com`, которые называют транспорт (publisher, subscriber, event, field, client, server, node, waitset, e2e, video transport), могут его включать, держат тела шаблонов inline и имеют записанный потолок замыкания в `cmake/header-closure-budget.tsv`. Их цена — сам транспорт.
_Избегать_: heavy-header set, IO layer

**Compiled unit** (скомпилированный юнит):
Определение в `src/<module>/` для нешаблонного тела, объявленного в заголовке; для словаря `com` он хранит JSON-пару, диагностику и свободные helper-функции, поэтому consumer translation units больше их не разбирают.
_Избегать_: source blob, implementation file

**Declaration surface** (поверхность объявлений):
Публичный заголовок-фасад, который объявляет тип и его члены и не определяет тело runtime или его состояние; определения живут в `detail/` и скомпилированных юнитах `src/<module>/`.
_Избегать_: interface header, pimpl header

### Словарь ошибок и статусов

**Result** (результат):
Fallible return value платформы: либо значение, либо `ErrorCode`, всегда проверяется ветвлением, никогда вызовом `value()`.
_Избегать_: exception, error

**Status** (статус):
`Result`, не несущий значения — успех или `ErrorCode`.
_Избегать_: state
_Спорное_: «status» также означает сообщаемое состояние (`TimeBaseStatus`, `SupervisionStatus`, suite status, application status); неквалифицированный `core::Status` — всегда результат ошибки.

**Error code** (код ошибки):
Фиксированный словарь причин отказа, общий для всех модулей; значения append-only для ABI-совместимости.
_Избегать_: error kind, error type

### L2 probe и протокол

**L2 probe** (L2-зонд):
Опциональный привилегированный read-only инструмент `nexigen-probe`, собирающий L2-сигналы оборудования/ОС (PMU, resctrl, ограниченный eBPF-учёт, NVMe SMART/admin, поддерживаемые атрибуты GPU) и передающий ограниченные серии/разрывы непривилегированным клиентам по локальному Unix-сокету.
_Избегать_: hardware daemon, privileged collector

**Probe protocol** (протокол зонда):
Версионированный аутентифицированный query-only бинарный локальный IPC-контракт (`tools/probe-protocol`) между `nexigen-probe` и непривилегированными клиентами: фиксированный little-endian framing, ограниченные payload/батчи, сообщения gap/resync/health и read-only запросы интроспекции.
_Избегать_: probe API, sensor RPC

**PMU/resctrl/eBPF accounting** (учёт PMU/resctrl/eBPF):
Ограниченные L2-пути сбора `nexigen-probe`: группы счётчиков `perf_event_open` со масштабированием по enabled/running времени, read-only чтение occupancy/MBM resctrl и opt-in предвыделенные per-cgroup счётчики eBPF для сети/блоков/off-CPU.
_Избегать_: hardware metrics, OS counters

**Offline probe snapshot** (офлайн-снимок зонда):
Ограниченный версионированный файловый формат, атомарно записываемый `nexigen-probe --offline-capture` и проверяемый `--offline-inspect`, переиспользующий точные кодеки серий/разрывов/health протокола с CRC-защищённым 64-байтным заголовком и 16-байтными заголовками записей.
_Избегать_: probe dump file, offline scrape

**Probe introspection / latest-values cache** (интроспекция зонда / кэш последних значений):
Read-only терминальная поверхность запросов (`--status`, `--clients`, `--metrics`, `--values`, `--watch`) на базе принадлежащего диспетчеру ограниченной таблицы последних значений и query-only запросов протокола с курсорной пагинацией, флагами валидности/разрывов и пометкой `self_query`.
_Избегать_: control console, live editor

### Мост метрик

**Metrics bridge** (мост метрик):
Управляемый suite непривилегированный процесс `nexigen-metrics-bridge`, который читает ограниченные L1-факты `/proc`/`/sys` и опциональные L2-батчи зонда, преобразует их в типизированные `MetricFrame` (со статистикой окна, явными разрывами и фиксированными self-метриками `bridge.*`) и публикует в run-scoped сервис `Metrics`, не запуская и не повышая привилегии `nexigen-probe`.
_Избегать_: metrics sidecar, prometheus exporter

**Metrics bridge manifest section** (секция манифеста моста метрик):
Опциональный объект `metrics_bridge` в `SuiteManifest` (`MetricsBridgeConfig`), задающий RootFG-приложение моста, путь probe-сокета/токена, границы `max_series`/интервалов, флаги detail/lifetime и per-role `runtime::ThreadSpec`; отсутствие секции отключает мост.
_Избегать_: bridge config file, probes section

**Bridge fixed inventory (`F_kind`)** (фиксированный инвентарь моста):
Единая constexpr-таблица всегда допускаемых инструментов моста/логгера (`meters=2`, `counters=6`, `gauges=0`, `statistics=0`, `observable_counters=19`, `states=1`), задающая ёмкости `ValidatedMetricProviderConfig` вместе с общим запасом `max_series`.
_Избегать_: static metrics list, fixed capacity

**Bridge lifecycle phases** (фазы жизненного цикла моста):
Явная последовательность `ApplicationLifecycleEvent`, публикуемая `ApplicationLifecycleReporter` моста в `Nexigen/<run_id>/EM/State/<app>` (`Created`, `Initializing`, `Initialized`, `Running`, `Terminating`, best-effort `Terminated`, `Failed`); EM считывает её в снимок статуса suite без гейтинга RootFG и без периодического heartbeat.
_Избегать_: bridge heartbeat, app phase polling

**Bridge PHM health and checkpoint** (PHM-здоровье и checkpoint моста):
Каналы `phm::SupervisedEntity` моста (`Nexigen/<run_id>/PHM/<app_id>` для checkpoint id `1` по фиксированному таймеру 1 Гц и `<checkpoint>/health` для переходов `Ok`/`Warning`/`Error` и обновления на publish-тике), информационные, без стандартного identity claim и без `Critical` в v1.
_Избегать_: PHM safety loop, health heartbeat

**Bridge recorder gating** (гейтинг моста по рекордеру):
Правило EM, по которому опциональный негейтящий RootFG-мост метрик запускается только после свежего `RecorderStatus::Recording` heartbeat (TTL 2 с), иначе остаётся видимо ожидающим и никогда не валит RootFG при сбое или перезапуске моста.
_Избегать_: bridge readiness, mandatory recorder gate

### Наблюдаемость (`nexigen-observe`)

**Host facts** (хост-факты):
Ограниченные read-only значения хоста/оборудования (CPU, память, диски, сеть,
прерывания, thermal/hwmon/питание, EDAC/PCIe AER и инвентаризация), читаемые из
`/proc` и `/sys` общим build-tree-only слоем `tools/host-facts/`
(`nexigen_host_facts`) и отображаемые в bridge-метрики и observe-пути снимка.
_Избегать_: hardware collector, second host collector

**Host-fact registry** (реестр хост-фактов):
Версионированный канонический TSV `quality/host-facts.tsv`, регистрирующий для
каждого хост-факта вид, единицу, источник, отображение в bridge-метрику,
observe-путь, статус и владельца; зарегистрирован как платформенный контракт
`host-facts` и проверяется `cmake/check_host_facts.py` (ADR 0106).
_Избегать_: host metric catalog, host-fact list

**nexigen-observe** (обсерватория `nexigen-observe`):
Read-only Linux/COM-приложение в `tools/nexigen-observe/`, отдающее L1-факты хоста, статусы платформы/suite, планирование, логи, ограниченный live-ring, собственный console ring и offline/snapshot JSON через HTTP/JSON/SSE и встроенный Web UI без control-хэндлов и записей вне настроенного каталога логов.
_Избегать_: hub console, second TSDB, Prometheus exporter

**Liveness source** (источник живости):
Один из независимых входов производной живости: состояние/свежесть EM-снимка, идентичность OS `/proc` `(pid, start_ticks)` и супервизия/здоровье PHM со свежестью checkpoint; источники всегда показываются отдельно.
_Избегать_: application heartbeat, stalled flag

**Derived liveness** (производная живость):
Результат приоритетной таблицы (`alive`, `stale`, `absent`, `unknown`, `conflict`) по отдельным источникам EM, `/proc` и PHM; терминальные состояния EM не считаются работающими, противоречия источников дают `conflict`.
_Избегать_: healthy status, connected state

**Live ring** (живое кольцо):
Ограниченное предвыделенное однописательское in-memory кольцо сэмплов/разрывов/событий (по умолчанию 128 серий × 3600 сэмплов, окно 60 мин), которое после перезапуска пусто и фиксирует явные разрывы `LiveRingOverflow` вместо постоянной БД временных рядов.
_Избегать_: time-series database, persistent metrics store

**Snapshot JSON** (JSON-снимок):
Единый версионированный документ `observe.v1`, который `--snapshot-json` выводит в stdout или в явный `--snapshot-out` вне наблюдаемых run/session каталогов; содержит time base, overview, host, suites, apps и sessions и не открывает listener.
_Избегать_: dump file, export archive

**UTC unresolved** (UTC не разрешён):
Политика отображения времени при потерянной/деградировавшей/устаревшей/недоступной базе времени сервера: UI показывает метку `UTC unresolved`, монотонные `mono_ns`/возрасты и не использует системные часы браузера.
_Избегать_: local time fallback, fabricated UTC

**Observe console ring** (кольцо консоли observe):
Фиксированное 2 MiB `ObserveConsoleRing` из 8 шардов × 256 слотов × 1024 байт с wait-free публикацией по ролям и seqlock-чтением, питающее `/api/v1/observe/logs` и SSE-события `observe_log` с ограниченным UTF-8-усечением и явными разрывами.
_Избегать_: log file tailer, clearable log buffer

## Каталог JSON-схем

Версионированный реестр внешних JSON-контрактов `quality/json-schemas.tsv`
(`# schemas_version 1`, 15 схем после ADR 0109) с файлами JSON Schema 2020-12 в
`schemas/observe/` и `schemas/config/`, golden valid/invalid примерами в
`schemas/examples/` и детерминированным гейтом
`cmake/check_json_schema_compatibility.py`. Ломающее изменение схемы требует
повышения версии и нового accepted ADR с упоминанием схемы и
`json-schema-contracts`; каталог синхронизирован с платформенным контрактом
`json-schema-catalog` (ADR 0107, правило 8.7).

**Соответствие JSON-схемам** (JSON schema conformance):
Исполняемый workflow контрактов схем ADR 0109: детерминированные
build-tree-only C++ дескрипторы и инвентарный манифест под
`tools/json-contracts/`, единый stdlib-движок валидации Python
(`cmake/json_schema_engine.py`), общие Python/C++ parity-фикстуры и
тестовые conformance-пробы реальных production emitters/parsers. Гейт
дрейфа — `cmake/check_json_contract_generated.py`; production-код не зависит
от схем во время выполнения. Платформенный контракт `metrics-bridge-config`
переведён на schema source версии 2 (`"x-nexigen-schema":
"metrics-bridge-config@2"`).
_Избегать_: runtime schema library, hand-written per-schema validator

**Production JSON schema validator** (production-валидатор JSON-схемы):
Приватная генерируемая пара владельца в
`src/<module>/generated/json_schema_validation.{hpp,cpp}` или
`tools/<tool>/src/generated/json_schema_validation.{hpp,cpp}`, которая
проверяет сырой входящий JSON по зарегистрированной `config`-схеме
ограниченной non-throwing функцией `validate_<schema>` до проекции полей
владельцем; declaration-only заголовок и скомпилированный юнит не публичные,
не устанавливаемые и не включаются между модулями (ADR 0110, ADR 0126).
_Избегать_: runtime schema loader, public schema header

**Declaration-only generated header** (генерируемый заголовок только с объявлениями):
Приватный owner-выход `src/<owner>/generated/json_schema_validation.hpp`, содержащий
только include/alias общего runtime, маркеры схем и объявления `validate_*`/
`normalize_*` (без таблиц дескрипторов, `constexpr`, тел функций и токенов
движка), парный скомпилированному юниту и ограниченный 800 строками (ADR 0126).
_Избегать_: table header, inline wrapper header

**Compiled generated schema unit** (скомпилированный генерируемый юнит схем):
Приватный owner-локальный `src/<owner>/generated/json_schema_validation.cpp` с таблицами
дескрипторов `constexpr` и out-of-line определениями валидаторов/нормализаторов
через `nexigen::core::json_schema`; компилируется в существующую цель
владельца, а manifest `# production_descriptors 3` хранит его `source`, общий
потолок — 8 000 строк (ADR 0126).
_Избегать_: per-schema executable, runtime schema object

**Field-coverage manifest** (манифест покрытия полей):
`quality/json-schema-field-coverage.tsv` (`# field_coverage 1`), сопоставляющий
каждый путь свойства каждой зарегистрированной схемы с id проб
`emitter`/`parser`/`parser-partial` из
`tests/contracts/fixtures/field-coverage-probes.tsv`; config-схемы требуют все
три направления, outbound-схемы — emitter-покрытие; контролируется
`cmake/check_json_schema_field_coverage.py` (ADR 0110, ADR 0111).
_Избегать_: handwritten probe list, schema coverage spreadsheet

**Validation profile** (профиль валидации):
Именованная запись `quality/json-schema-profiles.tsv` (`# schema_profiles 1`),
задающая для config-схемы режим `required` (`enforced`/`relaxed`), пути с
разрешённой пустой строкой (`allow_empty`) и пути нижнего регистра
(`lowercase`); профили генерируют
`validate_<schema>_<profile>`/`normalize_<schema>_<profile>` и проверяются
`cmake/check_json_schema_enforcement.py` (`json-schema-enforcement`, ADR 0111).
_Избегать_: parser special-case allow-list, hand-written partial validator

**Structured validation diagnostic** (структурная диагностика валидации):
Ограниченная `SettingsDiagnostic`, записываемая best-effort загрузчиком при
отказе сгенерированного профильного валидатора, с источником,
`failure.path` и сообщением `"schema: " + failure.keyword` без дублирования
legacy-диагностики с тем же путём (ADR 0111).
_Избегать_: discarded validation result, duplicate per-field diagnostic

**Shared JSON-schema runtime** (общий JSON-schema runtime):
Единственный написанный вручную приватный C++ движок валидации, объявленный
как `nexigen::core::json_schema` в существующем
`include/nexigen/core/json_field.hpp` и скомпилированный один раз в
`src/core/json_field.cpp`; сгенерированные owner-заголовки с объявлениями и
парные скомпилированные `json_schema_validation.cpp` юниты делегируют ему
проверки и определения `validate_*`/`normalize_*` (ADR 0123, ADR 0126).
_Избегать_: встроенная копия движка в сгенерированных выходах,
per-module schema runtime

**JSON schema profile contract** (контракт профилей JSON-схем):
Версионированная строка платформенного контракта `json-schema-profiles` для
`quality/json-schema-profiles.tsv` (`# schema_profiles N`, маркер
`schema_profiles N`, accepted ADR); семантическое изменение профилей требует
повышения версии и новой ADR-подкреплённой строки контракта и проходит
baseline-aware ratchet в enforcement-гейте, тогда как понижение версии,
удаление, дрейф маркера и некорректный заголовок закрываются отказом
(ADR 0123).
_Избегать_: неверсионированный реестр профилей, молчаливое изменение
семантики профилей

**Сжатие публичной поверхности.** Сокращение числа установленных публичных заголовков без добавления новых (ADR 0122: 577 -> 500 заголовков, 77 удалений) путём объединения helper/umbrella/frozen value записей и концептов в существующие владеющие заголовки с одновременным ужесточением shrink-only бюджета.

**Списание реестра размера тестов** (test-source size retirement):
Завершающая волна shrink-only бюджета тестовых источников (ADR 0124):
последние девять превышающих порог C++ тестовых файлов разделены по
существующим швам наборов на файлы ≤1 500 строк с сохранением имён CTest,
проверок и привязок `@scenario`, а `cmake/test-size-budget.tsv` переведён в
`# ceiling 0` без строк, тогда как `cmake/check_test_size.py` продолжает
закрывать новые превышения порога и дрейф строк бюджета (ADR 0095, ADR 0096,
ADR 0124).
_Избегать_: повышения порога 1 500 строк, оставления устаревших строк бюджета,
удаления или пропуска тестов ради лимита

**Реестр исправлений архивных фактов** (archive-fact corrections ledger):
Append-only реестр `quality/archive-fact-corrections.tsv`
(`# archive_fact_corrections 1`, 16 колонок
`archive/date/status/successor/reason` + 11 канонических фактов), который
квалифицирует дрейф архивного `expected-facts.tsv` как альтернативу legacy
`amendment.md`; побеждает последняя строка архива, она должна совпадать со
всеми фактическими несовпавшими значениями, а некорректные/устаревшие/
отсутствующие строки закрываются отказом; исторические файлы архива остаются
байт-идентичными (ADR 0127).
_Избегать_: правки архивных `amendment.md` при closeout, JSON-реестр

**Строка closeout-исправления** (closeout correction row):
Одна полная строка снимка текущих фактов, добавляемая
`cmake/record_archive_fact_corrections.py --write --successor SLUG --date
YYYY-MM-DD` для каждого неразрешённого архивного изменения в порядке имени
архива со статусом `accepted`; helper идемпотентен (повторный запуск
добавляет 0 строк) и никогда не изменяет `openspec/changes/archive/`
(ADR 0127).
_Избегать_: частичных строк фактов, правок архива, недетерминированного
closeout

**Модули JSON-contract tooling** (JSON-contract tooling modules):
Ограниченные приватные модули `cmake/json_contract_model.py`,
`json_contract_compiler.py`, `json_contract_render.py` и
`json_contract_guard.py` за CLI-фасадом `cmake/generate_json_schema_contracts.py`
(helper <=600, facade <=200, ациклический DAG); тесты compiled-data разделены
на support/surface/ownership модули <=500 строк (ADR 0127).
_Избегать_: монолитный генератор, один широкий файл тестов compiled-data

**Быстрая архитектурная гигиена** (quick architecture hygiene):
Небольшая сквозная чистка по ADR 0129: единственный владелец `_ident` в
`cmake/json_contract_model.py`, общая fault-инъекция `Chrono_clock_gettime`
в `Timestamp::now()` без публичного тестового глобала, актуальные причины
positive-floor строк риска по scenario map и фактические правки ADR/TODO.
_Избегать_: дублирования generator helpers, публичных тестовых fault-флагов,
устаревших причин `measured 0/` при положительном floor

**Снятие низкорисковых публичных исключений** (low-risk public-surface retirement):
Удаление трёх структурных detail-namespace исключений по ADR 0130:
объявления `com/event_time_source.hpp` вливаются в
`com/event/event_header.hpp`, объявления `com/event_sequence_tracker.hpp` —
в `com/event/event_consumer.hpp`, а `synchro/sync_faults.hpp` переносится в
COM-only `synchro/detail/sync_faults.hpp` как definitions support; при этом
`public_headers` снижается до 497 (497 публичных + 54 detail = 551 всего),
`header_ratio` — до 497/522 = 0.9521072796934866, `public-surface.tsv` — до
трёх строк, `com-groups.tsv` — до 65 строк.
_Избегать_: сохранения публичных declaration-only helper-заголовков, новых
detail-заголовков, повышения потолков публичной поверхности или closures

**Закрытие публичных исключений поверхности** (public-surface exception closure):
Удаление трёх структурных detail-namespace исключений по ADR 0131:
объявления `com/error_mapping.hpp` вливаются в `com/pubsub/error.hpp`,
`core/int128.hpp`/`chrono/domain_map.hpp` консолидируются в
`chrono/domain_coefficient.hpp`, а `core/json_field.hpp` переводит
хелперы/рантайм в именованные пространства
`nexigen::core::json_field`/`nexigen::core::json_schema`; при этом
`public_headers` снижается до 494 (494 публичных + 54 detail = 548 всего),
`header_ratio` — до 494/522 = 0.946360153256705, `public-surface.tsv` — до
нуля строк, `com-groups.tsv` — до 64 строк.
_Избегать_: публичных declaration-only detail-заголовков, новых строк
поверхности и повышения потолков public/closure

**Волна закрытия широких заголовков** (wide header closure wave):
Декомпозиция ADR 0132, закрывшая последние два публичных заголовка с
транзитивным замыканием больше 50: `app/application_events.hpp` (63 → 49) и
`logging/iceoryx2_logger.hpp` (61 → 49) при `app/application.hpp` 24. Она
расширяет существующие forward-блоки `app`, делает
`application_templates.hpp`/`core/settings_diagnostic.hpp` явными include
потребителей и уводит хранилище `ValidatedIceoryx2LoggerConfig`/Builder и
холодные helper-ы за скомпилированные `Impl`/`State`-указатели в существующих
юнитах. Она снижает `header_closure_over_50` до 0/0 и регистрирует оба фасада
на 49 в `cmake/header-closure-budget.tsv` (42 строки) без нового
public/detail-заголовка, юнита, цели, ребра модуля или namespace-исключения.
_Избегать_: повышения бюджетов замыканий, новых support-заголовков фасадов,
оставления транзитивных convenience-include
