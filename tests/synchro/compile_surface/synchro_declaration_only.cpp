// Declaration-only compile/link probe (change
// synchro-header-compile-surface, ADR 0053): including only the public synchro
// declaration surfaces compiles, links and runs without any installed
// definitions-support header. No generator/consumer/runner method body is
// instantiated here.
#include <format>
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

} // namespace

int main() {
    return sizeof(Generator) > 0U && sizeof(Consumer) > 0U && sizeof(Runner) > 0U ? 0 : 1;
}
