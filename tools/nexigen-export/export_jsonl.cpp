// nexigen::export — JSONL conversion, typed payloads and time-base mapping.
#include "export_internal.hpp"

namespace nexigen::exportc {

[[nodiscard]] std::string hex(std::span<const std::byte> bytes) {
    static constexpr char digits[] = "0123456789abcdef";
    std::string out;
    out.reserve(bytes.size() * 2U);
    for (const std::byte byte : bytes) {
        const auto value = static_cast<std::uint8_t>(byte);
        out.push_back(digits[value >> 4U]);
        out.push_back(digits[value & 0x0FU]);
    }
    return out;
}

struct JsonlContext {
    std::ostream* output{nullptr};
    const std::vector<nexigen::recorder::DatasetField>* fields{nullptr};
    std::span<const std::uint8_t> descriptor{};
    std::string_view encoding{};
    const nexigen::recorder::TimeBaseResolver* resolver{nullptr};
    const DatasetInfo* dataset{nullptr};
    std::string_view boot_token{};
    bool failed{false};
};

/// @brief Decode one payload into `out` when the record type and size match.
///
/// @tparam T Wire struct with an ADL `to_json`.
/// @param header Record header.
/// @param payload Record payload.
/// @param expected Record type tag of `T`.
/// @param out Destination JSON.
/// @return `true` when the payload was decoded.
template <class T>
[[nodiscard]] bool copy_typed(const RecordHeader& header, std::span<const std::byte> payload,
                              RecordType expected, nlohmann::json& out) {
    if (header.type != static_cast<std::uint16_t>(expected) || payload.size() != sizeof(T)) {
        return false;
    }
    T frame{};
    std::memcpy(&frame, payload.data(), sizeof(frame));
    out = frame;
    return true;
}

[[nodiscard]] bool typed_payload(const RecordHeader& header, std::span<const std::byte> payload,
                                 nlohmann::json& out) {
    return copy_typed<nexigen::logging::LogFrame>(header, payload, RecordType::LogFrame, out) ||
           copy_typed<nexigen::metrics::MetricFrame>(header, payload, RecordType::MetricFrame,
                                                     out) ||
           copy_typed<nexigen::tracing::SpanFrame>(header, payload, RecordType::SpanFrame, out) ||
           copy_typed<nexigen::recorder::VideoFrameRef>(header, payload, RecordType::VideoFrameRef,
                                                        out) ||
           copy_typed<nexigen::recorder::VideoStreamConfig>(header, payload,
                                                            RecordType::VideoStreamConfig, out) ||
           copy_typed<nexigen::recorder::GapMarkerPayload>(header, payload, RecordType::GapMarker,
                                                           out) ||
           copy_typed<nexigen::recorder::TimeSyncPayload>(header, payload, RecordType::TimeSync,
                                                          out) ||
           copy_typed<nexigen::recorder::TimeBasePayload>(header, payload, RecordType::TimeBase,
                                                          out) ||
           copy_typed<nexigen::chrono::TimeSnapshot>(header, payload, RecordType::TimeSnapshot,
                                                     out);
}

/// @brief Native-domain resolution of one record.
struct NativeResolution {
    std::uint64_t canonical{0}; ///< Hub instant after the forward map.
    std::uint64_t ticks{0};     ///< Raw native value from the payload.
    std::uint16_t domain_id{0}; ///< Resolved source domain id.
    bool resolved{false};       ///< A forward row covered the value.
};

/// @brief Hub domain id; a value in this domain needs no forward map.
constexpr std::uint16_t kHubDomainId =
    static_cast<std::uint16_t>(nexigen::chrono::TimeDomain::MonotonicRaw);

/// @brief Resolve a dataset's declared native domain to an id.
///
/// @param dataset Inventory entry carrying the channel declaration.
/// @param known Set when the declaration named a domain.
/// @return Domain id, or zero when the name is unknown.
[[nodiscard]] std::uint16_t declared_domain_id(const DatasetInfo& dataset, bool& known) noexcept {
    if (dataset.domain_id != 0U) {
        known = true;
        return dataset.domain_id;
    }
    nexigen::chrono::TimeDomain parsed = nexigen::chrono::TimeDomain::MonotonicRaw;
    if (!nexigen::chrono::from_string(dataset.native_domain, parsed)) {
        known = false;
        return 0U;
    }
    known = true;
    return static_cast<std::uint16_t>(parsed);
}

/// @brief Find the hardware counter value inside a decoded payload.
[[nodiscard]] bool native_ticks_of(const nlohmann::json& line, std::uint64_t& ticks) noexcept {
    const auto payload = line.find("payload");
    if (payload == line.end() || !payload->is_object()) {
        return false;
    }
    auto value = payload->find("native_ticks");
    if (value == payload->end()) {
        value = payload->find("ticks");
    }
    if (value == payload->end() || !value->is_number_unsigned()) {
        return false;
    }
    ticks = value->get<std::uint64_t>();
    return true;
}

/// @brief Map a record's native instant into the hub domain.
[[nodiscard]] NativeResolution resolve_native_instant(const JsonlContext& state,
                                                      const nlohmann::json& line) noexcept {
    NativeResolution result{};
    if (state.dataset == nullptr || state.resolver == nullptr) {
        return result;
    }
    bool known = false;
    const std::uint16_t domain_id = declared_domain_id(*state.dataset, known);
    if (!known || domain_id == kHubDomainId || !native_ticks_of(line, result.ticks)) {
        return result;
    }
    const auto mapped =
        state.resolver->canonical_from_native(domain_id, state.dataset->domain_epoch, result.ticks);
    if (!mapped.has_value() || *mapped < 0) {
        return result;
    }
    result.canonical = static_cast<std::uint64_t>(*mapped);
    result.domain_id = domain_id;
    result.resolved = true;
    return result;
}

void apply_time_base(const JsonlContext* state, const RecordHeader& header, nlohmann::json& line) {
    line["canonical_ns"] = header.commit_mono_ns;
    if (state == nullptr) {
        return;
    }
    if (state->resolver == nullptr || state->resolver->empty()) {
        // Legacy session: only the embedded TimeSync record existed.
        line["time_base"] = "legacy";
        return;
    }
    if (state->resolver->saw_legacy_payload()) {
        // The session carries the retired payload layout; it cannot be resolved
        // by the current contract.
        line["time_base"] = "legacy";
        return;
    }
    if (const auto boot = state->resolver->boot_token(); boot.has_value()) {
        char text[nexigen::chrono::boot_token_text_size + 1U]{};
        static_cast<void>(nexigen::chrono::format_boot_token(*boot, text));
        line["boot"] = std::string(std::string_view(text, nexigen::chrono::boot_token_text_size));
    }
    std::uint64_t canonical = header.commit_mono_ns;
    const NativeResolution native = resolve_native_instant(*state, line);
    if (native.resolved) {
        canonical = native.canonical;
        line["native_ns"] = native.ticks;
        line["native_domain"] = state->dataset->native_domain;
        line["domain_id"] = native.domain_id;
        line["domain_epoch"] = state->dataset->domain_epoch;
    }
    const auto utc = state->resolver->utc_from_canonical(canonical);
    if (!utc.has_value()) {
        if (native.resolved) {
            line["canonical_ns"] = canonical;
        }
        line["time_base"] = "unresolved";
        return;
    }
    line["canonical_ns"] = canonical;
    line["utc_ns"] = static_cast<std::uint64_t>(*utc);
    char iso[31]{};
    nexigen::chrono::format_utc_iso8601_ns(*utc, iso);
    line["utc"] = std::string(std::string_view(iso, 30U));
    if (const auto tai = state->resolver->tai_from_canonical(canonical); tai.has_value()) {
        line["tai_ns"] = static_cast<std::uint64_t>(*tai);
    }
    line["time_base"] = "resolved";
}

nlohmann::json make_line(const RecordHeader& header, std::span<const std::byte> payload,
                         std::uint64_t offset, const JsonlContext* state) {
    nlohmann::json line{};
    line["type"] = static_cast<std::uint16_t>(header.type);
    line["channel"] = header.channel_id;
    line["sequence"] = header.sequence;
    line["publisher_id"] = header.publisher_id;
    line["commit_mono_ns"] = header.commit_mono_ns;
    line["offset"] = offset;
    nlohmann::json decoded{};
    if (typed_payload(header, payload, decoded)) {
        line["payload"] = std::move(decoded);
    } else if (state != nullptr && state->fields != nullptr && !state->encoding.empty()) {
        const auto view = nexigen::recorder::decode_payload(state->encoding, state->descriptor,
                                                            *state->fields, payload);
        if (view.has_value() && view->kind == nexigen::recorder::PayloadKind::Json) {
            auto parsed = nlohmann::json::parse(view->text, nullptr, false);
            if (!parsed.is_discarded()) {
                line["payload"] = std::move(parsed);
                line["encoding"] = state->encoding;
            }
        } else if (view.has_value()) {
            line["payload_base64"] = view->text;
            line["encoding"] = state->encoding;
        } else {
            line["decode_error"] = nexigen::core::to_string(view.error());
            line["encoding"] = state->encoding;
        }
    }
    if (!line.contains("payload") && !line.contains("payload_base64")) {
        line["payload_hex"] = hex(payload);
    }
    apply_time_base(state, header, line);
    return line;
}

bool jsonl_visitor(void* context, const RecordHeader& header, std::span<const std::byte> payload,
                   std::uint64_t offset) {
    auto& state = *static_cast<JsonlContext*>(context);
    const auto line = make_line(header, payload, offset, &state);
    (*state.output) << line.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace) << '\n';
    if (!*state.output) {
        state.failed = true;
        return false;
    }
    return true;
}

struct TimeBaseCollector {
    nexigen::recorder::TimeBaseResolver resolver{};
};

bool time_base_visitor(void* context, const RecordHeader& header,
                       std::span<const std::byte> payload, std::uint64_t /*offset*/) {
    auto& collector = *static_cast<TimeBaseCollector*>(context);
    if (header.type == static_cast<std::uint16_t>(RecordType::TimeBase) &&
        payload.size() == sizeof(nexigen::recorder::TimeBasePayload)) {
        nexigen::recorder::TimeBasePayload entry{};
        std::memcpy(&entry, payload.data(), sizeof(entry));
        static_cast<void>(collector.resolver.add(entry));
        return true;
    }
    if (header.type == static_cast<std::uint16_t>(RecordType::TimeSnapshot) &&
        payload.size() == sizeof(nexigen::chrono::TimeSnapshot)) {
        nexigen::chrono::TimeSnapshot snapshot{};
        std::memcpy(&snapshot, payload.data(), sizeof(snapshot));
        collector.resolver.add_snapshot(snapshot);
        return true;
    }
    return true;
}

[[nodiscard]] nexigen::recorder::TimeBaseResolver read_time_base(const SessionReader& reader) {
    TimeBaseCollector collector{};
    static_cast<void>(reader.for_each(0, false, 0, 0, false, time_base_visitor, &collector));
    return std::move(collector.resolver);
}

int export_jsonl(const SessionReader& reader, const Options& options,
                 const std::vector<const DatasetInfo*>& datasets) {
    if (options.output.empty()) {
        std::fprintf(stderr, "nexigen-export: jsonl output requires --output\n");
        return 2;
    }
    std::ofstream file(options.output, std::ios::trunc);
    if (!file) {
        std::fprintf(stderr, "nexigen-export: cannot open output: %s\n", options.output.c_str());
        return 1;
    }
    std::ostream* output = &file;
    const nexigen::recorder::TimeBaseResolver resolver = read_time_base(reader);
    for (const DatasetInfo* dataset : datasets) {
        JsonlContext context{};
        context.output = output;
        context.fields = &dataset->fields;
        context.encoding = dataset->schema_encoding;
        context.resolver = &resolver;
        context.dataset = dataset;
        context.boot_token = reader.manifest().boot_token;
        if (const auto* schema = find_schema(reader, dataset->schema_id); schema != nullptr) {
            context.descriptor = schema->data;
        }
        const auto status =
            visit_dataset(reader, options, dataset->channel_id, jsonl_visitor, &context);
        if (!status.has_value() || context.failed) {
            std::fprintf(stderr, "nexigen-export: extraction failed for channel %u\n",
                         dataset->channel_id);
            return 1;
        }
    }
    output->flush();
    return 0;
}

} // namespace nexigen::exportc
