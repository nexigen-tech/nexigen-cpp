// nexigen::export — nexigen-export option parsing and usage.
#include "export_options.hpp"

#include <charconv>
#include <cstddef>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace nexigen::exportc {

namespace {

[[nodiscard]] bool parse_u64(std::string_view text, std::uint64_t& out) {
    const char* first = text.data();
    const char* last = first + text.size();
    const auto result = std::from_chars(first, last, out);
    return result.ec == std::errc{} && result.ptr == last;
}

[[nodiscard]] bool is_value_option(std::string_view arg) {
    return arg == "--dataset" || arg == "--channels" || arg == "--output" || arg == "-o" ||
           arg == "--format" || arg == "--start" || arg == "--end";
}

[[nodiscard]] bool is_live_option(std::string_view arg) {
    return arg == "--follow" || arg == "--watch" || arg == "--live" ||
           arg.starts_with("--follow=") || arg.starts_with("--watch=") ||
           arg.starts_with("--live=");
}

void split_channels(std::string_view value, std::vector<std::string>& out) {
    std::size_t start = 0;
    while (start <= value.size()) {
        const auto comma = value.find(',', start);
        const auto part = value.substr(start, comma == std::string_view::npos ? value.size() - start
                                                                              : comma - start);
        if (!part.empty()) {
            out.emplace_back(part);
        }
        if (comma == std::string_view::npos) {
            return;
        }
        start = comma + 1U;
    }
}

[[nodiscard]] bool parse_bound(std::string_view value, std::uint64_t& out, bool& has) {
    if (value.empty() || !parse_u64(value, out)) {
        return false;
    }
    has = true;
    return true;
}

[[nodiscard]] bool apply_value_option(std::string_view arg, std::string_view value,
                                      Options& options) {
    if (arg == "--dataset") {
        options.selection.dataset = std::string(value);
    } else if (arg == "--channels") {
        split_channels(value, options.selection.channels);
    } else if (arg == "--output" || arg == "-o") {
        options.output = std::string(value);
    } else if (arg == "--format") {
        options.format = std::string(value);
    } else if (arg == "--start") {
        return parse_bound(value, options.selection.start_event_ns, options.selection.has_start);
    } else if (arg == "--end") {
        return parse_bound(value, options.selection.end_event_ns, options.selection.has_end);
    } else {
        return false;
    }
    return true;
}

[[nodiscard]] bool valid_command(std::string_view command) {
    return command == "inspect" || command == "verify" || command == "list" || command == "info" ||
           command == "extract" || command == "jsonl" || command == "perfetto" ||
           command == "video";
}

bool consume_value_option(int argc, char** argv, int& index, std::string_view arg, Options& options,
                          std::string& error) {
    if (index + 1 >= argc) {
        error = std::string(arg) + ": missing value";
        return false;
    }
    const std::string_view value(argv[++index]);
    if (!apply_value_option(arg, value, options)) {
        error = std::string(arg) + ": invalid value: " + std::string(value);
        return false;
    }
    return true;
}

bool apply_plain_option(std::string_view arg, Options& options, std::string& error) {
    if (arg == "--json") {
        options.json = true;
    } else if (arg == "--help" || arg == "-h") {
        options.help = true;
    } else if (!arg.empty() && arg[0] != '-') {
        options.session = std::string(arg);
    } else {
        error = "unknown argument: " + std::string(arg);
        return false;
    }
    return true;
}

} // namespace

[[nodiscard]] bool parse_options(int argc, char** argv, Options& options, std::string& error) {
    if (argc < 2) {
        error = "missing command";
        return false;
    }
    options.command = argv[1];
    if (options.command == "--help" || options.command == "-h") {
        options.help = true;
        return true;
    }
    for (int i = 2; i < argc; ++i) {
        const std::string_view arg(argv[i]);
        if (is_live_option(arg)) {
            error = std::string(arg) +
                    ": live conversion is not supported; nexigen-export runs on demand";
            return false;
        }
        if (is_value_option(arg)) {
            if (!consume_value_option(argc, argv, i, arg, options, error)) {
                return false;
            }
            continue;
        }
        if (!apply_plain_option(arg, options, error)) {
            return false;
        }
        if (options.help) {
            return true;
        }
    }
    if (!valid_command(options.command)) {
        error = "unknown command: " + options.command;
        return false;
    }
    return true;
}

void print_usage(std::FILE* stream) {
    std::fprintf(stream,
                 "usage: nexigen-export <command> <session-dir> [options]\n"
                 "commands: list, info, extract, jsonl, perfetto, video, inspect, verify\n"
                 "options:\n"
                 "  --dataset <id|name>  select a dataset\n"
                 "  --channels <list>    additional dataset ids/names/topics (comma separated)\n"
                 "  --format <name>      jsonl | perfetto | elementary | mcap\n"
                 "                       (mp4/mkv are deferred until nexigen_media)\n"
                 "  --output, -o <path>  output file (required by extract/jsonl/perfetto/video)\n"
                 "  --start <ns>         inclusive start event time\n"
                 "  --end <ns>           inclusive end event time\n"
                 "  --json               JSON output for list/info/inspect\n"
                 "  --help               print this help\n");
}

} // namespace nexigen::exportc
