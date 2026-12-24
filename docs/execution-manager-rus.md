# ExecutionManager — подробно

`nexigen::exec::ExecutionManager` — stateless-поверхность управления nexigen
Execution Manager. Эта статья — глубокий разбор одного класса: его контракт,
пайплайн `start`, форкаемый супервизор, exec-handshake, защита от переработки
PID и логика `stop`/`status`. За общим обзором namespace (супервизия suite,
Function Groups, состояние) — в `docs/exec.md`.

---

## Контракт в одном абзаце

`ExecutionManager` запускает приложение, форкая **detached supervisor**, который
владеет ребёнком; `start` возвращается, когда pid ребёнка записан в
`resource.json`, а не когда ребёнок завершился. `stop` и `status` адресуют
экземпляр **через его директорию** (`resource.json`/`exit.json`/`/proc`), а не
через внутрипроцессное состояние — так что два процесса `nexigen-exec`
координируют один экземпляр исключительно через файлы. Всё — cold path:
fork/wait/kill и JSON-файловый I/O, никогда не тик приложения, producer,
snapshot или callback стока.

```cpp
// include/nexigen/exec/control/execution_manager.hpp
class ExecutionManager {
public:
    [[nodiscard]] core::Status start(const app::RunIdentity& identity, std::string_view app_name,
                                     const std::vector<std::string>& command,
                                     std::uint64_t timeout_s = 0);
    [[nodiscard]] core::Status start(const app::RunIdentity& identity, std::string_view app_name,
                                     const std::vector<std::string>& command,
                                     std::uint64_t timeout_s, const StartOptions& options);
    [[nodiscard]] core::Status start_suite(const SuiteManifest& manifest, std::string& suite_dir_out);
    [[nodiscard]] core::Status stop(std::string_view instance_dir, std::uint64_t grace_s = 5);
    [[nodiscard]] core::Status status(std::string_view instance_dir, std::string& state) noexcept;
};
```

---

## Пайплайн `start`

Реальная реализация — перегрузка с options; перегрузка с тремя аргументами
пробрасывает пустой `StartOptions`. Пайплайн строгий: валидировать, затем
подготовить, затем форкнуть — и любая ошибка возвращается до любого fork.

```cpp
// src/exec/control/execution_manager.cpp
core::Status ExecutionManager::start(const app::RunIdentity& identity, std::string_view app_name,
                                     const std::vector<std::string>& command,
                                     std::uint64_t timeout_s, const StartOptions& options) {
    if (const core::Status valid = validate_start_request(command, options); !valid) {
        return valid;
    }
    if (const core::Status working = prepare_working_directory(options); !working) {
        return working;
    }

    StartLayout layout;
    if (const core::Status prepared = prepare_instance_layout(identity, app_name, options, layout);
        !prepared) {
        return prepared;
    }
    // ... открыть логи, собрать argv, форкнуть супервизор, прочитать start report
}
```

### Фаза 1 — validate

`validate_start_request` отвергает пустую команду, неверную запись окружения,
выходящий за границы набор CPU и плохую директорию artifact/settings.
Валидация чистая: без I/O, без fork.

### Фаза 2 — рабочая директория и layout

`prepare_working_directory` применяет опциональный `chdir`. Затем
`prepare_instance_layout` делает layout-работу:

1. **Резолв идентичности** — если `instance_dir` пуст, вывести его как
   `<run_dir>/<app_name>/<instance_id>`; убрать хвостовые слэши; валидировать.
2. **Отклонить живой экземпляр** — если `resource.json` есть, а `exit.json`
   нет, директория держит незавершённый запуск, и `start` возвращает `Conflict`
   вместо того, чтобы затереть его:

```cpp
// src/exec/control/execution_manager.cpp
    if (file_exists(resource_path) && !file_exists(out.exit_path)) {
        return std::unexpected(core::ErrorCode::Conflict);
    }
```

3. **Создать layout** — `create_instance_dir` (директория экземпляра и её
   подкаталог `settings/`) плюс директория артефактов, когда runtime-потоки
   переносятся туда.
4. **Резолв путей телеметрии** — куда попадут четыре потока, из явных настроек
   или run identity.
5. **Сгенерировать настройки** — абсолютные пути, чтобы потоки телеметрии и
   логи попадали в известные места под корнем экземпляра.
6. **Предсоздать потоки** — `app.jsonl`, `metrics.jsonl`, `traces.jsonl`
   открываются и закрываются, чтобы их пути существовали.
7. **Сбросить устаревшую exit-запись** — `unlink(exit_path)`, чтобы новый запуск
   вытеснил предыдущую запись о завершении.

### Фаза 3 — launch

`open_start_logs` открывает stdout/stderr ребёнка (откатываясь на `/dev/null`),
`build_argv` добавляет `--app-name` и `--app-id`, а `ResourceMetadata` строится
из резолвнутой идентичности. Затем создаётся **start-report pipe** и форкается
супервизор:

```cpp
// src/exec/control/execution_manager.cpp
    const pid_t supervisor =
        core::fault_injection::fault(core::fault_injection::FaultPoint::ExecutionManager_fork)
            ? -1
            : ::fork();
    if (supervisor < 0) { /* закрыть fd; SystemError */ }
    if (supervisor == 0) {
        static_cast<void>(::close(pipe_fds[0]));
        run_instance_supervisor(context);
    }
    // --- Вызывающая сторона start ---
    static_cast<void>(::close(pipe_fds[1]));
    close_start_fds(stdout_fd, stderr_fd, null_fd);
    return read_start_report(pipe_fds[0], supervisor);
```

Точка fork — это **точка fault injection** (`ExecutionManager_fork`), так что
отказ fork тестируем. Вызывающая сторона блокируется на `read_start_report`,
который возвращает pid ребёнка и статус, как только супервизор их опубликует —
и только тогда `start` сообщает об успехе.

---

## Супервизор

`run_instance_supervisor` исполняется в форкнутом процессе и не возвращается
(выходит изнутри). Он отцепляется (`setsid`), форкает собственно приложение и
ждёт.

```cpp
// src/exec/control/execution_manager.cpp
[[noreturn]] void run_instance_supervisor(SupervisorContext& context) noexcept {
    static_cast<void>(reset_execution_manager_affinity());
    static_cast<void>(::setsid());
    redirect_to_null(context.null_fd);

    int setup_pipe[2]{-1, -1};
    static_cast<void>(setup_exec_pipe(context.report_fd, setup_pipe));

    const pid_t child = ::fork();
    if (child < 0) { /* закрыть; report_supervisor_failure */ }
    if (child == 0) {
        launch_application_child(context, setup_pipe);
    }

    static_cast<void>(::close(setup_pipe[1]));
    const bool failure_reported = await_exec_handshake(setup_pipe[0]);
    close_supervisor_fds(context.null_fd, context.stdout_fd, context.stderr_fd);

    if (failure_reported) {
        static_cast<void>(::kill(-child, SIGKILL));
        reap_child(child);
        report_supervisor_failure(context.report_fd);
    }

    finalize_supervision(context, child);
}
```

Выходной путь супервизора — `finalize_supervision`: он записывает pid ребёнка и
его start-ticks из `/proc/<pid>/stat`, пишет `resource.json`, публикует start
report, затем блокируется в `supervise_child`, пока ребёнок не завершится (или
не сработает idle timeout), вычисляет атрибуцию `TerminatedBy`, пишет
`exit.json` и выходит.

---

## Приложение-ребёнок и exec-handshake

`launch_application_child` — это внук, собственно приложение. Он проходит
строгую последовательность настройки до замены своего образа:

```cpp
// src/exec/control/execution_manager.cpp
[[noreturn]] void launch_application_child(SupervisorContext& context, int setup_pipe[2]) {
    static_cast<void>(::close(context.report_fd));
    static_cast<void>(::close(setup_pipe[0]));
    static_cast<void>(reset_execution_manager_affinity());
    start_child_session(setup_pipe[1]);        // setsid → новая сессия/группа
    redirect_child_stdio(context, setup_pipe[1]); // dup2 null/stdout/stderr
    apply_child_environment(context, setup_pipe[1]); // sched_setaffinity + NEXIGEN_* env
    apply_child_setup(context, setup_pipe[1]);  // cgroup, credentials, capabilities
    exec_child(context, setup_pipe[1]);         // execvp
}
```

`exec_child` вызывает `execvp`; при неудаче пишет статус `4` через setup pipe и
выходит с кодом 127. Pipe — это **exec handshake**, и его устройство — самое
тонкое место:

```cpp
// src/exec/control/execution_manager.cpp
[[nodiscard]] bool await_exec_handshake(int setup_read_fd) noexcept {
    std::int32_t setup_status = 0;
    const bool failure_reported = read_all(setup_read_fd, &setup_status, sizeof(setup_status));
    static_cast<void>(::close(setup_read_fd));
    return failure_reported || setup_status != 0;
}
```

Setup pipe открывается с `O_CLOEXEC`. **Успешный `execvp` закрывает fd ребёнка**
(ядро закрывает close-on-exec дескрипторы), поэтому супервизор читает
**EOF = успех**. Только неудача пишет ненулевой статус через pipe перед смертью.
Коды статуса называют упавший шаг: `1` setsid, `2` affinity, `3` setenv,
`4` exec, `7` setgroups, `8` setgid, `9` setuid, `10` verification,
`11` cgroup (fatal for budgeted joins), `12` capability, `13` accounting-only cgroup degradation (handled as a start flag rather than failure). Поэтому `start` никогда не сообщает об успехе при
неудачном запуске: `resource.json` пишется только *после* handshake.

---

## Якорь идентичности: защита от переработки PID

Самое критичное для безопасности поле — `ResourceMetadata::proc_start_ticks`,
`starttime` из Linux `/proc/<pid>/stat`, читаемый супервизором *пока он владеет
ребёнком*, до записи `resource.json`.

```cpp
// src/exec/control/execution_manager.cpp  (finalize_supervision)
    context.metadata.proc_start_ticks = detail::proc_start_ticks(child);
    const core::Status resource_status =
        write_resource_json(*context.instance_dir, context.metadata);
```

Поскольку переработанный pid получает *новый* starttime, `stop` и `status`
могут отличить «запущенный мной процесс» от «постороннего процесса,
переиспользовавшего pid». Если start-ticks разошлись, менеджер никогда не
сигналит чужую группу процессов и финализирует экземпляр как
`terminated_by: "unknown"`. Устаревший якорь `0` (нечитаемый `/proc`) откатывается
на простую проверку pid.

---

## Супервизия и idle timeout

`supervise_child` диспетчеризует на блокирующее ожидание (без таймаута) или на
ожидание с дедлайном:

```cpp
// src/exec/control/execution_manager.cpp
[[nodiscard]] SuperviseResult supervise_child(pid_t child, std::uint64_t timeout_s,
                                              std::uint64_t start_mono_ns, int& status) noexcept {
    if (timeout_s == 0) {
        return wait_child_blocking(child, status);
    }
    return wait_child_deadline(child, status, timeout_s, start_mono_ns);
}
```

`wait_child_deadline` опрашивает через `waitpid(WNOHANG)`; по истечении дедлайна
он запускает ту же последовательность остановки, что и `stop` — SIGTERM, окно
grace, затем SIGKILL — и помечает `execution_manager_stopped`.

Здесь важны два правила:

- **Честный исход** — только реальный успех `waitpid` валидирует `status`.
  Ошибка `waitpid` (`ECHILD` после чужого reap, или что-то кроме `EINTR`) *не*
  подаётся как reap с устаревшим статусом, так что unreapable-ребёнок никогда не
  фабрикует успех. Супервизор тогда пишет `exit.json` с `terminated_by: Unknown`.

- **Атрибуция** — `TerminatedBy` выводится, а не угадывается:

```cpp
// src/exec/control/execution_manager.cpp
[[nodiscard]] TerminatedBy attribution(bool execution_manager_stopped, bool reaped,
                                       int status) noexcept {
    if (execution_manager_stopped) return TerminatedBy::ExecutionManager;
    if (!reaped) return TerminatedBy::Unknown;
    if (WIFEXITED(status)) return TerminatedBy::Self;
    if (WIFSIGNALED(status)) {
        const int signal_number = WTERMSIG(status);
        if (signal_number == SIGTERM || signal_number == SIGKILL)
            return TerminatedBy::ExecutionManager;
    }
    return TerminatedBy::Unknown;
}
```

Процесс, завершившийся нормально, — `Self`; убитый stop-последовательностью
менеджера — `ExecutionManager`; смерть по любому другому сигналу — `Unknown`.

---

## `stop`

`stop` идемпотентен и гейтится по идентичности. Сначала резолвит цель, потом
сигналит.

```cpp
// src/exec/control/execution_manager.cpp
core::Status ExecutionManager::stop(std::string_view instance_dir, std::uint64_t grace_s) {
    if (instance_dir.empty()) return std::unexpected(core::ErrorCode::InvalidArgument);
    // ... резолв путей resource.json/exit.json ...
    const std::optional<StopSignalTarget> target =
        resolve_stop_state(resource_path, exit_path, early_status);
    if (!target.has_value()) return early_status;

    bool sent_signal = false;
    std::optional<std::int32_t> last_signal;
    if (const core::Status sig_status =
            send_instance_signal(target->pid, SIGTERM, sent_signal, last_signal);
        !sig_status) return sig_status;

    // окно grace, затем SIGKILL, если группа ещё жива, затем settle
    if (group_alive(target->pid) || !file_exists(exit_path)) {
        static_cast<void>(send_instance_signal(target->pid, SIGKILL, sent_signal, last_signal));
    }
    // ...
    return finalize_stop(exit_path, target->pid, target->resource, sent_signal, last_signal);
}
```

`resolve_stop_state` обрабатывает четыре случая:

- `exit.json` существует → **идемпотентность**: сигналить нечего; успех всё
  равно требует, чтобы вся группа ушла (контракт stop обещает, что группа ушла).
- расхождение идентичности → переработанный pid: пишется fallback `exit.json`
  с `terminated_by: Unknown` и возвращается успех **без сигнала**.
- процесс и группа мертвы → коротко ждём супервизор, который может дописывать
  свой `exit.json`, затем при отсутствии записи — fallback.
- иначе → живой `StopSignalTarget`.

Сам сигнал — `kill(-pid, SIGTERM)`: **отрицательный pid адресует группу
процессов**, потому что ребёнок — лидер сессии/группы. `finalize_stop`
переписывает `terminated_by: ExecutionManager`, если менеджер сигналил, или
пишет fallback `Unknown`, и сообщает `SystemError`, если группа вдруг ещё жива.

---

## `status`

`status` выводит четыре состояния из файлов и `/proc`:

```cpp
// src/exec/control/execution_manager.cpp
core::Status ExecutionManager::status(std::string_view instance_dir, std::string& state) noexcept {
    state = "unknown";
    // ... читаем resource.json; отсутствие записи означает unknown ...
    if (process_alive(resource.pid) && identity_matches(resource.pid, resource.proc_start_ticks)) {
        state = "running";  // живой pid, чьи start-ticks совпадают с якорем
        return {};
    }
    // ... читаем exit.json; отсутствие означает exited ...
    state = exit_metadata.terminated_by == TerminatedBy::ExecutionManager ? "stopped" : "exited";
    return {};
}
```

Классификация `running` — снова гейт идентичности: живой pid, чьи `/proc`
start-ticks расходятся с `resource.json`, — это переработанный pid постороннего
процесса, **а не** работающий экземпляр.

---

## Ключевые инварианты и gotcha

- **Stateless между процессами** — файлы есть источник истины; класс не хранит
  per-instance состояния.
- **Exec-correct handshake** — EOF означает успех, ненулевой статус — именованную
  ошибку; `resource.json` пишется только после handshake.
- **Один живой экземпляр на директорию** — `resource.json` без `exit.json`
  означает незавершённый запуск, и `start` отказывает с `Conflict`.
- **Защита от переработки PID** — `proc_start_ticks` есть якорь идентичности;
  расхождение означает «не сигналить эту группу».
- **Атомарные метаданные** — `resource.json`/`exit.json` пишутся temp-then-rename.
- **Честный исход** — ошибка `waitpid` никогда не фабрикует reap или успех.
- **Идемпотентный `stop`** — `exit.json` есть маркер; завершённый экземпляр не
  трогается.
- **Fault injection** — точка fork инжектируема (`ExecutionManager_fork`).

---

## Карта кода

| Шаг | Функция (в `src/exec/control/execution_manager.cpp`) |
|---|---|
| Валидация | `validate_start_request`, `validate_start_inputs`, `validate_cpu_set`, `validate_artifact_dir`, `validate_settings_dir` |
| Layout | `resolve_start_layout`, `resolve_instance_identity`, `resolve_instance_paths`, `prepare_start_layout`, `prepare_instance_layout` |
| Логи / argv | `open_start_logs`, `build_argv`, `open_report_pipe` |
| Супервизор | `run_instance_supervisor`, `finalize_supervision`, `make_supervisor_context` |
| Настройка ребёнка | `launch_application_child`, `start_child_session`, `redirect_child_stdio`, `apply_child_environment`, `apply_child_setup`, `exec_child` |
| Handshake | `setup_exec_pipe`, `await_exec_handshake` |
| Ожидание / reap | `supervise_child`, `wait_child_blocking`, `wait_child_deadline`, `reap_child`, `attribution` |
| Остановка | `resolve_stop_state`, `send_instance_signal`, `wait_for_exit_or_settle`, `finalize_stop` |
| Идентичность / proc | `detail::proc_start_ticks`, `identity_matches`, `process_alive`, `group_alive` |
