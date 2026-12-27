/// @file
/// @brief Shared, policy-independent application bootstrap helpers.
///
/// These cold-path functions live in the library rather than in the header:
/// every `Application<Policy>` instantiation calls them, and none of them
/// prints a failure. The cause travels back as `ApplicationCreateError` text;
/// the CLI layer decides what to show.
///
/// @note Spec `app/compile-surface`, requirement "Library headers do not write
///       to stderr".
#include <chrono>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <new>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <nexigen/app/application_create_error.hpp>
#include <nexigen/app/app_settings.hpp>
#include <nexigen/app/command_line.hpp>
#include <nexigen/app/detail/application_impl_definitions.hpp>
#include <nexigen/app/detail/embedded_time_base.hpp>
#include <nexigen/app/supervision_channels.hpp>
#include <nexigen/app/supervision_settings.hpp>
#include <nexigen/com/event/event_consumer_set.hpp>
#include <nexigen/com/field/field.hpp>
#include <nexigen/com/pubsub/client.hpp>
#include <nexigen/com/pubsub/loss_info.hpp>
#include <nexigen/com/pubsub/node.hpp>
#include <nexigen/com/pubsub/run_scope.hpp>
#include <nexigen/com/pubsub/service_name.hpp>
#include <nexigen/contracts/app_state.hpp>
#include <nexigen/contracts/group_state_payload.hpp>
#include <nexigen/contracts/trigger_request.hpp>
#include <nexigen/contracts/trigger_response.hpp>
#include <nexigen/core/result.hpp>
#include <nexigen/phm/health_state.hpp>
#include <nexigen/phm/supervised_entity.hpp>
#include <nexigen/sm/application_state_reporter.hpp>
#include <nexigen/contracts/sm_status_snapshot.hpp>
#include <nexigen/tracing/tracing_settings.hpp>

namespace nexigen::app::detail {

void report_lifecycle_bootstrap_failure(std::string_view message) noexcept {
    std::fprintf(stderr, "OBS-BOOT app: %.*s\n", static_cast<int>(message.size()), message.data());
}

namespace {
[[nodiscard]] std::uint64_t monotonic_raw_now_ns() noexcept {
    ::timespec ts{};
    if (::clock_gettime(CLOCK_MONOTONIC_RAW, &ts) != 0) {
        return 0U;
    }
    return static_cast<std::uint64_t>(ts.tv_sec) * 1'000'000'000ULL +
           static_cast<std::uint64_t>(ts.tv_nsec);
}

[[nodiscard]] ApplicationCreateError invalid_argument(std::string message) {
    return ApplicationCreateError{core::ErrorCode::InvalidArgument, std::move(message)};
}

[[nodiscard]] bool is_identity_option(std::string_view name) noexcept {
    return name == "--app-name" || name == "-an" || name == "--app-id" || name == "-ai" ||
           name == "--log-level" || name == "-lgl";
}

[[nodiscard]] std::optional<ApplicationCreateError>
apply_identity_value(std::string_view name, std::string_view value,
                     app::CommandLineOptions& options) {
    if (name == "--app-name" || name == "-an") {
        options.app_name = std::string(value);
        return std::nullopt;
    }
    if (name == "--app-id" || name == "-ai") {
        options.app_id = std::string(value);
        return std::nullopt;
    }
    core::LogLevel level = core::LogLevel::Info;
    if (!core::from_string(value, level)) {
        return invalid_argument("app: invalid --log-level\n");
    }
    options.log_level = level;
    return std::nullopt;
}

[[nodiscard]] std::optional<ApplicationCreateError>
apply_adjacent_short(std::string_view token, app::CommandLineOptions& options, bool& handled) {
    handled = false;
    if (token.size() > 3U && token.starts_with("-ai") && token[3] != '=') {
        options.app_id = std::string(token.substr(3));
        handled = true;
        return std::nullopt;
    }
    if (token.size() > 3U && token.starts_with("-an") && token[3] != '=') {
        options.app_name = std::string(token.substr(3));
        handled = true;
        return std::nullopt;
    }
    if (token.size() > 4U && token.starts_with("-lgl") && token[4] != '=') {
        handled = true;
        return apply_identity_value("--log-level", token.substr(4), options);
    }
    return std::nullopt;
}

[[nodiscard]] std::optional<ApplicationCreateError>
populate_validated_settings(LoadedSettings& loaded) noexcept {
    std::string_view failure_field{};
    auto validated = app::make_validated_app_settings(loaded.settings, &failure_field);
    if (!validated) {
        return invalid_argument("app: supervision channel configuration is invalid\n");
    }
    loaded.validated_settings =
        std::make_shared<const app::ValidatedAppSettings>(std::move(*validated));
    return std::nullopt;
}

[[nodiscard]] std::optional<ApplicationCreateError>
consume_identity_token(int argc, const char* const argv[], int& i,
                       app::CommandLineOptions& options) {
    const std::string_view token = argv[i] == nullptr ? std::string_view{} : argv[i];
    bool adjacent = false;
    if (auto error = apply_adjacent_short(token, options, adjacent); error) {
        return error;
    }
    if (adjacent) {
        return std::nullopt;
    }
    std::string_view name = token;
    std::string_view value{};
    const std::size_t equals = token.find('=');
    if (equals != std::string_view::npos) {
        name = token.substr(0, equals);
        value = token.substr(equals + 1);
    }
    if (!is_identity_option(name)) {
        return invalid_argument("app: unknown option " + std::string(name) + "\n");
    }
    if (value.empty()) {
        if (i + 1 >= argc || argv[i + 1] == nullptr) {
            return invalid_argument("app: " + std::string(name) + " requires a value\n");
        }
        value = argv[++i];
    }
    return apply_identity_value(name, value, options);
}

[[nodiscard]] core::Result<LoadedSettings, ApplicationCreateError>
parse_identity_only(int argc, const char* const argv[], app::Settings& out) {
    app::CommandLineOptions options{};
    for (int i = 1; i < argc; ++i) {
        const std::string_view token = argv[i] == nullptr ? std::string_view{} : argv[i];
        if (token == "--") {
            if (i + 1 < argc) {
                return std::unexpected(invalid_argument("app: unexpected positional argument\n"));
            }
            break;
        }
        if (token == "-h" || token == "--help") {
            print_usage();
            return LoadedSettings{out, true};
        }
        if (auto error = consume_identity_token(argc, argv, i, options); error) {
            return std::unexpected(*error);
        }
    }
    app::apply_to(options, out);
    if (!options.app_id.empty() && out.app_id().empty()) {
        return std::unexpected(invalid_argument("app: invalid --app-id\n"));
    }
    return LoadedSettings{out, false};
}

[[nodiscard]] core::Result<LoadedSettings, ApplicationCreateError>
load_directory_settings(int argc, const char* const argv[]) noexcept {
    auto parsed = app::parse_command_line(argc, argv);
    if (!parsed) {
        return std::unexpected(invalid_argument("app: " + parsed.error().to_string() + "\n"));
    }
    LoadedSettings loaded{};
    if (parsed->help) {
        print_usage();
        loaded.help_requested = true;
        return loaded;
    }
    auto result = app::load_app_settings(*parsed, loaded.settings);
    if (!result) {
        return std::unexpected(ApplicationCreateError{
            result.error(),
            format_settings_diagnostics(loaded.settings) +
                "app: settings failed: " + std::string(core::to_string(result.error())) + "\n"});
    }
    if (auto error = populate_validated_settings(loaded); error) {
        return std::unexpected(*error);
    }
    return loaded;
}

} // namespace

void EmbeddedTimeBaseDeleter::operator()(EmbeddedTimeBase* base) const noexcept {
    delete base;
}

EmbeddedTimeBaseGuard::~EmbeddedTimeBaseGuard() = default;

ApplicationRunScopeCheck application_run_scope_from_env() noexcept {
    auto scope = com::run_scope_from_env_if_present();
    if (!scope.has_value()) {
        return ApplicationRunScopeCheck{false, {}};
    }
    if (!scope->has_value()) {
        return ApplicationRunScopeCheck{true, {}};
    }
    return ApplicationRunScopeCheck{true, std::string((*scope)->run_id_view())};
}

bool EmbeddedTimeBaseGuard::initialize(std::string_view suffix) noexcept {
    base_.reset(new (std::nothrow) EmbeddedTimeBase(suffix));
    return base_ != nullptr && base_->is_open();
}

bool EmbeddedTimeBaseGuard::is_open() const noexcept {
    return base_ != nullptr && base_->is_open();
}

const std::string& EmbeddedTimeBaseGuard::name() const noexcept {
    static const std::string empty{};
    return base_ != nullptr ? base_->name() : empty;
}

/// @brief Compiled wait-set state behind `ApplicationConsumerSet`.
class ApplicationConsumerSet::Impl {
public:
    explicit Impl(com::Node& node) noexcept : set(node) {}

    com::EventConsumerSet<16> set;
};

ApplicationConsumerSet::ApplicationConsumerSet() noexcept = default;
ApplicationConsumerSet::~ApplicationConsumerSet() = default;

bool ApplicationConsumerSet::initialize(com::Node& node) noexcept {
    impl_.reset(new (std::nothrow) Impl(node));
    return impl_ != nullptr && static_cast<bool>(impl_->set);
}

bool ApplicationConsumerSet::valid() const noexcept {
    return impl_ != nullptr && static_cast<bool>(impl_->set);
}

bool ApplicationConsumerSet::attach(com::IEventConsumer& consumer) noexcept {
    return impl_ != nullptr && impl_->set.attach(consumer).has_value();
}

bool ApplicationConsumerSet::drain_all() noexcept {
    return impl_ != nullptr && impl_->set.drain_all().has_value();
}

bool ApplicationConsumerSet::wait_for(std::chrono::milliseconds timeout) noexcept {
    return impl_ != nullptr && impl_->set.wait_for(timeout).has_value();
}

std::size_t loss_count(const com::LossInfo& loss) noexcept {
    return loss.lost_count;
}

std::string format_settings_diagnostics(const Settings& settings) {
    std::string text;
    const auto append = [&text](const std::vector<core::SettingsDiagnostic>& diagnostics) {
        for (const core::SettingsDiagnostic& diagnostic : diagnostics) {
            text += "app: settings diagnostic ";
            text += diagnostic.to_string();
            text += "\n";
        }
    };
    append(settings.logging().diagnostics());
    append(settings.metrics().diagnostics());
    append(settings.tracing().diagnostics());
    append(settings.chrono().diagnostics());
    return text;
}

void print_usage() noexcept {
    constexpr std::string_view usage =
        "Usage: <program> --app-id <id> [--app-name <name>] [--log-level <level>]\n"
        "       [--settings <dir>]\n"
        "Defaults and NEXIGEN_* overrides apply when no settings directory is supplied.\n";
    static_cast<void>(std::fwrite(usage.data(), 1U, usage.size(), stdout));
}

void enable_default_metric_cadence(LoadedSettings& loaded) noexcept {
    if (loaded.settings.metrics().options().collect_interval() != std::chrono::nanoseconds{0}) {
        return;
    }
    auto options_builder = metrics::Settings::Options::Builder(loaded.settings.metrics().options());
    options_builder.set_collect_interval(std::chrono::seconds{1});
    auto options = options_builder.build();
    if (!options) {
        return;
    }
    metrics::Settings::Builder metrics_builder(loaded.settings.metrics());
    metrics_builder.set_options(std::move(*options));
    auto updated_metrics = metrics_builder.build();
    if (!updated_metrics) {
        return;
    }
    app::Settings::Builder app_builder(loaded.settings);
    app_builder.set_metrics(std::move(*updated_metrics));
    auto updated_app = app_builder.build();
    if (updated_app) {
        loaded.settings = std::move(*updated_app);
    }
}

void apply_default_app_name(LoadedSettings& loaded, std::string_view app_name) noexcept {
    if (!loaded.settings.app_name().empty()) {
        return;
    }
    app::Settings::Builder app_builder(loaded.settings);
    app_builder.set_app_name(std::string(app_name));
    auto updated_app = app_builder.build();
    if (updated_app) {
        loaded.settings = std::move(*updated_app);
    }
}

core::Result<LoadedSettings, ApplicationCreateError>
load_or_default_settings(int argc, const char* const argv[], std::string_view app_name) noexcept {
    bool has_directory = false;
    for (int i = 1; i < argc; ++i) {
        const std::string_view token = argv[i] == nullptr ? std::string_view{} : argv[i];
        if (token == "--") {
            break;
        }
        if (token.starts_with("-s") || token.starts_with("--settings")) {
            has_directory = true;
            break;
        }
    }
    LoadedSettings loaded{};
    if (has_directory) {
        return load_directory_settings(argc, argv);
    }

    const core::Status result = app::load_app_settings(app::AppSettingsPaths{}, loaded.settings);
    if (!result) {
        return std::unexpected(ApplicationCreateError{
            result.error(),
            format_settings_diagnostics(loaded.settings) +
                "app: settings failed: " + std::string(core::to_string(result.error())) + "\n"});
    }
    // The aggregate default has metric harvesting disabled (interval 0). A
    // standalone quickstart still expects its counters to reach the recorder,
    // so the no-settings path enables the normal one-second harvest cadence
    // unless a documented environment override selected a cadence already.
    enable_default_metric_cadence(loaded);
    auto parsed = parse_identity_only(argc, argv, loaded.settings);
    if (!parsed) {
        return std::unexpected(parsed.error());
    }
    apply_default_app_name(*parsed, app_name);
    if (auto error = populate_validated_settings(*parsed); error) {
        return std::unexpected(*error);
    }
    return *parsed;
}

// --- ApplicationSupervision compiled declaration surface -------------------

/// @brief Owned supervision channels and optional PHM/EM/SM handles.
///
/// Supervision is enabled when the loaded snapshot `supervision.function_group`
/// or the `NEXIGEN_FUNCTION_GROUP` environment fallback is non-empty; the
/// snapshot group takes precedence over the environment value.
class ApplicationSupervision::Impl {
public:
    /// @brief Copy a bounded name into a fixed SM request buffer.
    template <std::size_t N>
    [[nodiscard]] static bool fill_name(char (&destination)[N], std::string_view text) noexcept {
        if (text.size() >= N) {
            return false;
        }
        for (std::size_t index = 0; index < text.size(); ++index) {
            destination[index] = text[index];
        }
        destination[text.size()] = '\0';
        return true;
    }

    /// @brief Open the readiness reporter in suite or standalone mode.
    [[nodiscard]] static com::Result<nexigen::sm::ApplicationStateReporter>
    create_readiness_reporter(com::Node& node, std::string_view run_id,
                              std::string_view app_name) noexcept {
        if (run_id.empty()) {
            return nexigen::sm::ApplicationStateReporter::create_standalone(
                node, app_name, "Nexigen/EM/State/" + std::string(app_name));
        }
        return nexigen::sm::ApplicationStateReporter::create_for_run(node, run_id, app_name);
    }

    /// @brief Build the optional PHM claim configuration from resolved names.
    [[nodiscard]] static core::Result<std::optional<phm::ClaimConfig>, ApplicationCreateError>
    make_claim_config(const SupervisionChannels& channels) noexcept {
        std::optional<phm::ClaimConfig> claim{};
        if (!channels.claim_enabled) {
            return claim;
        }
        auto claim_channel = com::ServiceName::create(channels.claim_channel.c_str());
        if (!claim_channel) {
            return std::unexpected(transport_error(claim_channel.error()));
        }
        auto claim_event = com::ServiceName::create(channels.claim_event.c_str());
        if (!claim_event) {
            return std::unexpected(transport_error(claim_event.error()));
        }
        claim.emplace(phm::ClaimConfig{*claim_channel, *claim_event, channels.claim_interval});
        return claim;
    }

    /// @brief Map a transport failure onto the application's error vocabulary.
    [[nodiscard]] static ApplicationCreateError transport_error(com::Error error) noexcept {
        return ApplicationCreateError::from_transport(error);
    }

    SupervisionChannels channels_{}; ///< Resolved supervision service names.
    com::Node* node_{nullptr};       ///< Borrowed transport node for lazy snapshot open.
    std::optional<phm::SupervisedEntity> supervised_entity_{}; ///< PHM checkpoint/health handle.
    std::optional<nexigen::sm::ApplicationStateReporter> readiness_reporter_{}; ///< EM readiness.
    std::optional<com::FieldListener<nexigen::contracts::SmStatusSnapshot>>
        group_state_reader_{}; ///< SM status snapshot listener.
    std::optional<
        com::Client<nexigen::contracts::TriggerRequest, nexigen::contracts::TriggerResponse>>
        trigger_client_{}; ///< SM trigger.
};

ApplicationSupervision::ApplicationSupervision() noexcept = default;
ApplicationSupervision::~ApplicationSupervision() = default;

core::Result<void, ApplicationCreateError>
ApplicationSupervision::initialize(com::Node& node, const SupervisionSettings& settings,
                                   std::string_view run_id, std::string_view app_id,
                                   std::string_view app_name) noexcept {
    auto validated = make_validated_supervision_settings(settings);
    if (!validated) {
        return std::unexpected(
            invalid_argument("app: supervision channel configuration is invalid\n"));
    }
    return initialize(node, *validated, run_id, app_id, app_name);
}

core::Result<void, ApplicationCreateError>
ApplicationSupervision::initialize(com::Node& node, const ValidatedSupervisionSettings& settings,
                                   std::string_view run_id, std::string_view app_id,
                                   std::string_view app_name) noexcept {
    // The snapshot Function Group enables supervision and wins over the
    // environment fallback; both empty leaves the runtime unsupervised.
    const char* const environment_group = std::getenv("NEXIGEN_FUNCTION_GROUP");
    auto resolved_channels = resolve_supervision_channels(
        settings, run_id, app_id, app_name,
        environment_group == nullptr ? std::string_view{} : std::string_view{environment_group});
    if (!resolved_channels) {
        return std::unexpected(
            invalid_argument("app: supervision channel configuration is invalid\n"));
    }
    SupervisionChannels channels = std::move(*resolved_channels);
    if (!channels.enabled) {
        return {};
    }

    if (!impl_) {
        // Cold active path only: the disabled path never allocates.
        impl_.reset(new (std::nothrow) Impl{});
        if (!impl_) {
            return std::unexpected(ApplicationCreateError{
                core::ErrorCode::ResourceExhausted, "app: supervision state allocation failed\n"});
        }
    }
    impl_->channels_ = std::move(channels);
    impl_->node_ = &node;

    auto checkpoint = com::ServiceName::create(impl_->channels_.checkpoint_service.c_str());
    if (!checkpoint) {
        return std::unexpected(Impl::transport_error(checkpoint.error()));
    }
    auto health = com::ServiceName::create(impl_->channels_.health_service.c_str());
    if (!health) {
        return std::unexpected(Impl::transport_error(health.error()));
    }

    auto claim = Impl::make_claim_config(impl_->channels_);
    if (!claim) {
        return std::unexpected(claim.error());
    }

    auto entity = phm::SupervisedEntity::create(node, app_name, *checkpoint, *health, *claim);
    if (!entity) {
        return std::unexpected(Impl::transport_error(entity.error()));
    }
    impl_->supervised_entity_.emplace(std::move(*entity));

    auto reporter = Impl::create_readiness_reporter(node, run_id, app_name);
    if (!reporter) {
        return std::unexpected(Impl::transport_error(reporter.error()));
    }
    impl_->readiness_reporter_.emplace(std::move(*reporter));

    auto group_name = com::ServiceName::create(impl_->channels_.group_state_service.c_str());
    if (!group_name) {
        return std::unexpected(Impl::transport_error(group_name.error()));
    }
    // The status snapshot may not exist yet when the application starts; an
    // absent snapshot leaves group_state() reporting unavailable instead of
    // failing application creation.
    if (auto reader =
            com::FieldListener<nexigen::contracts::SmStatusSnapshot>::open(node, *group_name);
        reader) {
        impl_->group_state_reader_.emplace(std::move(*reader));
    }

    auto trigger_name = com::ServiceName::create(impl_->channels_.trigger_service.c_str());
    if (!trigger_name) {
        return std::unexpected(Impl::transport_error(trigger_name.error()));
    }
    auto client = com::Client<nexigen::contracts::TriggerRequest,
                              nexigen::contracts::TriggerResponse>::create(node, *trigger_name);
    if (!client) {
        return std::unexpected(Impl::transport_error(client.error()));
    }
    impl_->trigger_client_.emplace(std::move(*client));
    return {};
}

bool ApplicationSupervision::supervised() const noexcept {
    return impl_ && impl_->supervised_entity_.has_value();
}

com::Status ApplicationSupervision::report_checkpoint(std::uint32_t checkpoint_id) noexcept {
    if (!impl_) {
        return std::unexpected(com::Error::InvalidState);
    }
    auto& entity = impl_->supervised_entity_;
    return entity.has_value() ? entity->report_checkpoint(checkpoint_id)
                              : com::Status{std::unexpected(com::Error::InvalidState)};
}

com::Status ApplicationSupervision::report_health(phm::HealthState state) noexcept {
    if (!impl_) {
        return std::unexpected(com::Error::InvalidState);
    }
    auto& entity = impl_->supervised_entity_;
    return entity.has_value() ? entity->report_health(state)
                              : com::Status{std::unexpected(com::Error::InvalidState)};
}

com::Status ApplicationSupervision::report_ready() noexcept {
    if (!impl_) {
        return std::unexpected(com::Error::InvalidState);
    }
    auto& reporter = impl_->readiness_reporter_;
    return reporter.has_value() ? reporter->report(nexigen::contracts::AppState::Running)
                                : com::Status{std::unexpected(com::Error::InvalidState)};
}

com::Result<nexigen::contracts::GroupStatePayload>
ApplicationSupervision::group_state() const noexcept {
    if (!impl_) {
        return std::unexpected(com::Error::InvalidState);
    }
    if (!impl_->group_state_reader_.has_value()) {
        if (impl_->node_ == nullptr) {
            return std::unexpected(com::Error::InvalidState);
        }
        const auto group_name =
            com::ServiceName::create(impl_->channels_.group_state_service.c_str());
        if (!group_name) {
            return std::unexpected(com::Error::InvalidState);
        }
        auto reader = com::FieldListener<nexigen::contracts::SmStatusSnapshot>::open(*impl_->node_,
                                                                                     *group_name);
        if (!reader) {
            return std::unexpected(com::Error::InvalidState);
        }
        impl_->group_state_reader_.emplace(std::move(*reader));
    }
    const nexigen::contracts::SmStatusSnapshot snapshot = impl_->group_state_reader_->get();
    const std::uint64_t now = monotonic_raw_now_ns();
    if (!nexigen::contracts::is_fresh(snapshot, now)) {
        return std::unexpected(com::Error::InvalidState);
    }
    const std::string_view wanted = impl_->channels_.function_group;
    const std::size_t count = snapshot.group_count < nexigen::contracts::kSmStatusMaxGroups
                                  ? static_cast<std::size_t>(snapshot.group_count)
                                  : nexigen::contracts::kSmStatusMaxGroups;
    for (std::size_t i = 0; i < count; ++i) {
        if (snapshot.groups[i].name_text() != wanted) {
            continue;
        }
        nexigen::contracts::GroupStatePayload payload{};
        const std::string_view state = snapshot.groups[i].state_text();
        const std::size_t take =
            state.size() < sizeof(payload.state) - 1U ? state.size() : sizeof(payload.state) - 1U;
        state.copy(payload.state, take);
        payload.state[take] = '\0';
        return payload;
    }
    return std::unexpected(com::Error::InvalidState);
}

com::Result<nexigen::contracts::TriggerResponse>
ApplicationSupervision::trigger(std::string_view target_state, std::string_view requester_id,
                                std::chrono::milliseconds timeout) noexcept {
    if (!impl_) {
        return std::unexpected(com::Error::InvalidState);
    }
    auto& client = impl_->trigger_client_;
    return client.has_value()
           ? [&]() -> com::Result<nexigen::contracts::TriggerResponse> {
                 nexigen::contracts::TriggerRequest request{};
                 if (!Impl::fill_name(request.function_group, impl_->channels_.function_group) ||
                     !Impl::fill_name(request.target_state, target_state) ||
                     !Impl::fill_name(request.requester_id, requester_id)) {
                     return std::unexpected(com::Error::InvalidArgument);
                 }
                 return client->call(request, timeout);
             }()
           : com::Result<nexigen::contracts::TriggerResponse>{std::unexpected(com::Error::InvalidState)};
}

void ApplicationSupervision::shutdown() noexcept {
    if (!impl_) {
        return;
    }
    impl_->trigger_client_.reset();
    impl_->group_state_reader_.reset();
    impl_->readiness_reporter_.reset();
    impl_->supervised_entity_.reset();
}

} // namespace nexigen::app::detail
