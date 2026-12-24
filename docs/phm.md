# nexigen::phm — the Platform Health Manager

`nexigen::phm` is the **Platform Health Management** layer: the health daemon
(`nexigen-phmd`), the application-side client, and the vocabulary they share.
It watches a set of supervised applications through three complementary checks —
**Alive**, **Logical**, and **Deadline** — aggregates each process into a
four-state status machine, and acts on failure through a recovery ladder that
ends at a hardware watchdog. Everything runs over the iceoryx2 event pattern:
no sockets, no serialization on the hot path.

This article covers the structure (the daemon, the client, the types) and the
functions (the supervision engine, the channels, the recovery and watchdog
surfaces).

---

## The three participants

A healthy nexigen deployment involves three kinds of process, and `nexigen::phm`
is the middle one:

- **Supervised applications** publish *checkpoints* (an id per control-flow
  step) and a *health state* through the client.
- **The PHM daemon** (`nexigen-phmd`) listens, runs the supervision state
  machines, and decides when to recover.
- **The Execution Manager** and **State Manager** carry out recovery: the EM
  restarts a process, and the SM drives a Function Group to `SafeState`.

The daemon is the single writer of its state: it runs a WaitSet-driven loop that
blocks on iceoryx2 activations plus an interval tick, so the wait consumes 0%
CPU and the engine needs no locks.

---

## The supervision model

The `Supervisor` engine holds one headless state machine per manifest process,
fed by checkpoint activations and interval ticks. All hot paths are O(1) in the
manifest size: small linear scans over pre-allocated vectors, no allocation, no
locks.

```cpp
// include/nexigen/phm/supervisor.hpp
class Supervisor {
public:
    explicit Supervisor(PhmManifest manifest);
    void on_checkpoint(std::size_t index, std::uint32_t checkpoint_id,
                       Clock::time_point now) noexcept;      // feed a checkpoint
    void on_alive_tick(std::size_t index, Clock::time_point now) noexcept; // interval tick
    void on_execution_state(std::size_t index, EmLifecycleState state,
                            std::string_view function_group = {}) noexcept;
    [[nodiscard]] SupervisionStatus status(std::size_t index) const noexcept;
    [[nodiscard]] FaultKind last_fault(std::size_t index) const noexcept;
    [[nodiscard]] bool exhausted(std::size_t index) const noexcept;
};
```

### Alive supervision

The daemon expects at least one checkpoint per *alive window*. With a declared
expected count, the window fails when the count leaves the inclusive
`[expected - min_margin, expected + max_margin]` range; without one, the legacy
"at least one since the last tick" rule applies. A checkpoint arriving faster
than `alive_min_margin_ms` after the previous one is ignored entirely — that is
the **babbling-idiot protection**: a flooding process cannot keep the window
artificially alive.

### Logical supervision

Each checkpoint is validated against the manifest's directed transition graph:
a checkpoint is accepted only if an edge `from -> to` exists from the previous
checkpoint. The engine also tracks **fork/join regions**: a fork pushes a frame,
each branch entry sets a bit, and a join pops the frame only after every branch
was entered. An out-of-order join, a join with unentered branches, or a fork past
the fixed stack depth is a logical failure.

### Deadline supervision

Each `source -> target` pair declares an inclusive `[min_ms, max_ms]` window. The
engine starts a clock when `source` arrives and, when `target` arrives, records a
failure if the elapsed time falls outside the window.

---

## The status machine

The three checks feed one per-process machine:

```cpp
// include/nexigen/phm/supervision_status.hpp
enum class SupervisionStatus : std::uint8_t {
    Ok,        // all checks pass
    Failed,    // a single failure within the tolerance
    Expired,   // failures exceeded the tolerance; recovery is triggered
    Exhausted, // restart budget spent; escalate instead of restarting again
};
```

A failure within `failed_supervision_cycles_tolerance` yields `Failed`; a streak
beyond it yields `Expired` (which triggers recovery); and `Exhausted` means the
restart budget is spent, so the process escalates instead of restarting again.

The machine is **lifecycle-armed**: the daemon also consumes the Execution
Manager's process-lifecycle events.

```cpp
// include/nexigen/phm/em_lifecycle.hpp
enum class EmLifecycleState : std::uint8_t {
    Unknown,      // pre-change: follow checkpoints as before
    Running,      // arm supervision, clear failures and deadline clocks
    Terminating,  // suspend: a deliberate stop is not a fault
    Terminated,   // suspend
    Failed,       // restart budget spent -> Exhausted
};
```

This is the mechanism that lets PHM tell a deliberate stop from an Alive failure.

---

## The health channel

The channel is the transport contract. A state travels as an iceoryx2 event id,
so the daemon receives the transition with no socket and no serialization step.

```cpp
// include/nexigen/phm/health_state.hpp
enum class HealthState : std::uint8_t { Ok, Warning, Error, Critical };

// include/nexigen/phm/health_channel.hpp
class HealthChannel {
public:
    [[nodiscard]] static com::Result<HealthChannel> create(com::Node& node,
                                                           const com::ServiceName& name) noexcept;
    [[nodiscard]] com::Status set_state(HealthState state) noexcept; // hot path
};

// include/nexigen/phm/checkpoint.hpp
class CheckpointEmitter {
public:
    [[nodiscard]] static com::Result<CheckpointEmitter> create(com::Node& node,
                                                               const com::ServiceName& name) noexcept;
    [[nodiscard]] com::Status emit(std::uint32_t checkpoint_id) noexcept; // hot path
};
```

`CheckpointEmitter::emit` publishes an event whose id *is* the checkpoint id; the
daemon's listener receives it as an activation. `HealthChannel::set_state`
publishes a `HealthState` transition the same way. Both are non-blocking, so a
slow listener never stalls the emitting thread. The `create` factories are
fault-injectable (`Phm_checkpoint_channel`, `Phm_health_channel`).

---

## The application-side client

`SupervisedEntity` bundles the client surface an application uses from its tick
loop:

```cpp
// include/nexigen/phm/supervised_entity.hpp
class SupervisedEntity {
    // report_checkpoint(id)  -> alive / logical / deadline progress
    // report_health(state)   -> unrecoverable fault reporting
    // current_group_state(g) -> non-blocking read of the SM-published Function Group state
    // claim_identity()       -> optional identity claim for a gated manifest entry
};
```

`current_group_state(group)` reads the State Manager's single run-scoped
`Nexigen/<run_id>/SM/Status` `SmStatusSnapshot` Field through a cached
`FieldListener` (standalone `Nexigen/SM/Status`). It looks up the group without
blocking or polling and reports no state when the snapshot is absent, the group
row is missing, or the last snapshot heartbeat is older than the 3 s TTL. This
lets the application react to a `SafeState` transition in its own tick without
opening legacy per-group state Fields.

---

## Identity

Checkpoint streams are gated on identity. A process claims its pid over a
dedicated channel; the daemon verifies the pid's owner through `/proc`, gates
checkpoints on that claim, and raises a security event when a claim does not
match. `ClaimConfig` (in `supervised_entity.hpp`) declares the claim channel and
event, and the entity re-publishes the claim at most once per interval so a
daemon restart self-heals without a handshake.

---

## The manifest

The daemon reads one declarative JSON manifest at startup (JSON only; YAML is a
future converter).

```cpp
// include/nexigen/phm/phm_manifest.hpp
struct PhmManifest {
    std::vector<SupervisedProcess> processes{};
    runtime::ThreadSpec main_thread{};           // default phm-monitor FIFO/80 best-effort
    runtime::ThreadSpec bg_thread{};             // fallback infrastructure thread
    runtime::ThreadSpec fault_storage_thread{};  // fault-log writer spec
    bool lock_memory{false};                  // optional mlockall (default disabled)
    WatchdogConfig watchdog{};                // hardware watchdog (disabled by default)
    std::uint64_t recovery_timeout_ms{1000};  // SM ack timeout (0 rejected)
};

struct SupervisedProcess {
    std::string name{};                       // application name
    std::string service_name{};               // iceoryx2 checkpoint service id
    std::string health_service{};              // optional override; empty => <service_name>/health
    std::uint64_t alive_reference_cycle_ms{0};// alive window length
    std::uint64_t alive_min_margin_ms{0};     // min spacing (babbling-idiot)
    std::uint64_t alive_max_margin_ms{0};     // max gap in window
    std::uint64_t failed_supervision_cycles_tolerance{0};
    std::int64_t alive_expected_indications{0}; // expected count (0 = at-least-one)
    std::int64_t alive_min_margin_cycles{0};
    std::int64_t alive_max_margin_cycles{0};
    bool safety_critical{false};              // escalate directly to SafeState
    std::optional<std::uint32_t> expected_uid{}; // gate checkpoints on a verified claim
    std::vector<std::uint32_t> checkpoints{};
    std::vector<CheckpointTransition> transitions{};  // logical graph
    std::vector<LogicalFork> logical_forks{};         // fork/join regions
    std::vector<DeadlinePair> deadlines{};            // source->target [min,max]
    std::vector<RecoveryRule> recovery_rules{};       // actions on Expired
};
```

`validate_phm_manifest` is a cold-path check before supervision starts: it
rejects non-negative count violations, ill-formed fork regions, and a watchdog
feed period that is not positive and at most half the timeout. A non-empty
`health_service` must be a valid bounded `com::ServiceName` and, in suite mode,
lie inside the active run scope; an omitted value derives
`<service_name>/health`. Adding `health_service` never enables claims: claim
gating remains opt-in only for entries with `expected_uid`.

---

## PHM status snapshot and health listeners

`nexigen::phm` exposes two fixed-layout `com::Message` PODs:
`PhmStatusSnapshot` (24,640 bytes, cache-line aligned) and `PhmProcessStatus`
(96 bytes). The snapshot carries version, resolved owner `AppId`, bounded
process count (at most 256), heartbeat sequence, `CLOCK_MONOTONIC_RAW` time,
watchdog state/feed counters, a truncation flag, and per-process supervision
status, health state and reported flag, claim required/verified flags,
suspended and checkpoint flags, cumulative accepted checkpoint count, last
checkpoint id/time, last fault/recovery kind/time, and last watchdog time. Both
types provide cold-path `to_string`, `std::formatter`, and non-throwing
`to_json`/`from_json`.

The daemon owns one `com::Field<PhmStatusSnapshot>` on
`Nexigen/<run_id>/PHM/Status` with its companion `<name>/Event`. It publishes on
supervision, health, claim, suspension, fault, recovery, or watchdog transitions
and at a 1 Hz heartbeat with an incremented sequence and fresh monotonic-raw
timestamp. Consumers treat snapshots older than 3 s as stale and read the latest
value immediately on connect. Field creation/publication failure increments
`phmd.status_publish_failures_total`, logs `event=phm_status_degraded`, and
never stops supervision, checkpoint handling, recovery, or watchdog behavior.

Checkpoint freshness is updated in O(1) directly in the daemon's private row
(`has_checkpoint`, `last_checkpoint_id`, `last_checkpoint_mono_ns`, and the
cumulative `checkpoints_accepted_total`) without allocation or `Field::set` per
checkpoint; the next transition or heartbeat publishes the accumulated values.
Only checkpoints accepted by the existing claim gate update freshness;
unverified claims are dropped and counted by `checkpoint_rejections_total`,
leaving `claim_verified=false` with `claim_required=true`. A `Terminating` or
`Terminated` EM lifecycle marks the row `suspended=true` so checkpoint age is
not treated as a hang; a new `Running` incarnation clears checkpoint freshness
and `suspended` while preserving the cumulative accepted total. Consumers treat
absent or unsupervised entries as unavailable/`not_supervised`, never `dead`.

For every supervised process the daemon opens a health listener on its resolved
health service and attaches it to the existing monitoring WaitSet. A
notification updates that row's `HealthState` and sets `health_reported=true`;
the first report or a changed state logs `event=health_state_changed process=...
previous=... health=...` on the existing logging contour. Before any report a
row carries `HealthState::Ok` with `health_reported=false`. An unavailable
health channel logs `event=health_listener_degraded`, increments
`phmd.health_listener_degraded_total`, leaves that process unreported, and does
not fail startup. Health states are observational only: `Error`/`Critical`
never change `SupervisionStatus`, record faults, dispatch recovery, or affect
watchdog policy.

---

## Recovery

Recovery is a ladder of escalating actions:

```cpp
// include/nexigen/contracts/recovery_action.hpp
namespace nexigen::contracts {
enum class RecoveryAction : std::uint8_t {
    RestartProcess,           // ask the EM to restart the failed process
    SwitchFunctionGroupState, // escalate: move the Function Group to SafeState
    TriggerWatchdogReset,     // escalate: hard-reset via the hardware watchdog
};
} // namespace nexigen::contracts
```

- **RestartProcess** is local recovery over a PHM→EM request-response channel.
- **SwitchFunctionGroupState** escalates through the StateClient interface.
- **TriggerWatchdogReset** is the last resort: local actuation via the watchdog.

A `safety_critical` process escalates directly to SafeState; an empty recovery
rule list escalates the safety-critical default. `FaultKind` labels the recorded
fault so an operator can tell an aliveness gap from a determinism violation:

```cpp
// include/nexigen/phm/fault_kind.hpp
enum class FaultKind : std::uint8_t {
    AliveFailure, LogicalFailure, DeadlineFailure, UnknownGroup
};
```

Faults are stored **non-blocking** (`fault_storage.hpp`, with an optional
SHA-256 verification path in `fault_log_verify.hpp`).

---

## The watchdog

The daemon owns a hardware watchdog and ties the feed policy to supervision
results, so an unrecoverable supervision failure or a missed loop hard-resets
the platform.

```cpp
// include/nexigen/phm/watchdog.hpp
class Watchdog {
public:
    [[nodiscard]] static core::Result<Watchdog> create(WatchdogDevice& device,
                                                       const WatchdogConfig& config) noexcept;
    void tick(Clock::time_point now, bool any_expired) noexcept; // feed when healthy
    void stop_feeding() noexcept; // let the hardware timeout fire
    void disarm() noexcept;       // magic close on shutdown
};
```

`tick` feeds the device once per cycle when the system is healthy and the loop
kept its period; feeding stops while any process is `Expired` or the loop missed
its feed period, and resumes on the next healthy cycle. `stop_feeding` stops the
feed without disarming so the hardware timeout fires — the watchdog reset is
local actuation, not an EM request. `disarm` performs the magic close on a clean
shutdown.

---

## Key invariants and gotchas

- **WaitSet-driven loop** — the daemon blocks on activations and an interval
  tick; the wait consumes 0% CPU and the engine needs no locks (single writer).
- **O(1) hot paths** — small linear scans over pre-allocated vectors; the
  per-cycle cost does not depend on the checkpoint flood rate.
- **No sockets, no serialization** — checkpoint ids and health states travel as
  iceoryx2 event ids.
- **Babbling-idiot protection** — a checkpoint faster than `alive_min_margin_ms`
  is ignored entirely.
- **Lifecycle-armed supervision** — `Terminating`/`Terminated` suspend a process
  so a deliberate stop is never reported as a fault.
- **Exhaustion escalates** — a spent restart budget escalates instead of
  restarting again.
- **Identity gate** — checkpoints are accepted only after a verified pid claim
  (with `/proc` owner verification); a mismatch raises a security event.

---

## Code map

| Concern | Header / source |
|---|---|
| Supervision engine | `include/nexigen/phm/supervisor.hpp`, `src/phm/supervisor.cpp` |
| Status / fault / action / lifecycle vocab | `supervision_status.hpp`, `fault_kind.hpp`, `include/nexigen/contracts/recovery_action.hpp`, `em_lifecycle.hpp` |
| Health channel + checkpoint | `health_channel.hpp`, `checkpoint.hpp`, `health_state.hpp` |
| App-side client | `supervised_entity.hpp` |
| Manifest | `phm_manifest.hpp`, `logical_fork.hpp`, `src/phm/phm_manifest.cpp` |
| Status snapshot | `phm_status_snapshot.hpp`, `phm_process_status.hpp`, `src/phm/phm_status_snapshot.cpp` |
| Identity | `checkpoint_identity.hpp`, `checkpoint_claim.hpp`, `claim_publisher.hpp`, `claim_registry.hpp`, `src/phm/checkpoint_identity.cpp` |
| Recovery | `recovery.hpp`, `recovery_ack.hpp`, `recovery_ack_tracker.hpp`, `recovery_request.hpp`, `recovery_response.hpp`, `recovery_reason.hpp`, `recovery_outcome.hpp` |
| Watchdog | `watchdog.hpp`, `watchdog_config.hpp`, `watchdog_device.hpp`, `watchdog_state.hpp`, `posix_watchdog_device.hpp`, `src/phm/watchdog.cpp`, `src/phm/posix_watchdog_device.cpp` |
| Fault storage | `fault_storage.hpp`, `fault_log_verify.hpp`, `src/phm/fault_storage.cpp`, `src/phm/fault_log_verify.cpp` |
| Security events | `security_event.hpp`, `security_event_kind.hpp` |

## Daemon observability and security events

`nexigen-phmd` is COM-only and accepts `--app-id` and `--telemetry-settings`.
Its manifest carries `telemetry_spool_path` (empty resolves to
`<instance_dir>/telemetry-spool`) and `telemetry_spool_max_bytes` (default
16 MiB). The durable fault log defaults to `<instance_dir>/phmd-faults.log`
when `NEXIGEN_INSTANCE_DIR` is set, else `/tmp/nexigen-phmd-faults.log`, with
`--fault-log` taking precedence; `--verify-fault-log` stays offline and
telemetry-free. Every `FaultRecord` is mirrored as a `LogFrame`
(`event=fault kind=... process_index=... checkpoint_id=... timestamp_ns=...`,
`app_id=PHMD`) through the logging profile and common spool.

PHM exposes `phm::security_event_schema()` returning the
`nexigen.phm.SecurityEvent` `nexigen.pod.v1` descriptor (layout-derived fields,
CRC-32C) and `phm::security_event_code = 0x50484D01U`. Rejected claims publish
typed `SecurityEvent` through `com::EventProducer<SecurityEvent>` on run-scoped
`Events` after `com::SchemaAnnouncer` announces the descriptor on `Schema`; the
legacy `Nexigen/PHM/Security*` endpoints are removed. A warning log
`event=security_event kind=... process=... pid=... uid=...` mirrors every
finding through the logging/spool contour, and publish failure logs
`security_event_publish_failed` and increments the counter without stopping
supervision.

The `phmd`/`1.0.0` meter publishes supervision, checkpoint, fault (total and
per kind), fault-log, recovery, watchdog, security, status-publication-failure,
health-listener-degradation, and telemetry counters plus
`processes_supervised`/`processes_expired` gauges, harvested synchronously on
the alive tick. `PhmManifest` threads and `lock_memory` follow the uniform
RootFG contract: `main_thread` defaults to `phm-monitor` FIFO/80 best-effort,
`bg_thread` is the background fallback and `fault_storage_thread` overrides it
through `effective_thread_spec`; invalid specs (for example priority 200) fail
manifest load with `InvalidArgument` and exit 1. Startup validates the manifest,
opens telemetry/spool/schema announcer and the `FaultStorage` worker with
resolved background affinity (`bg_thread.cpus` > `NEXIGEN_BACKGROUND_CPUS` >
inherited baseline minus `main_thread.cpus`), applies `main_thread`, attempts
optional `mlockall` (`lock_memory` defaults false), and only then opens the
WaitSet, claims, recovery, watchdog and readiness. A required placement failure
aborts with exit 1 before readiness; a best-effort partial failure logs
`event=thread_spec_warning thread=main requested=... applied=... failed=...
rollback_failed=... first_error=... rt_sched_applied=... rt_sched_failed=...`
and continues. Legacy `--core`/`--priority` override `main_thread` field by
field (`CLI > config > default`), invalid priorities exit 1, and
`--verify-fault-log` stays telemetry/placement-free. A failed `mlockall` logs
`event=mlockall_failed` and is non-fatal. PHM emits no spans and keeps its
control-plane channels (claims, recovery, EM commands, ExecutionState,
watchdog) untouched.
