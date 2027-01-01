// nexigen::export — private nexigen-export CLI options.
#pragma once

#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>

#include <nexigen/recorder/export_selection.hpp>

namespace nexigen::exportc {

struct Options {
    std::string command{};
    std::string session{};
    nexigen::recorder::ExportSelection selection{};
    std::string output{};
    std::string format{"jsonl"};
    bool json{false};
    bool help{false};
};

[[nodiscard]] bool parse_options(int argc, char** argv, Options& options, std::string& error);
void print_usage(std::FILE* stream);

} // namespace nexigen::exportc
