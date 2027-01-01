// nexigen::export — private shared export vocabulary and cross-TU declarations.
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iostream>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include <nexigen/chrono/boot_identity.hpp>
#include <nexigen/chrono/civil_time.hpp>
#include <nexigen/chrono/time_domain.hpp>
#include <nexigen/logging/log_frame.hpp>
#include <nexigen/metrics/metric_frame.hpp>
#include <nexigen/recorder/dataset_info.hpp>
#include <nexigen/recorder/export_selection.hpp>
#include <nexigen/recorder/payload_decoder.hpp>
#include <nexigen/recorder/recorder_types.hpp>
#include <nexigen/recorder/schema_declare.hpp>
#include <nexigen/recorder/session_reader.hpp>
#include <nexigen/recorder/time_base_resolver.hpp>
#include <nexigen/recorder/wire_types.hpp>
#include <nexigen/tracing/span_frame.hpp>

#include "export_options.hpp"

namespace nexigen::exportc {

using nexigen::recorder::DatasetInfo;
using nexigen::recorder::RecordHeader;
using nexigen::recorder::RecordType;
using nexigen::recorder::SessionReader;
using nexigen::recorder::decode_video_frame_ref;
using nexigen::recorder::VideoFrameRef;

struct JsonlContext;

[[nodiscard]] const nexigen::recorder::SchemaDeclare* find_schema(const SessionReader& reader,
                                                                  std::uint32_t schema_id);
[[nodiscard]] nexigen::core::Status visit_dataset(const SessionReader& reader,
                                                  const Options& options, std::uint32_t channel_id,
                                                  nexigen::recorder::RecordVisitor visitor,
                                                  void* context);
nlohmann::json make_line(const RecordHeader& header, std::span<const std::byte> payload,
                         std::uint64_t offset, const JsonlContext* state = nullptr);
int export_jsonl(const SessionReader& reader, const Options& options,
                 const std::vector<const DatasetInfo*>& datasets);
int run_perfetto(const SessionReader& reader, const Options& options,
                 const std::vector<const DatasetInfo*>& datasets);
int export_elementary(const SessionReader& reader, const Options& options,
                      const std::vector<const DatasetInfo*>& datasets);
#if defined(NEXIGEN_HAS_MCAP)
int export_mcap(const SessionReader& reader, const Options& options,
                const std::vector<const DatasetInfo*>& datasets);
#endif
int run_export_cli(int argc, char** argv);

} // namespace nexigen::exportc
