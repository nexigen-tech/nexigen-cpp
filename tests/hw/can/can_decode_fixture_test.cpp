// Fixture check for the canmon decode mode (change canmon-decode, task 1.2):
// `tests/hw/can/fixtures/node5.eds` must parse through `EdsLibrary::load` and
// carry the objects the decode smoke relies on.
#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>

#include <nexigen/canopen/decode/canopen_registry.hpp>
#include <nexigen/canopen/decode/eds_library.hpp>

#ifndef NEXIGEN_CAN_DECODE_FIXTURE_DIR
#error "NEXIGEN_CAN_DECODE_FIXTURE_DIR must point at tests/hw/can/fixtures"
#endif

namespace cod = nexigen::canopen::decode;
namespace co = nexigen::canopen;

namespace {

int g_checks = 0;
int g_failures = 0;

#define NX_CHECK(...)                                                                              \
    do {                                                                                           \
        ++g_checks;                                                                                \
        if (!(__VA_ARGS__)) {                                                                      \
            ++g_failures;                                                                          \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #__VA_ARGS__);            \
        }                                                                                          \
    } while (false)

void check_heartbeat(const co::EdsDictionary& dictionary) {
    const co::EdsObject* heartbeat = dictionary.find(0x1017U, 0U);
    NX_CHECK(heartbeat != nullptr);
    if (heartbeat == nullptr) {
        return;
    }
    NX_CHECK(heartbeat->has_default);
    NX_CHECK(heartbeat->default_value.value == 1000U);
}

void check_emcy(const co::EdsDictionary& dictionary) {
    const co::EdsObject* emcy = dictionary.find(0x1014U, 0U);
    NX_CHECK(emcy != nullptr);
    if (emcy == nullptr) {
        return;
    }
    NX_CHECK(emcy->has_default);
    NX_CHECK(emcy->default_value.node_relative);
    NX_CHECK(emcy->default_value.resolve(5U) == 0x85U);
}

void check_error_code(const co::EdsDictionary& dictionary) {
    const co::EdsObject* error_code = dictionary.find(0x1003U, 1U);
    NX_CHECK(error_code != nullptr);
    if (error_code == nullptr) {
        return;
    }
    NX_CHECK(error_code->default_value.value == 0x1000U);
}

void check_sdo_object(const co::EdsDictionary& dictionary) {
    const co::EdsObject* sdo_object = dictionary.find(0x2000U, 0U);
    NX_CHECK(sdo_object != nullptr);
    if (sdo_object == nullptr) {
        return;
    }
    NX_CHECK(sdo_object->name == "DrivePosition");
}

bool has_tpdo_mapping(const co::EdsDictionary& dictionary) {
    for (const co::EdsPdoMapping& mapping : dictionary.mappings()) {
        if (!mapping.transmit || mapping.pdo != 1U || mapping.count != 2U) {
            continue;
        }
        return mapping.entries[0].index == 0x2000U && mapping.entries[0].bits == 32U &&
               mapping.entries[1].index == 0x2001U && mapping.entries[1].bits == 16U;
    }
    return false;
}

void check_registry(const std::shared_ptr<const co::EdsDictionary>& dictionary,
                    const std::string& path) {
    cod::CanOpenRegistry registry{};
    const auto slot = registry.bind(1U, 5U, "Node5", 0xFF4FC3F7U, dictionary, path);
    NX_CHECK(slot.has_value());
    NX_CHECK(registry.find(1U, 5U) != nullptr);
}

} // namespace

int main() {
    const std::string path = std::string{NEXIGEN_CAN_DECODE_FIXTURE_DIR} + "/node5.eds";
    cod::EdsLibrary library{};
    const cod::EdsLoadResult loaded = library.load(path);
    NX_CHECK(!loaded.failed);
    NX_CHECK(loaded.dictionary != nullptr);
    if (loaded.dictionary == nullptr) {
        std::printf("can_decode_fixture: %d checks, %d failures\n", g_checks, g_failures);
        return 1;
    }

    const co::EdsDictionary& dictionary = *loaded.dictionary;
    check_heartbeat(dictionary);
    check_emcy(dictionary);
    check_error_code(dictionary);
    check_sdo_object(dictionary);
    NX_CHECK(!dictionary.mappings().empty());
    NX_CHECK(has_tpdo_mapping(dictionary));
    NX_CHECK(!dictionary.cob_ids().empty());
    check_registry(loaded.dictionary, path);

    std::printf("can_decode_fixture: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
