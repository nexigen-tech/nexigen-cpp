#include "phm_test_support.hpp"

#include <utility>

void test_fault_log() {
    const std::string base =
        "/tmp/opencode/phm_fault_log_" + std::to_string(static_cast<long>(::getpid()));
    const std::string intact_path = base + "_intact.log";
    static_cast<void>(std::remove(intact_path.c_str()));

    {
        phm::FaultStorage storage(intact_path);
        for (std::uint32_t i = 0; i < 3; ++i) {
            storage.record(phm::FaultRecord{phm::FaultKind::AliveFailure, i, i + 1, 1000 + i});
        }
        for (int i = 0; i < 200 && storage.recorded() < 3U; ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        NX_CHECK(storage.recorded() == 3U);
    }

    // Written records carry sequence and checksum and verify intact.
    {
        // @scenario phm/recovery#Written records verify
        phm::FaultLogReport report{};
        NX_CHECK(phm::verify_fault_log(intact_path, report).has_value());
        NX_CHECK(report.intact == 3U);
        NX_CHECK(report.corrupted == 0U);
        NX_CHECK(report.truncated == 0U);
        NX_CHECK(report.legacy == 0U);
        NX_CHECK(report.to_string().find("intact=3") != std::string::npos);
        NX_CHECK(std::format("{}", report) == report.to_string());
    }

    const std::string text = read_text_file(intact_path);
    NX_CHECK(!text.empty());

    // One flipped checksum character is reported corrupted; the scan continues.
    {
        // @scenario phm/recovery#A flipped byte is detected
        std::string corrupted = text;
        const std::size_t newline = corrupted.find('\n');
        NX_CHECK(newline != std::string::npos && newline > 0U);
        char& last = corrupted[newline - 1U];
        last = last == '0' ? '1' : '0';
        const std::string path = base + "_corrupt.log";
        write_text_file(path, corrupted);
        phm::FaultLogReport report{};
        NX_CHECK(phm::verify_fault_log(path, report).has_value());
        NX_CHECK(report.corrupted == 1U);
        NX_CHECK(report.intact == 2U);
    }

    // A tail cut before the checksum is truncated, not corrupted.
    {
        // @scenario phm/recovery#A truncated tail is reported
        std::string truncated = text;
        const std::size_t final_newline = truncated.rfind('\n');
        NX_CHECK(final_newline != std::string::npos);
        truncated.erase(final_newline);
        const std::size_t last_space = truncated.rfind(' ');
        NX_CHECK(last_space != std::string::npos);
        truncated.erase(last_space);
        const std::string path = base + "_truncated.log";
        write_text_file(path, truncated);
        phm::FaultLogReport report{};
        NX_CHECK(phm::verify_fault_log(path, report).has_value());
        NX_CHECK(report.truncated == 1U);
        NX_CHECK(report.corrupted == 0U);
        NX_CHECK(report.intact == 2U);
    }

    // Token-level corruption: wrong CRC length, non-hex CRC, non-decimal
    // sequence, and over-long field counts are all reported corrupted.
    {
        const std::string path = base + "_tokens.log";
        write_text_file(path, "AliveFailure 0 1 2 3 000000000\n"
                              "AliveFailure 0 1 2 3 00ZZZZZZ\n"
                              "AliveFailure 0 1 2 x 00000000\n"
                              "AliveFailure 0 1 2 3 4 00000000\n");
        phm::FaultLogReport report{};
        NX_CHECK(phm::verify_fault_log(path, report).has_value());
        NX_CHECK(report.corrupted == 4U);
        NX_CHECK(report.intact == 0U);
    }

    // Pre-change four-field lines are accepted as legacy and unverified.
    {
        // @scenario phm/recovery#Legacy records stay readable
        const std::string path = base + "_legacy.log";
        write_text_file(path, "AliveFailure 0 7 1234\n");
        phm::FaultLogReport report{};
        NX_CHECK(phm::verify_fault_log(path, report).has_value());
        NX_CHECK(report.legacy == 1U);
        NX_CHECK(report.corrupted == 0U);
    }

    static_cast<void>(std::remove(intact_path.c_str()));
}

/// LogicalFork serialization: empty/multi-branch diagnostics and the
/// non-object guard.
void test_logical_fork_serialization() {
    phm::LogicalFork fork{};
    fork.fork_id = 10;
    fork.branch_entries = {11, 12};
    fork.join_id = 13;
    NX_CHECK(fork.to_string().find("branches=[11,12]") != std::string::npos);
    nlohmann::json json;
    phm::to_json(json, fork);
    phm::LogicalFork back{};
    phm::from_json(json, back);
    NX_CHECK(back.fork_id == 10U);
    NX_CHECK(back.branch_entries.size() == 2U);
    NX_CHECK(back.join_id == 13U);
    phm::from_json(nlohmann::json(7), back);
    NX_CHECK(back.fork_id == 10U);
    phm::LogicalFork empty{};
    NX_CHECK(empty.to_string().find("branches=[]") != std::string::npos);
}

void test_identity() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    const auto channel = com::ServiceName::create("Nexigen/Test/Claim");
    const auto event_name = com::ServiceName::create("Nexigen/Test/ClaimEvent");
    NX_CHECK(channel.has_value() && event_name.has_value());

    auto subscriber = com::Subscriber<phm::CheckpointClaim>::create(*node, *channel);
    auto listener = com::EventListener::create(*node, *event_name);
    auto publisher = phm::ClaimPublisher::create(*node, *channel, *event_name);
    NX_CHECK(subscriber.has_value() && listener.has_value() && publisher.has_value());

    NX_CHECK(
        publisher->claim("camera", static_cast<std::uint32_t>(::getpid()), ::getuid()).has_value());
    bool seen = false;
    for (int i = 0; i < 200 && !seen; ++i) {
        auto received = subscriber->receive();
        NX_CHECK(received.has_value());
        if (received->has_value()) {
            const auto& claim = (*received)->payload();
            NX_CHECK(std::string(claim.name) == "camera");
            NX_CHECK(claim.pid == static_cast<std::uint32_t>(::getpid()));
            NX_CHECK(claim.uid == ::getuid());
            seen = true;
        } else {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    }
    NX_CHECK(seen);

    // A sample service already on the claim name makes the claim publisher fail.
    {
        const auto conflict = com::ServiceName::create("Nexigen/Test/ClaimConflict");
        const auto conflict_event = com::ServiceName::create("Nexigen/Test/ClaimConflictEvent");
        NX_CHECK(conflict.has_value() && conflict_event.has_value());
        auto sample_publisher = com::Publisher<std::uint64_t>::create(*node, *conflict, 64);
        NX_CHECK(sample_publisher.has_value());
        NX_CHECK(!phm::ClaimPublisher::create(*node, *conflict, *conflict_event).has_value());
    }

    bool woken = false;
    const auto collected = listener->try_wait([&](com::EventId) { woken = true; });
    NX_CHECK(collected.has_value());
    NX_CHECK(woken);

    // Verification: matching uid passes; everything else is rejected.
    phm::CheckpointClaim claim{};
    std::snprintf(claim.name, sizeof(claim.name), "%s", "camera");
    claim.pid = static_cast<std::uint32_t>(::getpid());
    claim.uid = ::getuid();
    // @scenario phm/identity#A matching UID is accepted
    // @scenario core/app-id#Health identity remains separately verified
    NX_CHECK(phm::checkpoint_claim_verdict(claim, ::getuid()).verified);
    NX_CHECK(!phm::checkpoint_claim_verdict(claim, ::getuid() + 1U).verified);
    phm::CheckpointClaim missing = claim;
    missing.pid = 999999U;
    NX_CHECK(!phm::checkpoint_claim_verdict(missing, ::getuid()).verified);
    phm::CheckpointClaim unnamed = claim;
    unnamed.name[0] = '\0';
    NX_CHECK(!phm::checkpoint_claim_verdict(unnamed, ::getuid()).verified);
    phm::CheckpointClaim zero_pid = claim;
    zero_pid.pid = 0U;
    const phm::ClaimVerdict zero_pid_verdict = phm::checkpoint_claim_verdict(zero_pid, ::getuid());
    NX_CHECK(!zero_pid_verdict.verified);
    NX_CHECK(zero_pid_verdict.reason.find("missing pid") != std::string::npos);

    // /proc status parsing is separated from the file read so malformed and
    // hostile text is testable without a live process.
    const auto real_uid = phm::parse_status_real_uid(
        "Name:\tcamera\nUid:\t1000\t1000\t1000\t1000\nGid:\t1000\t1000\t1000\t1000\n");
    NX_CHECK(real_uid.has_value() && *real_uid == 1000U);
    const auto repeated_uid = phm::parse_status_real_uid("Uid:\t42\nUid:\t43\n");
    NX_CHECK(repeated_uid.has_value() && *repeated_uid == 42U);
    NX_CHECK(!phm::parse_status_real_uid("Name:\tcamera\n").has_value());
    NX_CHECK(!phm::parse_status_real_uid("Uid:\tabc\n").has_value());
    NX_CHECK(!phm::parse_status_real_uid("Uid:\t99999999999\n").has_value());
    NX_CHECK(!phm::parse_status_real_uid("").has_value());

    // The /proc half is testable without a process under a second uid.
    const std::string own_status = "Uid:\t" + std::to_string(::getuid()) + "\n";
    NX_CHECK(phm::checkpoint_claim_status_verdict(::getuid(), own_status).verified);
    const phm::ClaimVerdict mismatch =
        phm::checkpoint_claim_status_verdict(::getuid() + 1U, own_status);
    NX_CHECK(!mismatch.verified);
    NX_CHECK(mismatch.reason.find("process uid") != std::string::npos);
    const phm::ClaimVerdict unreadable =
        phm::checkpoint_claim_status_verdict(::getuid(), "Name:\tcamera\n");
    NX_CHECK(!unreadable.verified);
    NX_CHECK(unreadable.reason.find("unreadable") != std::string::npos);

    NX_CHECK(phm::checkpoint_claim_verdict(claim, ::getuid()).to_string().find("verified=true") !=
             std::string::npos);

#if defined(NEXIGEN_ENABLE_FAULT_INJECTION)
    // Transport failures on the claim path: the sample send and the wake event.
    nexigen::core::fault_injection::set_fault_hook(phm_fault_hook);
    g_phm_fault_enabled = true;
    // Both channel factories fail before touching the transport.
    g_phm_fault_point = nexigen::core::fault_injection::FaultPoint::Phm_claim_channel;
    NX_CHECK(!phm::ClaimPublisher::create(*node, *channel, *event_name).has_value());
    g_phm_fault_point = nexigen::core::fault_injection::FaultPoint::Phm_claim_event_channel;
    NX_CHECK(!phm::ClaimPublisher::create(*node, *channel, *event_name).has_value());
    g_phm_fault_point = nexigen::core::fault_injection::FaultPoint::Phm_claim_send;
    NX_CHECK(!publisher->claim("camera", static_cast<std::uint32_t>(::getpid()), ::getuid())
                  .has_value());
    g_phm_fault_point = nexigen::core::fault_injection::FaultPoint::Phm_claim_event;
    NX_CHECK(!publisher->claim("camera", static_cast<std::uint32_t>(::getpid()), ::getuid())
                  .has_value());
    g_phm_fault_enabled = false;
    nexigen::core::fault_injection::set_fault_hook(nullptr);
#endif

    // Samples come from shared memory: a producer that fills the buffer without
    // a NUL must not make diagnostics read past the sample.
    phm::CheckpointClaim full{};
    std::memset(full.name, 'x', sizeof(full.name));
    full.pid = 1U;
    full.uid = 2U;
    NX_CHECK(phm::bounded_name(full.name, sizeof(full.name)).size() == sizeof(full.name));
    NX_CHECK(full.to_string().find("xxxx") != std::string::npos);
    NX_CHECK(full.to_string().size() < 200U);

    phm::SecurityEvent event{};
    std::memset(event.process, 'y', sizeof(event.process));
    event.pid = 3U;
    event.uid = 4U;
    const std::string event_text = event.to_string();
    NX_CHECK(event_text.find("ClaimRejected") != std::string::npos);
    NX_CHECK(event_text.find("yyyy") != std::string::npos);
    NX_CHECK(std::format("{}", event) == event_text);

    // Registry: legacy entries pass, gated entries need a verified claim, and a
    // stopping incarnation must claim again.
    phm::PhmManifest manifest;
    phm::SupervisedProcess gated = make_process("camera");
    gated.expected_uid = ::getuid();
    manifest.processes.push_back(gated);
    manifest.processes.push_back(make_process("legacy"));

    phm::ClaimRegistry registry(manifest);
    NX_CHECK(registry.requires_claim(0));
    NX_CHECK(!registry.requires_claim(1));
    NX_CHECK(!registry.accepts(0));
    NX_CHECK(registry.accepts(1));
    NX_CHECK(!registry.accepts(99));
    NX_CHECK(registry.to_string().find("verified=0") != std::string::npos);

    phm::CheckpointClaim unknown = claim;
    std::snprintf(unknown.name, sizeof(unknown.name), "%s", "ghost");
    // @scenario phm/identity#An unknown name raises a security event
    NX_CHECK(registry.apply(unknown) == phm::SecurityEventKind::ClaimRejected);
    NX_CHECK(!registry.accepts(0));
    NX_CHECK(registry.verified_count() == 0U);

    // @scenario phm/identity#A foreign UID is rejected
    phm::CheckpointClaim foreign = claim;
    foreign.uid = ::getuid() + 1U;
    NX_CHECK(registry.apply(foreign) == phm::SecurityEventKind::ClaimRejected);
    NX_CHECK(!registry.accepts(0));

    // @scenario phm/identity#A missing process is rejected
    phm::CheckpointClaim gone = claim;
    gone.pid = 999999U;
    NX_CHECK(registry.apply(gone) == phm::SecurityEventKind::ClaimRejected);

    // A legacy entry ignores claims entirely: no event, no state change.
    // @scenario phm/identity#Legacy entries are unaffected
    phm::CheckpointClaim legacy_claim = claim;
    std::snprintf(legacy_claim.name, sizeof(legacy_claim.name), "%s", "legacy");
    NX_CHECK(!registry.apply(legacy_claim).has_value());
    NX_CHECK(registry.accepts(1));

    // Verified, then reset by a lifecycle stop: the next incarnation must claim.
    NX_CHECK(!registry.apply(claim).has_value());
    NX_CHECK(registry.accepts(0));
    NX_CHECK(registry.verified_count() == 1U);
    NX_CHECK(registry.to_string().find("verified=1") != std::string::npos);
    // A re-claim for the verified incarnation is idempotent (no /proc read).
    NX_CHECK(!registry.apply(claim).has_value());
    NX_CHECK(!registry.apply(claim).has_value());
    NX_CHECK(registry.accepts(0));
    NX_CHECK(registry.verified_count() == 1U);
    // @scenario phm/identity#A restarted process claims again
    registry.reset(0);
    NX_CHECK(!registry.accepts(0));
    NX_CHECK(registry.verified_count() == 0U);

    NX_CHECK(!registry.apply(claim).has_value());
    registry.reset_all();
    NX_CHECK(!registry.accepts(0));
    NX_CHECK(registry.verified_count() == 0U);
}

static void check_supervised_entity_sequence(com::Node& node) {
    // START -> intermediate -> END order is observable and measurable.
    // @scenario phm/supervised-entity#Deadline sequence is reported in order
    const auto sequence_name = com::ServiceName::create("Nexigen/Test/AppSequence");
    const auto sequence_health = com::ServiceName::create("Nexigen/Test/AppSequenceHealth");
    NX_CHECK(sequence_name.has_value() && sequence_health.has_value());
    auto sequence_entity =
        phm::SupervisedEntity::create(node, "camera", *sequence_name, *sequence_health);
    NX_CHECK(sequence_entity.has_value());
    auto sequence_listener = com::EventListener::create(node, *sequence_name);
    NX_CHECK(sequence_listener.has_value());
    std::vector<std::pair<std::uint32_t, phm::Supervisor::Clock::time_point>> observed;
    for (const std::uint32_t id : {10U, 11U, 12U}) {
        const std::size_t before = observed.size();
        NX_CHECK(sequence_entity->report_checkpoint(id).has_value());
        for (int attempt = 0; attempt < 200 && observed.size() == before; ++attempt) {
            const auto waited = sequence_listener->try_wait([&](com::EventId event_id) {
                observed.emplace_back(static_cast<std::uint32_t>(event_id.as_value()),
                                      phm::Supervisor::Clock::now());
            });
            NX_CHECK(waited.has_value());
            if (observed.size() > before) {
                break;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        NX_CHECK(observed.size() == before + 1U);
    }
    NX_CHECK(observed.size() == 3U);
    if (observed.size() == 3U) {
        NX_CHECK(observed[0].first == 10U);
        NX_CHECK(observed[1].first == 11U);
        NX_CHECK(observed[2].first == 12U);
        phm::SupervisedProcess process;
        process.name = "camera";
        process.service_name = "Nexigen/Test/AppSequence";
        process.checkpoints = {10U, 11U, 12U};
        process.transitions = {{10U, 11U}, {11U, 12U}};
        process.deadlines = {{10U, 12U, 0U, 10'000U}};
        phm::PhmManifest manifest;
        manifest.processes.push_back(process);
        phm::Supervisor supervisor(manifest);
        for (const auto& [id, at] : observed) {
            supervisor.on_checkpoint(0, id, at);
        }
        NX_CHECK(supervisor.status(0) == phm::SupervisionStatus::Ok);
    }
}

static void check_supervised_entity_group_state(com::Node& node, phm::SupervisedEntity& entity) {
    // Function Group state: read what the SM publishes through the snapshot Field.
    const auto group_service = com::ServiceName::create("Nexigen/SM/Status");
    NX_CHECK(group_service.has_value());
    nexigen::contracts::SmStatusSnapshot initial{};
    initial.version = nexigen::contracts::kSmStatusVersion;
    initial.group_count = 2U;
    initial.groups[0].set_name("motion_control");
    initial.groups[0].set_state("SafeState");
    initial.groups[1].set_name("motion_control_standby");
    initial.groups[1].set_state("Standby");
    ::timespec ts{};
    if (::clock_gettime(CLOCK_MONOTONIC_RAW, &ts) == 0) {
        initial.mono_ns = static_cast<std::uint64_t>(ts.tv_sec) * 1'000'000'000ULL +
                          static_cast<std::uint64_t>(ts.tv_nsec);
    }
    auto sm_field =
        com::Field<nexigen::contracts::SmStatusSnapshot>::create(node, *group_service, initial);
    NX_CHECK(sm_field.has_value());
    // @scenario phm/supervised-entity#Application observes SafeState
    const auto state = entity.current_group_state("motion_control");
    NX_CHECK(state.has_value());
    NX_CHECK(state->has_value());
    NX_CHECK(std::string((*state)->state) == "SafeState");
    // Re-reading the cached listener keeps the current snapshot; another
    // published group is resolved from the same snapshot.
    const auto cached = entity.current_group_state("motion_control");
    NX_CHECK(cached.has_value());
    NX_CHECK(cached->has_value());
    const auto switched = entity.current_group_state("motion_control_standby");
    NX_CHECK(switched.has_value());
    NX_CHECK(switched->has_value());
    NX_CHECK(std::string((*switched)->state) == "Standby");
    // An unknown (unpublished) group reports no state without blocking.
    // @scenario phm/supervised-entity#Unpublished group reads empty
    const auto unknown = entity.current_group_state("unpublished_group");
    NX_CHECK(unknown.has_value());
    NX_CHECK(!unknown->has_value());
}

static void check_supervised_entity_claims(com::Node& node, phm::SupervisedEntity& entity,
                                           const com::ServiceName& checkpoint_name,
                                           const com::ServiceName& health_name) {
    // Identity claim: creation publishes the claim, and on-demand claiming
    // re-publishes it (the daemon uses the same path after a restart).
    const auto claim_service = com::ServiceName::create("Nexigen/Test/EntityClaim");
    const auto claim_event = com::ServiceName::create("Nexigen/Test/EntityClaimEvent");
    NX_CHECK(claim_service.has_value() && claim_event.has_value());
    auto claim_subscriber = com::Subscriber<phm::CheckpointClaim>::create(node, *claim_service);
    NX_CHECK(claim_subscriber.has_value());
    auto claim_listener = com::EventListener::create(node, *claim_event);
    NX_CHECK(claim_listener.has_value());
    const phm::ClaimConfig claim_config{*claim_service, *claim_event};
    // @scenario phm/supervised-entity#Creation claims the identity
    auto claiming =
        phm::SupervisedEntity::create(node, "camera", checkpoint_name, health_name, claim_config);
    NX_CHECK(claiming.has_value());
    bool entity_claim_seen = false;
    for (int i = 0; i < 200 && !entity_claim_seen; ++i) {
        auto received = claim_subscriber->receive();
        NX_CHECK(received.has_value());
        if (received->has_value()) {
            const auto& sample = (*received)->payload();
            entity_claim_seen = phm::bounded_name(sample.name, sizeof(sample.name)) == "camera" &&
                                sample.pid == static_cast<std::uint32_t>(::getpid()) &&
                                sample.uid == ::getuid();
        } else {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    }
    NX_CHECK(entity_claim_seen);
    bool claim_woken = false;
    const auto claim_collected =
        claim_listener->try_wait([&](com::EventId) { claim_woken = true; });
    NX_CHECK(claim_collected.has_value());
    NX_CHECK(claim_woken);
    // @scenario phm/supervised-entity#On-demand claim is available
    NX_CHECK(claiming->claim_identity().has_value());
    bool on_demand_seen = false;
    for (int i = 0; i < 200 && !on_demand_seen; ++i) {
        auto received = claim_subscriber->receive();
        NX_CHECK(received.has_value());
        if (received->has_value()) {
            const auto& sample = (*received)->payload();
            on_demand_seen = phm::bounded_name(sample.name, sizeof(sample.name)) == "camera";
        } else {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    }
    NX_CHECK(on_demand_seen);

    // A legacy entity has no claim channel: an explicit claim is a no-op that
    // still reports success.
    NX_CHECK(entity.claim_identity().has_value());

    // A 1 s interval suppresses an immediate re-claim (the early-return branch).
    NX_CHECK(claiming->report_checkpoint(2).has_value());
}

static void check_supervised_entity_periodic_claim(com::Node& node,
                                                   const com::ServiceName& checkpoint_name,
                                                   const com::ServiceName& health_name) {
    // A zero interval re-publishes the claim on every checkpoint report.
    const auto periodic_service = com::ServiceName::create("Nexigen/Test/PeriodicClaim");
    const auto periodic_event = com::ServiceName::create("Nexigen/Test/PeriodicClaimEvent");
    NX_CHECK(periodic_service.has_value() && periodic_event.has_value());
    auto periodic_subscriber =
        com::Subscriber<phm::CheckpointClaim>::create(node, *periodic_service);
    NX_CHECK(periodic_subscriber.has_value());
    const phm::ClaimConfig periodic_config{*periodic_service, *periodic_event,
                                           std::chrono::milliseconds{0}};
    auto periodic = phm::SupervisedEntity::create(node, "periodic", checkpoint_name, health_name,
                                                  periodic_config);
    NX_CHECK(periodic.has_value());
    const auto receive_claim = [&]() {
        for (int i = 0; i < 200; ++i) {
            auto received = periodic_subscriber->receive();
            NX_CHECK(received.has_value());
            if (received->has_value()) {
                return true;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        return false;
    };
    NX_CHECK(receive_claim()); // claim published during creation
    // @scenario phm/identity#A lost claim is retried
    // @scenario phm/supervised-entity#A periodic claim repairs a lost one
    NX_CHECK(periodic->report_checkpoint(1).has_value());
    NX_CHECK(receive_claim()); // re-claim published by the zero interval
}

static void check_supervised_entity_channel_faults(com::Node& node,
                                                   const com::ServiceName& checkpoint_name,
                                                   const com::ServiceName& health_name) {
    static_cast<void>(node);
    static_cast<void>(checkpoint_name);
    static_cast<void>(health_name);
#if defined(NEXIGEN_ENABLE_FAULT_INJECTION)
    // Each channel open is faultable, so every creation failure branch is
    // reachable without an incompatible live service.
    const auto fault_claim = com::ServiceName::create("Nexigen/Test/EntityClaimFault");
    const auto fault_event = com::ServiceName::create("Nexigen/Test/EntityClaimFaultEvent");
    NX_CHECK(fault_claim.has_value() && fault_event.has_value());
    const phm::ClaimConfig claim_config_fault{*fault_claim, *fault_event};
    nexigen::core::fault_injection::set_fault_hook(phm_fault_hook);
    g_phm_fault_enabled = true;
    g_phm_fault_point = nexigen::core::fault_injection::FaultPoint::Phm_checkpoint_channel;
    NX_CHECK(
        !phm::SupervisedEntity::create(node, "conflict", checkpoint_name, health_name).has_value());
    g_phm_fault_point = nexigen::core::fault_injection::FaultPoint::Phm_health_channel;
    NX_CHECK(
        !phm::SupervisedEntity::create(node, "conflict", checkpoint_name, health_name).has_value());
    g_phm_fault_point = nexigen::core::fault_injection::FaultPoint::Phm_claim_channel;
    NX_CHECK(!phm::SupervisedEntity::create(node, "conflict", checkpoint_name, health_name,
                                            claim_config_fault)
                  .has_value());
    g_phm_fault_point = nexigen::core::fault_injection::FaultPoint::Phm_claim_send;
    NX_CHECK(!phm::SupervisedEntity::create(node, "conflict", checkpoint_name, health_name,
                                            claim_config_fault)
                  .has_value());
    g_phm_fault_enabled = false;
    nexigen::core::fault_injection::set_fault_hook(nullptr);
#endif
}

void test_supervised_entity() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    const auto checkpoint_name = com::ServiceName::create("Nexigen/Test/AppCheckpoints");
    const auto health_name = com::ServiceName::create("Nexigen/Test/AppHealth");
    NX_CHECK(checkpoint_name.has_value());
    NX_CHECK(health_name.has_value());

    // @scenario phm/supervised-entity#Entity opens its channels
    auto entity = phm::SupervisedEntity::create(*node, "camera", *checkpoint_name, *health_name);
    NX_CHECK(entity.has_value());
    NX_CHECK(entity->app_name() == "camera");

    // Checkpoint reporting reaches the daemon-side listener.
    // @scenario phm/supervised-entity#Checkpoint reaches the daemon
    auto checkpoint_listener = com::EventListener::create(*node, *checkpoint_name);
    NX_CHECK(checkpoint_listener.has_value());
    NX_CHECK(entity->report_checkpoint(7).has_value());
    bool checkpoint_seen = false;
    const auto collected = checkpoint_listener->try_wait(
        [&](com::EventId id) { checkpoint_seen = id.as_value() == 7U; });
    NX_CHECK(collected.has_value());
    NX_CHECK(checkpoint_seen);

    check_supervised_entity_sequence(*node);

    // Health reporting reaches the daemon-side listener.
    // @scenario phm/supervised-entity#Fault is reported
    auto health_listener = com::EventListener::create(*node, *health_name);
    NX_CHECK(health_listener.has_value());
    NX_CHECK(entity->report_health(phm::HealthState::Error).has_value());
    bool health_seen = false;
    const auto collected_health = health_listener->try_wait([&](com::EventId id) {
        health_seen = id.as_value() == static_cast<std::uint64_t>(phm::HealthState::Error);
    });
    NX_CHECK(collected_health.has_value());
    NX_CHECK(health_seen);

    check_supervised_entity_group_state(*node, *entity);
    check_supervised_entity_claims(*node, *entity, *checkpoint_name, *health_name);
    check_supervised_entity_periodic_claim(*node, *checkpoint_name, *health_name);
    check_supervised_entity_channel_faults(*node, *checkpoint_name, *health_name);

    // An invalid group name is a caller error, not an absent state.
    NX_CHECK(!entity->current_group_state(std::string(300, 'x')).has_value());

    // Diagnostics.
    // @scenario phm/supervised-entity#Entity renders its state
    const std::string text = entity->to_string();
    NX_CHECK(text.find("camera") != std::string::npos);
    NX_CHECK(text.find("last_checkpoint=7") != std::string::npos);
    NX_CHECK(text.find("Error") != std::string::npos);
    NX_CHECK(phm::to_string(*entity) == text);
    NX_CHECK(std::format("{}", *entity) == text);
}

bool wait_thread_ready(const phm::FaultStorage& storage) {
    for (int i = 0; i < 2000 && !storage.thread_ready(); ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return storage.thread_ready();
}

void test_thread_spec() {
    std::uint64_t available = 0U;
    if (!nexigen::runtime::affinity::self_affinity(available) || available == 0U) {
        return;
    }
    const std::uint64_t first = available & (~available + 1ULL);
    const std::uint64_t rest = available & ~first;
    const std::uint64_t second = rest == 0U ? first : (rest & (~rest + 1ULL));

    nexigen::runtime::ThreadSpec bg{};
    NX_CHECK(bg.set_name("phm-bg").has_value());
    bg.set_cpus(nexigen::runtime::CpuSet::from_core_mask(first));

    nexigen::runtime::ThreadSpec storage{};
    NX_CHECK(storage.set_name("phm-store").has_value());
    storage.set_cpus(nexigen::runtime::CpuSet::from_core_mask(second));

    const std::string path_a =
        "/tmp/opencode/phm_thread_spec_a_" + std::to_string(static_cast<unsigned long>(::getpid()));
    const std::string path_b =
        "/tmp/opencode/phm_thread_spec_b_" + std::to_string(static_cast<unsigned long>(::getpid()));
    const std::string path_c =
        "/tmp/opencode/phm_thread_spec_c_" + std::to_string(static_cast<unsigned long>(::getpid()));
    {
        phm::FaultStorage primary(path_a, nexigen::runtime::effective_thread_spec(storage, bg));
        NX_CHECK(wait_thread_ready(primary));
        NX_CHECK((primary.thread_report().applied() &
                  nexigen::runtime::ThreadApplyReport::name_mask) != 0U);
        NX_CHECK((primary.thread_mask() & second) != 0U);
    }
    {
        // @scenario phm/manifest#Empty storage spec inherits the background fallback
        phm::FaultStorage fallback(
            path_b, nexigen::runtime::effective_thread_spec(nexigen::runtime::ThreadSpec{}, bg));
        NX_CHECK(wait_thread_ready(fallback));
        NX_CHECK((fallback.thread_report().applied() &
                  nexigen::runtime::ThreadApplyReport::name_mask) != 0U);
        NX_CHECK((fallback.thread_mask() & first) != 0U);
    }
    std::uint64_t inherited = 0U;
    NX_CHECK(nexigen::runtime::affinity::self_affinity(inherited).has_value());
    {
        // @scenario phm/manifest#Empty specs preserve inherited attributes
        phm::FaultStorage neutral(
            path_c, nexigen::runtime::effective_thread_spec(nexigen::runtime::ThreadSpec{},
                                                            nexigen::runtime::ThreadSpec{}));
        NX_CHECK(wait_thread_ready(neutral));
        NX_CHECK(neutral.thread_report().requested() == 0U);
        NX_CHECK(neutral.thread_mask() == inherited);
    }
    static_cast<void>(std::remove(path_a.c_str()));
    static_cast<void>(std::remove(path_b.c_str()));
    static_cast<void>(std::remove(path_c.c_str()));
}

void test_recovery_payloads() {
    nexigen::contracts::RecoveryRequest request{};
    request.action = nexigen::contracts::RecoveryAction::RestartProcess;
    request.request_id = 7;
    request.pid = 42;
    std::snprintf(request.name, sizeof(request.name), "%s", "camera");
    std::snprintf(request.function_group, sizeof(request.function_group), "%s", "adas");
    nlohmann::json request_json;
    to_json(request_json, request);
    nexigen::contracts::RecoveryRequest request_back{};
    from_json(request_json, request_back);
    NX_CHECK(request_back.request_id == 7U);
    NX_CHECK(request_back.pid == 42U);
    NX_CHECK(std::string_view(request_back.name) == "camera");
    NX_CHECK(std::string_view(request_back.function_group) == "adas");
    NX_CHECK(request_back.action == nexigen::contracts::RecoveryAction::RestartProcess);
    nexigen::contracts::RecoveryRequest untouched{};
    untouched.request_id = 99;
    from_json(nlohmann::json::array(), untouched);
    NX_CHECK(untouched.request_id == 99U);

    nexigen::contracts::RecoveryResponse response{
        7, nexigen::contracts::RecoveryOutcome::Rejected,
        nexigen::contracts::RecoveryReason::NotOperational};
    nlohmann::json response_json;
    to_json(response_json, response);
    nexigen::contracts::RecoveryResponse response_back{};
    from_json(response_json, response_back);
    NX_CHECK(response_back.request_id == 7U);
    NX_CHECK(response_back.outcome == nexigen::contracts::RecoveryOutcome::Rejected);
    NX_CHECK(response_back.reason == nexigen::contracts::RecoveryReason::NotOperational);
    NX_CHECK(response.to_string().find("NotOperational") != std::string::npos);
    NX_CHECK(std::format("{}", response) == response.to_string());

    nexigen::contracts::RecoveryAck ack{9, nexigen::contracts::RecoveryOutcome::Accepted,
                                        nexigen::contracts::RecoveryReason::None};
    nlohmann::json ack_json;
    to_json(ack_json, ack);
    nexigen::contracts::RecoveryAck ack_back{};
    from_json(ack_json, ack_back);
    NX_CHECK(ack_back.request_id == 9U);
    NX_CHECK(ack_back.outcome == nexigen::contracts::RecoveryOutcome::Accepted);
    NX_CHECK(std::format("{}", ack) == ack.to_string());

    nexigen::contracts::RecoveryNotification notification{};
    notification.request_id = 11;
    std::snprintf(notification.function_group, sizeof(notification.function_group), "%s", "motion");
    NX_CHECK(notification.to_string().find("motion") != std::string::npos);
    NX_CHECK(std::format("{}", notification) == notification.to_string());
}
