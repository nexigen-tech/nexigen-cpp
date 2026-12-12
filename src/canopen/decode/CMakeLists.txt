# nexigen::canopen::decode — the CANopen composition layer.
#
# A secondary target of the canopen module (ADR 0028): the decoded-frame model,
# the SDO/PDO/NMT/EMCY decoders, the node registry, the router rebuild and the
# EDS library. It is viewer-free and linkable by a CLI or daemon; the viewer
# links it instead of carrying its own copy.
file(GLOB NEXIGEN_CANOPEN_DECODE_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp")

add_library(nexigen_canopen_decode STATIC ${NEXIGEN_CANOPEN_DECODE_SOURCES})
add_library(nexigen::canopen::decode ALIAS nexigen_canopen_decode)

target_include_directories(nexigen_canopen_decode PUBLIC
    $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
)
target_link_libraries(nexigen_canopen_decode PUBLIC nexigen_canopen nexigen_core)

target_sources(nexigen_canopen_decode
    PUBLIC
    FILE_SET HEADERS
    BASE_DIRS "${PROJECT_SOURCE_DIR}/include"
    FILES
        "../../../include/nexigen/canopen/decode/canopen_decoder.hpp"
        "../../../include/nexigen/canopen/decode/canopen_registry.hpp"
        "../../../include/nexigen/canopen/decode/co_decoded.hpp"
        "../../../include/nexigen/canopen/decode/co_runtime.hpp"
        "../../../include/nexigen/canopen/decode/eds_library.hpp"
        "../../../include/nexigen/canopen/decode/emcy_decoder.hpp"
        "../../../include/nexigen/canopen/decode/nmt_decoder.hpp"
        "../../../include/nexigen/canopen/decode/pdo_decoder.hpp"
        "../../../include/nexigen/canopen/decode/router_bindings.hpp"
        "../../../include/nexigen/canopen/decode/sdo_decoder.hpp"
)
nexigen_precompile(nexigen_canopen_decode)
