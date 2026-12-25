// nexigen::observe — read-through history adapters (cold path, read-only).
#include "nexigen/observe/history.hpp"

#include <filesystem>
#include <fstream>
#include <string>

#include <nexigen/recorder/session_reader.hpp>
#include <nexigen/recorder/session_tail.hpp>

namespace nexigen::observe {

HistoryPage read_jsonl_page(const std::string& path, std::uint64_t offset, std::uint32_t limit) {
    HistoryPage page{};
    if (limit == 0U) {
        limit = 1U;
    }
    std::ifstream file(path, std::ios::in | std::ios::binary);
    if (!file) {
        return page;
    }
    std::string line;
    std::uint64_t line_number = 0U;
    while (std::getline(file, line)) {
        if (line_number < offset) {
            ++line_number;
            continue;
        }
        ++line_number;
        if (page.records.size() >= limit) {
            page.truncated = true;
            page.next_offset = line_number - 1U;
            return page;
        }
        if (line.empty()) {
            continue;
        }
        const nlohmann::json parsed = nlohmann::json::parse(line, nullptr, false);
        if (parsed.is_discarded() || !parsed.is_object()) {
            page.gaps.push_back(
                nlohmann::json{{"reason", "malformed_record"}, {"line", line_number}});
            continue;
        }
        page.records.push_back(parsed);
    }
    page.next_offset = line_number;
    return page;
}

core::Result<HistoryPage> tail_session_page(const std::string& path, std::uint32_t limit) {
    recorder::SessionTailConfig config{};
    config.max_records_per_poll = limit == 0U ? 1U : limit;
    config.decode_payloads = true;
    config.follow_rotations = true;
    auto opened = recorder::SessionTail::open(path, config);
    if (!opened) {
        return std::unexpected(opened.error());
    }
    HistoryPage page{};
    const auto polled = opened->poll();
    if (!polled) {
        return std::unexpected(polled.error());
    }
    for (const recorder::SessionTailRecord& record : polled->records) {
        nlohmann::json item = nlohmann::json::object();
        item["channel_id"] = record.header.channel_id;
        item["sequence"] = record.header.sequence;
        item["commit_mono_ns"] = record.header.commit_mono_ns;
        item["type"] = static_cast<unsigned>(record.header.type);
        item["offset"] = record.offset;
        item["payload_bytes"] = record.payload.size();
        if (record.has_decoded) {
            item["decoded"] = record.decoded.text;
        }
        if (!record.error.empty()) {
            item["error"] = record.error;
        }
        page.records.push_back(std::move(item));
    }
    for (const recorder::TailGap& gap : polled->gaps) {
        page.gaps.push_back(nlohmann::json{{"reason", recorder::to_string(gap.reason)},
                                           {"segment_seq", gap.segment_seq},
                                           {"channel_id", gap.channel_id},
                                           {"offset", gap.offset},
                                           {"lost_count", gap.lost_count}});
    }
    const recorder::SessionTailStatus& status = opened->status();
    page.truncated = status.pending_tail_bytes > 0U;
    page.next_offset = status.records_emitted;
    if (status.pending_tail_bytes > 0U) {
        page.gaps.push_back(
            nlohmann::json{{"reason", "incomplete_tail"}, {"bytes", status.pending_tail_bytes}});
    }
    if (status.corrupt()) {
        page.gaps.push_back(nlohmann::json{{"reason", "crc_failure"}});
    }
    return page;
}

core::Result<HistoryPage> read_session_offline_page(const std::string& path, std::uint32_t limit) {
    HistoryPage page{};
    auto reader = recorder::SessionReader::open(path);
    if (!reader) {
        return std::unexpected(reader.error());
    }
    const auto datasets = reader->datasets();
    if (!datasets) {
        return std::unexpected(datasets.error());
    }
    const std::uint32_t cap = limit == 0U ? 1U : limit;
    for (const recorder::DatasetInfo& info : *datasets) {
        if (page.records.size() >= cap) {
            page.truncated = true;
            break;
        }
        nlohmann::json item = nlohmann::json::object();
        item["channel_id"] = info.channel_id;
        item["name"] = info.name;
        item["records"] = info.records;
        page.records.push_back(std::move(item));
    }
    page.gaps.push_back(
        nlohmann::json{{"reason", "boundary"}, {"detail", "offline session inventory"}});
    return page;
}

HistoryPage read_artifact_page(const std::string& path, std::uint64_t offset, std::uint32_t limit) {
    return read_jsonl_page(path, offset, limit);
}

HistoryPage read_traced_inventory(const std::string& directory, std::uint32_t limit) {
    HistoryPage page{};
    std::error_code code;
    std::filesystem::directory_iterator it(directory, code);
    if (code) {
        return page;
    }
    const std::uint32_t cap = limit == 0U ? 1U : limit;
    for (const auto& entry : it) {
        if (!entry.is_regular_file(code)) {
            continue;
        }
        if (page.records.size() >= cap) {
            page.truncated = true;
            break;
        }
        page.records.push_back(nlohmann::json{{"artifact", entry.path().filename().string()},
                                              {"size", entry.file_size(code)}});
    }
    return page;
}

namespace {

std::vector<std::string> artifact_candidates(const std::string& base, std::string_view source) {
    const std::string name(source);
    return {
        base + "/" + name + ".jsonl",           base + "/" + name + "/" + name + ".jsonl",
        base + "/artifacts/" + name + ".jsonl", base + "/artifacts/" + name + "/" + name + ".jsonl",
        base + "/" + name + "/metrics.jsonl",   base + "/artifacts/" + name + "/metrics.jsonl",
    };
}

void append_artifact_jsonl(const std::string& base, const std::string& source,
                           std::vector<nlohmann::json>& out, std::uint32_t limit) {
    for (const std::string& path : artifact_candidates(base, source)) {
        if (out.size() >= limit) return;
        const HistoryPage page =
            read_jsonl_page(path, 0U, limit - static_cast<std::uint32_t>(out.size()));
        for (const nlohmann::json& record : page.records) {
            if (out.size() >= limit) return;
            out.push_back(nlohmann::json{{"source", source}, {"record", record}});
        }
    }
}

} // namespace

std::vector<nlohmann::json> read_artifact_records(const std::string& base, std::string_view source,
                                                  std::uint32_t limit) {
    std::vector<nlohmann::json> out;
    for (const std::string& path : artifact_candidates(base, source)) {
        if (out.size() >= limit) break;
        const HistoryPage page =
            read_jsonl_page(path, 0U, limit - static_cast<std::uint32_t>(out.size()));
        for (const nlohmann::json& record : page.records) {
            if (out.size() >= limit) break;
            out.push_back(record);
        }
    }
    return out;
}

std::vector<nlohmann::json> read_durable_logs(const std::string& base, std::uint32_t limit) {
    std::vector<nlohmann::json> out;
    for (const char* name : {"execution_manager.jsonl", "chrono.jsonl"}) {
        if (out.size() >= limit) return out;
        const HistoryPage page = read_jsonl_page(base + "/" + name, 0U, limit);
        for (const nlohmann::json& record : page.records) {
            if (out.size() >= limit) return out;
            out.push_back(record);
        }
    }
    for (const char* name : {"sm-audit.log", "phmd-faults.log"}) {
        std::ifstream file(base + "/" + name, std::ios::in | std::ios::binary);
        if (!file) continue;
        std::string line;
        while (std::getline(file, line) && out.size() < limit) {
            if (!line.empty()) {
                out.push_back(nlohmann::json{{"source", name}, {"line", line}});
            }
        }
    }
    append_artifact_jsonl(base, "metricsd", out, limit);
    append_artifact_jsonl(base, "logd", out, limit);
    if (out.size() < limit) {
        const std::string traced = base + "/traced";
        for (const char* dir : {traced.c_str(), (base + "/artifacts/traced").c_str()}) {
            const HistoryPage inventory =
                read_traced_inventory(dir, limit - static_cast<std::uint32_t>(out.size()));
            for (const nlohmann::json& item : inventory.records) {
                if (out.size() >= limit) break;
                nlohmann::json row = item;
                row["source"] = "traced";
                out.push_back(std::move(row));
            }
        }
    }
    return out;
}

} // namespace nexigen::observe
