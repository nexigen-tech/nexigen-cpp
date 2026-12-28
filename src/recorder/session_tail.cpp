// nexigen::recorder — bounded live .nxrec tail reader.
#include <nexigen/recorder/session_tail.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include <nexigen/recorder/schema_declare.hpp>
#include <nexigen/recorder/channel_declare.hpp>
#include <nexigen/recorder/dataset_info.hpp>
#include <nexigen/recorder/schema_declare.hpp>
#include <nexigen/recorder/session_reader.hpp>
#include <nexigen/core/json_field.hpp>

#include "crc32c_fast.hpp"

namespace nexigen::recorder {

struct SessionTail::Impl {
    enum class ProcessOutcome { NeedMore, SegmentDone, Stop, Error };
    enum class ReadOutcome { Data, EndOfFile, Unavailable };

    struct Budget {
        std::size_t records{0};
        std::size_t gaps{0};
        std::size_t events{0};
        std::uint64_t bytes{0};
        bool stopped{false};
        core::ErrorCode error{core::ErrorCode::Ok};
    };

    std::string path{};                         ///< Absolute session directory.
    SessionTailConfig config{};                 ///< Immutable configuration.
    SessionManifest manifest{};                 ///< Latest manifest view.
    SessionTailStatus status{};                 ///< Public status snapshot.
    bool bare_segment{false};                   ///< True for a bare segment open.
    bool loaded{false};                         ///< Current segment selected.
    bool segment_done{false};                   ///< Footer or missing-file end reached.
    std::uint64_t file_pos{0};                  ///< Next file byte to read.
    std::uint64_t offset{0};                    ///< Byte offset of buffer start.
    std::vector<std::byte> buffer{};            ///< Pending/incomplete bytes from `offset`.
    std::string last_error{};                   ///< Last decode/read error text.
    std::uint32_t unavailable_seq{0xFFFFFFFFU}; ///< Last missing segment reported.
    bool missing_reported{false};

    /// @brief Find a manifest segment by sequence.
    [[nodiscard]] const SegmentInfo* find_segment(std::uint32_t seq) const noexcept {
        for (const SegmentInfo& segment : manifest.segments) {
            if (segment.seq == seq) {
                return &segment;
            }
        }
        return nullptr;
    }

    /// @brief Find the next manifest segment after `seq` (smallest greater seq).
    [[nodiscard]] const SegmentInfo* next_segment_after(std::uint32_t seq) const noexcept {
        const SegmentInfo* best = nullptr;
        for (const SegmentInfo& segment : manifest.segments) {
            if (segment.seq <= seq) {
                continue;
            }
            if (best == nullptr || segment.seq < best->seq) {
                best = &segment;
            }
        }
        return best;
    }

    /// @brief Absolute path of one segment's `.nxrec` file.
    [[nodiscard]] std::string segment_file(const SegmentInfo& segment) const {
        return path + "/" + segment.rec_path;
    }

    /// @brief Re-read `session.json` when following a directory session.
    [[nodiscard]] bool refresh_manifest() noexcept {
        if (bare_segment) {
            return true;
        }
        auto reader = SessionReader::open(path);
        if (!reader) {
            status.flags |= kSessionTailFlagUnavailable;
            return false;
        }
        manifest = reader->manifest();
        status.set_session_id(manifest.session_id);
        return true;
    }

    /// @brief Select the first manifest segment if none is loaded.
    [[nodiscard]] bool select_initial_segment() noexcept {
        if (loaded) {
            return true;
        }
        const SegmentInfo* first = nullptr;
        for (const SegmentInfo& segment : manifest.segments) {
            if (first == nullptr || segment.seq < first->seq) {
                first = &segment;
            }
        }
        if (first == nullptr) {
            status.flags |= kSessionTailFlagUnavailable;
            return false;
        }
        status.current_segment_seq = first->seq;
        loaded = true;
        return true;
    }

    /// @brief Clear per-segment read state for a new segment.
    void reset_segment_state(std::uint32_t seq) noexcept {
        status.current_segment_seq = seq;
        offset = 0;
        file_pos = 0;
        buffer.clear();
        segment_done = false;
        loaded = true;
        missing_reported = false;
        unavailable_seq = 0xFFFFFFFFU;
    }

    /// @brief Maximum bytes one complete record occupies in the pending buffer.
    [[nodiscard]] std::size_t max_buffered_bytes() const noexcept {
        const std::uint64_t payload = max_record_bytes();
        const std::uint64_t header = sizeof(RecordHeader);
        const std::uint64_t total = payload > (std::numeric_limits<std::uint64_t>::max() - header)
                                        ? std::numeric_limits<std::uint64_t>::max()
                                        : payload + header;
        return total > std::numeric_limits<std::size_t>::max()
                   ? std::numeric_limits<std::size_t>::max()
                   : static_cast<std::size_t>(total);
    }

    /// @brief Read up to `budget` bytes of the current segment file.
    [[nodiscard]] ReadOutcome read_more(Budget& budget) noexcept {
        const SegmentInfo* segment = find_segment(status.current_segment_seq);
        if (segment == nullptr) {
            return ReadOutcome::Unavailable;
        }
        const std::string file = segment_file(*segment);
        std::error_code error;
        if (!std::filesystem::is_regular_file(file, error)) {
            return ReadOutcome::Unavailable;
        }
        std::ifstream input(file, std::ios::binary);
        if (!input.is_open()) {
            return ReadOutcome::Unavailable;
        }
        input.seekg(static_cast<std::streamoff>(file_pos), std::ios::beg);
        if (!input.good()) {
            return ReadOutcome::EndOfFile;
        }
        const std::size_t buffer_capacity = max_buffered_bytes();
        if (buffer.size() >= buffer_capacity) {
            return ReadOutcome::EndOfFile;
        }
        const std::size_t remaining_capacity = buffer_capacity - buffer.size();
        const std::size_t want = static_cast<std::size_t>(
            std::min<std::uint64_t>(std::min<std::uint64_t>(budget.bytes, 4U * 1024U * 1024U),
                                    static_cast<std::uint64_t>(remaining_capacity)));
        if (want == 0U) {
            return ReadOutcome::EndOfFile;
        }
        std::vector<std::byte> chunk(want);
        input.read(reinterpret_cast<char*>(chunk.data()), static_cast<std::streamsize>(want));
        const std::streamsize got = input.gcount();
        if (got <= 0) {
            return ReadOutcome::EndOfFile;
        }
        const std::size_t count = static_cast<std::size_t>(got);
        buffer.insert(buffer.end(), chunk.begin(),
                      chunk.begin() + static_cast<std::ptrdiff_t>(count));
        file_pos += count;
        status.bytes_read += count;
        budget.bytes -= count;
        return ReadOutcome::Data;
    }

    /// @brief Consume `count` bytes from the front of the pending buffer.
    void consume(std::size_t count) noexcept {
        const std::size_t take = std::min(count, buffer.size());
        buffer.erase(buffer.begin(), buffer.begin() + static_cast<std::ptrdiff_t>(take));
        offset += take;
    }

    /// @brief Emit one gap through the callback and update counters.
    [[nodiscard]] bool emit_gap(const TailGap& gap, const GapCallback& on_gap,
                                Budget& budget) noexcept {
        ++status.gaps_emitted;
        ++budget.gaps;
        ++budget.events;
        if (on_gap && !on_gap(gap)) {
            budget.stopped = true;
            return false;
        }
        return true;
    }

    /// @brief Locate the next structurally valid record header in the buffer.
    [[nodiscard]] std::size_t find_next_header(const std::vector<std::byte>& bytes,
                                               std::size_t start,
                                               std::uint64_t max_record_bytes) const noexcept {
        const std::size_t header_size = sizeof(RecordHeader);
        if (bytes.size() < header_size) {
            return std::string::npos;
        }
        for (std::size_t i = start; i + header_size <= bytes.size(); ++i) {
            std::uint32_t magic = 0;
            std::memcpy(&magic, bytes.data() + i, sizeof(magic));
            if (magic != kRecordMagic) {
                continue;
            }
            RecordHeader header{};
            std::memcpy(&header, bytes.data() + i, sizeof(header));
            if (!valid_header(header)) {
                continue;
            }
            if (header.payload_size > max_record_bytes) {
                continue;
            }
            return i;
        }
        return std::string::npos;
    }

    /// @brief Validate a `RecordHeader` magic, CRC and payload bound.
    [[nodiscard]] bool valid_header(const RecordHeader& header) const noexcept {
        return header.magic == kRecordMagic &&
               header.header_crc32c ==
                   detail::crc32c(&header, offsetof(RecordHeader, header_crc32c));
    }

    [[nodiscard]] std::uint64_t max_record_bytes() const noexcept {
        return manifest.settings.max_record_bytes == 0U ? (1ULL << 20U)
                                                        : manifest.settings.max_record_bytes;
    }

    /// @brief Report one corrupt span and resynchronize to the next header.
    [[nodiscard]] ProcessOutcome handle_corrupt(std::uint32_t channel_id, std::uint64_t first_lost,
                                                const GapCallback& on_gap,
                                                Budget& budget) noexcept {
        status.flags |= kSessionTailFlagCorrupt;
        TailGap gap{};
        gap.segment_seq = status.current_segment_seq;
        gap.channel_id = channel_id;
        gap.offset = offset;
        gap.first_lost_sequence = first_lost;
        gap.lost_count = 1U;
        gap.reason = GapReason::Unknown;
        if (!emit_gap(gap, on_gap, budget)) {
            return ProcessOutcome::Stop;
        }
        const std::size_t next = find_next_header(buffer, 1U, max_record_bytes());
        consume(next == std::string::npos ? buffer.size() : next);
        return ProcessOutcome::NeedMore;
    }

    /// @brief Validate a footer at the front of the buffer and consume it.
    [[nodiscard]] ProcessOutcome try_consume_footer(Budget& budget) noexcept {
        if (buffer.size() < sizeof(SegmentFooter)) {
            return ProcessOutcome::NeedMore;
        }
        SegmentFooter footer{};
        std::memcpy(&footer, buffer.data(), sizeof(footer));
        const bool valid =
            footer.magic == kFooterMagic && footer.magic_end == kFooterMagic &&
            footer.footer_crc32c == detail::crc32c(&footer, offsetof(SegmentFooter, footer_crc32c));
        if (!valid) {
            return ProcessOutcome::Error;
        }
        status.last_commit_mono_ns = footer.end_commit_ns;
        consume(sizeof(SegmentFooter));
        segment_done = true;
        (void)budget;
        return ProcessOutcome::SegmentDone;
    }

    /// @brief Apply an embedded declaration record to the live manifest.
    void apply_declaration(const RecordHeader& header,
                           std::span<const std::byte> payload) noexcept {
        const auto type = static_cast<RecordType>(header.type);
        if (type != RecordType::SchemaDeclare && type != RecordType::ChannelDeclare) {
            return;
        }
        const std::string text(reinterpret_cast<const char*>(payload.data()), payload.size());
        const auto document = nlohmann::json::parse(text, nullptr, false);
        if (document.is_discarded() || !document.is_object()) {
            return;
        }
        if (type == RecordType::SchemaDeclare) {
            SchemaDeclare schema{};
            from_json(document, schema);
            if (!schema.validate().has_value()) {
                return;
            }
            for (const SchemaDeclare& existing : manifest.schemas) {
                if (existing.id == schema.id) {
                    return;
                }
            }
            manifest.schemas.push_back(std::move(schema));
            return;
        }
        ChannelDeclare channel{};
        from_json(document, channel);
        if (!channel.validate().has_value()) {
            return;
        }
        for (const ChannelDeclare& existing : manifest.channels) {
            if (existing.id == channel.id) {
                return;
            }
        }
        manifest.channels.push_back(std::move(channel));
    }

    /// @brief Parse JSON field descriptors from one embedded schema.
    [[nodiscard]] static std::vector<DatasetField> parse_fields(const SchemaDeclare& schema) {
        std::vector<DatasetField> fields;
        if (schema.encoding != "jsonschema" && schema.encoding != "nexigen.pod.v1") {
            return fields;
        }
        const std::string text(reinterpret_cast<const char*>(schema.data.data()),
                               schema.data.size());
        const auto document = nlohmann::json::parse(text, nullptr, false);
        if (document.is_discarded() || !document.is_object()) {
            return fields;
        }
        const auto list = document.find("fields");
        if (list == document.end() || !list->is_array()) {
            return fields;
        }
        for (const auto& entry : *list) {
            if (!entry.is_object()) {
                continue;
            }
            DatasetField field{};
            core::json_field::read_string(entry, "name", field.name);
            core::json_field::read_string(entry, "type", field.type);
            core::json_field::read_string(entry, "units", field.units);
            core::json_field::read_unsigned(entry, "offset", field.offset);
            core::json_field::read_unsigned(entry, "element_size", field.element_size);
            core::json_field::read_unsigned(entry, "count", field.count);
            core::json_field::read_unsigned(entry, "stride", field.stride);
            fields.push_back(std::move(field));
        }
        return fields;
    }

    /// @brief Locate a schema: manifest first, then built-in frame fallback.
    [[nodiscard]] std::optional<SchemaDeclare> resolve_schema(const ChannelDeclare& channel,
                                                              const RecordHeader& header) const {
        for (const SchemaDeclare& schema : manifest.schemas) {
            if (schema.id == channel.schema_id) {
                return schema;
            }
        }
        std::vector<SchemaDeclare> builtins = builtin_schemas();
        for (const SchemaDeclare& schema : builtins) {
            if (schema.id == channel.schema_id) {
                return schema;
            }
        }
        std::uint32_t expected = 0;
        if (header.type == static_cast<std::uint16_t>(RecordType::LogFrame)) {
            expected = 1U;
        } else if (header.type == static_cast<std::uint16_t>(RecordType::MetricFrame)) {
            expected = 2U;
        } else if (header.type == static_cast<std::uint16_t>(RecordType::SpanFrame)) {
            expected = 3U;
        }
        if (expected != 0U) {
            for (const SchemaDeclare& schema : builtins) {
                if (schema.id == expected) {
                    return schema;
                }
            }
        }
        return std::nullopt;
    }

    /// @brief Decode one validated record payload through the registry.
    [[nodiscard]] core::Result<PayloadView> decode_record(const SessionTailRecord& record) {
        const ChannelDeclare* channel = nullptr;
        for (const ChannelDeclare& candidate : manifest.channels) {
            if (candidate.id == record.header.channel_id) {
                channel = &candidate;
                break;
            }
        }
        if (channel == nullptr) {
            last_error = std::format("channel={}: not declared in session registry",
                                     record.header.channel_id);
            return std::unexpected(core::ErrorCode::NotFound);
        }
        const auto schema = resolve_schema(*channel, record.header);
        if (!schema.has_value()) {
            last_error = std::format("channel={} schema_id={}: unknown schema",
                                     record.header.channel_id, channel->schema_id);
            return std::unexpected(core::ErrorCode::NotFound);
        }
        if (!encoding_supported(schema->encoding)) {
            last_error =
                std::format("channel={} schema_id={}: unsupported encoding '{}'",
                            record.header.channel_id, channel->schema_id, schema->encoding);
            return std::unexpected(core::ErrorCode::UnsupportedFormat);
        }
        const std::vector<DatasetField> fields = parse_fields(*schema);
        auto decoded = decode_payload(schema->encoding, schema->data, fields, record.payload);
        if (!decoded) {
            last_error = std::format("channel={} schema_id={}: payload decode failed ({})",
                                     record.header.channel_id, channel->schema_id,
                                     core::to_string(decoded.error()));
            return std::unexpected(decoded.error());
        }
        return decoded;
    }

    /// @brief Emit one non-gap record (optionally decoded).
    [[nodiscard]] ProcessOutcome emit_record(const RecordHeader& header,
                                             std::span<const std::byte> payload,
                                             std::uint64_t record_offset,
                                             const RecordCallback& on_record, Budget& budget) {
        SessionTailRecord record{};
        record.header = header;
        record.offset = record_offset;
        record.payload.assign(payload.begin(), payload.end());
        if (config.decode_payloads) {
            auto decoded = decode_record(record);
            if (!decoded) {
                budget.error = decoded.error();
                return ProcessOutcome::Error;
            }
            record.decoded = std::move(*decoded);
            record.has_decoded = true;
        }
        ++status.records_emitted;
        status.last_commit_mono_ns = header.commit_mono_ns;
        ++budget.records;
        ++budget.events;
        if (on_record && !on_record(record)) {
            budget.stopped = true;
            return ProcessOutcome::Stop;
        }
        return ProcessOutcome::NeedMore;
    }

    /// @brief Process one complete stored `GapMarker` payload.
    [[nodiscard]] ProcessOutcome emit_stored_gap(const RecordHeader& header,
                                                 std::span<const std::byte> payload,
                                                 const GapCallback& on_gap,
                                                 Budget& budget) noexcept {
        TailGap gap{};
        gap.segment_seq = status.current_segment_seq;
        gap.channel_id = header.channel_id;
        gap.offset = offset;
        if (payload.size() == sizeof(GapMarkerPayload)) {
            GapMarkerPayload marker{};
            std::memcpy(&marker, payload.data(), sizeof(marker));
            gap.first_lost_sequence = marker.first_lost_sequence;
            gap.lost_count = marker.lost_count;
            gap.reason = static_cast<GapReason>(marker.reason);
        } else {
            gap.reason = GapReason::Unknown;
            gap.lost_count = 1U;
        }
        return emit_gap(gap, on_gap, budget) ? ProcessOutcome::NeedMore : ProcessOutcome::Stop;
    }

    /// @brief Parse one complete valid record at the front of the buffer.
    [[nodiscard]] ProcessOutcome process_one(const RecordHeader& header,
                                             const RecordCallback& on_record,
                                             const GapCallback& on_gap, Budget& budget) {
        const std::uint64_t start_offset = offset;
        const std::size_t payload_size = header.payload_size;
        const std::span<const std::byte> payload(buffer.data() + sizeof(RecordHeader),
                                                 payload_size);
        if (header.payload_crc32c != detail::crc32c(payload.data(), payload.size())) {
            status.flags |= kSessionTailFlagCorrupt;
            TailGap gap{};
            gap.segment_seq = status.current_segment_seq;
            gap.channel_id = header.channel_id;
            gap.offset = start_offset;
            gap.first_lost_sequence = header.sequence;
            gap.lost_count = 1U;
            gap.reason = GapReason::Unknown;
            const bool cont = emit_gap(gap, on_gap, budget);
            consume(sizeof(RecordHeader) + payload_size);
            return cont ? ProcessOutcome::NeedMore : ProcessOutcome::Stop;
        }
        const auto type = static_cast<RecordType>(header.type);
        std::vector<std::byte> copied(payload.begin(), payload.end());
        consume(sizeof(RecordHeader) + payload_size);
        if (type == RecordType::SchemaDeclare || type == RecordType::ChannelDeclare) {
            apply_declaration(header, std::span<const std::byte>(copied));
            return ProcessOutcome::NeedMore;
        }
        if (type == RecordType::GapMarker) {
            return emit_stored_gap(header, std::span<const std::byte>(copied), on_gap, budget);
        }
        return emit_record(header, std::span<const std::byte>(copied), start_offset, on_record,
                           budget);
    }

    /// @brief Parse as many complete records as the current buffer and budget allow.
    [[nodiscard]] ProcessOutcome process_buffer(const RecordCallback& on_record,
                                                const GapCallback& on_gap, Budget& budget) {
        for (;;) {
            if (budget.events >= config.max_records_per_poll) {
                return ProcessOutcome::Stop;
            }
            if (buffer.size() < sizeof(RecordHeader)) {
                return ProcessOutcome::NeedMore;
            }
            std::uint32_t magic = 0;
            std::memcpy(&magic, buffer.data(), sizeof(magic));
            if (magic == kFooterMagic) {
                const ProcessOutcome footer = try_consume_footer(budget);
                if (footer == ProcessOutcome::Error) {
                    return handle_corrupt(0U, 0U, on_gap, budget);
                }
                return footer;
            }
            RecordHeader header{};
            std::memcpy(&header, buffer.data(), sizeof(header));
            if (!valid_header(header)) {
                const std::uint32_t channel = header.magic == kRecordMagic ? header.channel_id : 0U;
                return handle_corrupt(channel, header.sequence, on_gap, budget);
            }
            if (header.payload_size > max_record_bytes()) {
                return handle_corrupt(header.channel_id, header.sequence, on_gap, budget);
            }
            const std::size_t total =
                sizeof(RecordHeader) + static_cast<std::size_t>(header.payload_size);
            if (buffer.size() < total) {
                return ProcessOutcome::NeedMore;
            }
            const ProcessOutcome outcome = process_one(header, on_record, on_gap, budget);
            if (outcome == ProcessOutcome::Error || outcome == ProcessOutcome::Stop) {
                return outcome;
            }
            if (budget.events >= config.max_records_per_poll) {
                return ProcessOutcome::Stop;
            }
        }
    }

    /// @brief Report a missing segment gap and try the next available segment.
    [[nodiscard]] ProcessOutcome switch_segment(const GapCallback& on_gap, Budget& budget) {
        const std::uint32_t current = status.current_segment_seq;
        if (bare_segment) {
            status.flags |= kSessionTailFlagClosed | kSessionTailFlagEndReached;
            loaded = false;
            return ProcessOutcome::Stop;
        }
        (void)refresh_manifest();
        const SegmentInfo* next = next_segment_after(current);
        if (next == nullptr) {
            if (manifest.clean_close) {
                status.flags |= kSessionTailFlagClosed;
            }
            status.flags |= kSessionTailFlagEndReached;
            loaded = false;
            return ProcessOutcome::Stop;
        }
        if (!config.follow_rotations) {
            status.flags |= kSessionTailFlagEndReached;
            loaded = false;
            return ProcessOutcome::Stop;
        }
        if (next->seq > current + 1U) {
            TailGap gap{};
            gap.segment_seq = current + 1U;
            gap.reason = GapReason::Unknown;
            gap.lost_count = next->seq - (current + 1U);
            if (!emit_gap(gap, on_gap, budget)) {
                return ProcessOutcome::Stop;
            }
        }
        for (;;) {
            std::error_code error;
            if (std::filesystem::is_regular_file(segment_file(*next), error)) {
                reset_segment_state(next->seq);
                return ProcessOutcome::NeedMore;
            }
            TailGap missing{};
            missing.segment_seq = next->seq;
            missing.reason = GapReason::Unknown;
            missing.lost_count = 1U;
            if (!emit_gap(missing, on_gap, budget)) {
                return ProcessOutcome::Stop;
            }
            const SegmentInfo* following = next_segment_after(next->seq);
            if (following == nullptr) {
                status.flags |= kSessionTailFlagUnavailable | kSessionTailFlagEndReached;
                loaded = false;
                return ProcessOutcome::Stop;
            }
            next = following;
        }
    }

    /// @brief Report an unreadable current segment and advance when possible.
    [[nodiscard]] ProcessOutcome handle_unavailable(const GapCallback& on_gap, Budget& budget) {
        status.flags |= kSessionTailFlagUnavailable;
        if (bare_segment || missing_reported) {
            status.flags |= kSessionTailFlagEndReached;
            return ProcessOutcome::Stop;
        }
        missing_reported = true;
        unavailable_seq = status.current_segment_seq;
        TailGap missing{};
        missing.segment_seq = status.current_segment_seq;
        missing.reason = GapReason::Unknown;
        missing.lost_count = 1U;
        if (!emit_gap(missing, on_gap, budget)) {
            return ProcessOutcome::Stop;
        }
        return switch_segment(on_gap, budget);
    }

    /// @brief Run the bounded read/process loop over loaded segments.
    /// @param on_record Record callback.
    /// @param on_gap Gap callback.
    /// @param budget Remaining poll budget.
    /// @return `false` on an explicit decode/read error (stored in budget).
    [[nodiscard]] bool poll_loaded(const RecordCallback& on_record, const GapCallback& on_gap,
                                   Budget& budget) {
        while (!budget.stopped && loaded && budget.events < config.max_records_per_poll) {
            if (segment_done) {
                if (switch_segment(on_gap, budget) == ProcessOutcome::Stop) {
                    break;
                }
                continue;
            }
            const ProcessOutcome processed = process_buffer(on_record, on_gap, budget);
            if (processed == ProcessOutcome::Error) {
                return false;
            }
            if (processed == ProcessOutcome::Stop) {
                break;
            }
            if (processed == ProcessOutcome::SegmentDone) {
                continue;
            }
            if (budget.bytes == 0U) {
                status.flags |= kSessionTailFlagEndReached;
                break;
            }
            const ReadOutcome read = read_more(budget);
            if (read == ReadOutcome::Unavailable) {
                if (handle_unavailable(on_gap, budget) == ProcessOutcome::Stop) {
                    break;
                }
                continue;
            }
            if (read == ReadOutcome::EndOfFile) {
                status.flags |= kSessionTailFlagEndReached;
                break;
            }
        }
        return true;
    }

    /// @brief Run one bounded poll with callbacks.
    [[nodiscard]] core::Result<std::size_t> poll(const RecordCallback& on_record,
                                                 const GapCallback& on_gap) noexcept {
        ++status.polls;
        status.pending_tail_bytes = buffer.size();
        last_error.clear();
        if (!bare_segment && !refresh_manifest()) {
            status.pending_tail_bytes = 0;
            return 0U;
        }
        if (!loaded && !select_initial_segment()) {
            return 0U;
        }
        status.flags &= ~kSessionTailFlagEndReached;
        Budget budget{};
        budget.bytes = config.max_bytes_per_poll;
        const bool completed = poll_loaded(on_record, on_gap, budget);
        status.pending_tail_bytes = buffer.size();
        if (!completed) {
            return std::unexpected(budget.error);
        }
        return budget.events;
    }
};

SessionTail::SessionTail(std::unique_ptr<Impl> impl) noexcept : impl_(std::move(impl)) {}
SessionTail::SessionTail(SessionTail&&) noexcept = default;
SessionTail& SessionTail::operator=(SessionTail&&) noexcept = default;
SessionTail::~SessionTail() = default;

const SessionTailStatus& SessionTail::status() const noexcept {
    return impl_->status;
}
const SessionTailConfig& SessionTail::config() const noexcept {
    return impl_->config;
}
const SessionManifest& SessionTail::manifest() const noexcept {
    return impl_->manifest;
}
std::string_view SessionTail::last_error() const noexcept {
    return impl_->last_error;
}

std::string SessionTail::to_string() const {
    return std::format("SessionTail(status={}, config={})", impl_->status.to_string(),
                       impl_->config.to_string());
}

core::Result<std::size_t> SessionTail::poll_dispatch(RecordCallback on_record,
                                                     GapCallback on_gap) noexcept {
    if (!impl_) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    return impl_->poll(on_record, on_gap);
}

core::Result<SessionTail::PollBatch> SessionTail::poll() noexcept {
    PollBatch batch{};
    const auto status = poll_dispatch(
        [&batch](const SessionTailRecord& record) {
            batch.records.push_back(record);
            return true;
        },
        [&batch](const TailGap& gap) {
            batch.gaps.push_back(gap);
            return true;
        });
    if (!status) {
        return std::unexpected(status.error());
    }
    return batch;
}

core::Result<SessionTail> SessionTail::open(std::string_view path,
                                            SessionTailConfig config) noexcept {
    const core::Status valid = config.validate();
    if (!valid) {
        return std::unexpected(valid.error());
    }
    std::error_code error;
    const std::filesystem::path requested(path);
    if (std::filesystem::is_regular_file(requested, error)) {
        return open_segment(path, config);
    }
    auto reader = SessionReader::open(std::string(path));
    if (!reader) {
        return std::unexpected(reader.error());
    }
    std::filesystem::path absolute = std::filesystem::absolute(path, error);
    auto impl = std::make_unique<Impl>();
    impl->path = error ? std::string(path) : absolute.string();
    impl->config = config;
    impl->manifest = reader->manifest();
    impl->status.set_session_id(impl->manifest.session_id);
    if (!impl->manifest.segments.empty()) {
        std::uint32_t first = impl->manifest.segments.front().seq;
        for (const SegmentInfo& segment : impl->manifest.segments) {
            first = std::min(first, segment.seq);
        }
        impl->status.current_segment_seq = first;
    }
    return SessionTail{std::move(impl)};
}

core::Result<SessionTail> SessionTail::open_segment(std::string_view rec_path,
                                                    SessionTailConfig config) noexcept {
    const core::Status valid = config.validate();
    if (!valid) {
        return std::unexpected(valid.error());
    }
    auto reader = SessionReader::open_segment(std::string(rec_path));
    if (!reader) {
        return std::unexpected(reader.error());
    }
    std::error_code error;
    const std::filesystem::path absolute = std::filesystem::absolute(rec_path, error);
    const std::string resolved = error ? std::string(rec_path) : absolute.string();
    const auto slash = resolved.find_last_of('/');
    const std::string directory =
        slash == std::string::npos ? std::string(".") : resolved.substr(0, slash);
    auto impl = std::make_unique<Impl>();
    impl->path = directory;
    impl->config = config;
    impl->manifest = reader->manifest();
    impl->bare_segment = true;
    impl->status.set_session_id(impl->manifest.session_id);
    if (!impl->manifest.segments.empty()) {
        impl->status.current_segment_seq = impl->manifest.segments.front().seq;
    }
    return SessionTail{std::move(impl)};
}

void to_json(nlohmann::json& j, const SessionTail& tail) {
    if (!tail.impl_) {
        j = nlohmann::json::object();
        return;
    }
    to_json(j, tail.impl_->status);
    j["config"] = tail.impl_->config;
}

void from_json(const nlohmann::json& j, SessionTail& tail) noexcept {
    if (!j.is_object() || !tail.impl_) {
        return;
    }
    SessionTailStatus parsed_status = tail.impl_->status;
    SessionTailConfig parsed_config = tail.impl_->config;
    if (!core::json_field::read_object(j, "config",
                                       [&parsed_config](const nlohmann::json& value) noexcept {
                                           from_json(value, parsed_config);
                                       })) {
        from_json(j, parsed_status);
        tail.impl_->status = parsed_status;
        return;
    }
    from_json(j, parsed_status);
    tail.impl_->status = parsed_status;
    tail.impl_->config = parsed_config;
}

} // namespace nexigen::recorder
