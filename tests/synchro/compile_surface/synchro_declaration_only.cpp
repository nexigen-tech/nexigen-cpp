// Declaration-only compile/link probe (change
// synchro-header-compile-surface, ADR 0053): including only the public synchro
// declaration surfaces compiles, links and runs without any installed
// definitions-support header. No generator/consumer/runner method body is
// instantiated here.
#include <cstdlib>
#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>
#include <string>
#include <string_view>
#include <type_traits>

#include <nexigen/com/event/i_event_consumer.hpp>
#include <nexigen/synchro/sync_consumer.hpp>
#include <nexigen/synchro/sync_generator.hpp>
#include <nexigen/synchro/sync_runner.hpp>

namespace {

using Generator = nexigen::synchro::SyncGenerator<>;
using Consumer = nexigen::synchro::SyncConsumer<>;
using Runner = nexigen::synchro::SyncRunner<>;

static_assert(std::is_class_v<Generator>);
static_assert(!std::is_copy_constructible_v<Generator>);
static_assert(!std::is_move_constructible_v<Generator>);
static_assert(std::is_base_of_v<nexigen::com::IEventConsumer, Consumer>);
static_assert(!std::is_copy_constructible_v<Consumer>);
static_assert(!std::is_move_constructible_v<Consumer>);
static_assert(Runner::max_consumers == 16U);
static_assert(!std::is_copy_constructible_v<Runner>);
static_assert(!std::is_move_constructible_v<Runner>);
static_assert(std::formattable<Generator, char>);
static_assert(std::formattable<Consumer, char>);
static_assert(std::formattable<Runner, char>);

std::string read_text(const std::filesystem::path& path) {
    std::ifstream input(path, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
}

bool declaration_header_is_light(const std::string& header) {
    for (std::size_t start = 0U; start < header.size();) {
        const std::size_t end = header.find('\n', start);
        const std::string_view line{header.data() + start,
                                    (end == std::string::npos ? header.size() : end) - start};
        start = end == std::string::npos ? header.size() : end + 1U;
        if (line.rfind("#include", 0U) != 0U) {
            continue;
        }
        for (const std::string_view forbidden :
             {"event_channel", "event_consumer_set", "sync_generator_impl", "sync_consumer_impl",
              "sync_runner_impl", "metrics/histogram", "metrics/counter", "metrics/gauge",
              "runtime/worker"}) {
            if (line.find(forbidden) != std::string_view::npos) {
                return false;
            }
        }
    }
    return true;
}

bool budget_within_fifty(const std::string& budget, std::string_view header) {
    const std::string needle = "\n" + std::string(header) + "\t";
    const std::string prefixed = "\n" + budget;
    const std::size_t position = prefixed.find(needle);
    if (position == std::string::npos) {
        return false;
    }
    const std::size_t value_start = position + needle.size();
    const std::size_t value_end = budget.find('\t', value_start - 1U);
    const std::string value = budget.substr(value_start - 1U, value_end == std::string::npos
                                                                  ? std::string::npos
                                                                  : value_end - (value_start - 1U));
    return std::strtoul(value.c_str(), nullptr, 10) <= 50UL;
}

bool support_registered_com_only(const std::string& manifest, std::string_view header) {
    const std::string row =
        "\nnexigen/synchro/detail/" + std::string(header) + "\tcom_only\tsynchro\t";
    return ("\n" + manifest).find(row) != std::string::npos;
}

} // namespace

int main() {
    if (!(sizeof(Generator) > 0U && sizeof(Consumer) > 0U && sizeof(Runner) > 0U)) {
        return 1;
    }
    const std::filesystem::path root =
        std::filesystem::absolute(__FILE__).parent_path().parent_path().parent_path().parent_path();
    const std::string budget = read_text(root / "cmake/header-closure-budget.tsv");
    const std::string manifest = read_text(root / "cmake/definitions-support.tsv");
    // @scenario synchro/generator#Generator declaration stays lightweight
    if (!declaration_header_is_light(
            read_text(root / "include/nexigen/synchro/sync_generator.hpp")) ||
        !budget_within_fifty(budget, "synchro/sync_generator.hpp")) {
        return 1;
    }
    // @scenario synchro/consumer#Consumer and runner declarations stay lightweight
    if (!declaration_header_is_light(
            read_text(root / "include/nexigen/synchro/sync_consumer.hpp")) ||
        !declaration_header_is_light(read_text(root / "include/nexigen/synchro/sync_runner.hpp")) ||
        !budget_within_fifty(budget, "synchro/sync_consumer.hpp") ||
        !budget_within_fifty(budget, "synchro/sync_runner.hpp")) {
        return 1;
    }
    // @scenario synchro/generator#Generator support is COM-only and observable
    if (!support_registered_com_only(manifest, "sync_generator_impl.hpp")) {
        return 1;
    }
    // @scenario synchro/consumer#Support is COM-only and behaviour is preserved
    if (!support_registered_com_only(manifest, "sync_consumer_impl.hpp") ||
        !support_registered_com_only(manifest, "sync_runner_impl.hpp")) {
        return 1;
    }
    return 0;
}
