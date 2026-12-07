# nexigen-videoview — realtime named video viewer (change video-streams).
#
# The model and transport layers build without OpenGL/GLFW so CI exercises
# registry, decode, replay, resource, and CLI logic headlessly. Only the
# application target links the pinned GUI stack.

set(NEXIGEN_VIDEOVIEW_DIR "${CMAKE_CURRENT_SOURCE_DIR}")

set(NEXIGEN_VIDEOVIEW_MODEL_SOURCES
    model/decode.cpp
    model/frame_handoff.cpp
    model/live_frame_source.cpp
    model/offline_frame_source.cpp
    model/resource_guard.cpp
    model/stream_entry.cpp
    model/stream_registry.cpp
    model/videoview_config.cpp
    model/viewer_telemetry.cpp)

add_library(nexigen_videoview_model STATIC ${NEXIGEN_VIDEOVIEW_MODEL_SOURCES})
add_library(nexigen::videoview::model ALIAS nexigen_videoview_model)
target_include_directories(nexigen_videoview_model PUBLIC
    $<BUILD_INTERFACE:${NEXIGEN_VIDEOVIEW_DIR}>
    $<BUILD_INTERFACE:${NEXIGEN_VIDEOVIEW_DIR}/model>
    $<BUILD_INTERFACE:${NEXIGEN_VIDEOVIEW_DIR}/backend>)
target_compile_definitions(nexigen_videoview_model PUBLIC
    $<$<PLATFORM_ID:Linux>:_GNU_SOURCE>)
# The transport dependency brings RTTI-enabled consumers; keep the model on the
# same setting so its virtual FrameSource typeinfo matches (see canview).
target_compile_options(nexigen_videoview_model PRIVATE -frtti)
# Emit the virtual FrameSource typeinfo in the TUs that define the concrete
# sources; a source-level option is appended after the inherited -fno-rtti.
set_source_files_properties(
    model/live_frame_source.cpp model/offline_frame_source.cpp
    PROPERTIES COMPILE_OPTIONS "-frtti")
target_link_libraries(nexigen_videoview_model PUBLIC
    nexigen_core nexigen_recorder nexigen_logging nexigen_metrics PRIVATE Threads::Threads)

set(NEXIGEN_VIDEOVIEW_BACKEND_SOURCES
    backend/capture_thread.cpp
    backend/live_discovery.cpp
    backend/replay_thread.cpp
    backend/viewer_controller.cpp)

add_library(nexigen_videoview_com STATIC ${NEXIGEN_VIDEOVIEW_BACKEND_SOURCES})
add_library(nexigen::videoview::com ALIAS nexigen_videoview_com)
target_include_directories(nexigen_videoview_com PUBLIC
    $<BUILD_INTERFACE:${NEXIGEN_VIDEOVIEW_DIR}>
    $<BUILD_INTERFACE:${NEXIGEN_VIDEOVIEW_DIR}/backend>)
target_link_libraries(nexigen_videoview_com PUBLIC
    nexigen_videoview_model nexigen_com nexigen_recorder PRIVATE Threads::Threads)

# Headless model + CLI + pane-table tests: no OpenGL, no window.
add_executable(nexigen_videoview_tests
    tests/main.cpp
    tests/cli_test.cpp
    tests/model_test.cpp
    tests/pane_list_test.cpp
    tests/resources_test.cpp
    cli.cpp
    ui/pane_spec.cpp)
target_link_libraries(nexigen_videoview_tests PRIVATE
    nexigen_videoview_model nexigen_videoview_com nexigen_com Threads::Threads)
target_include_directories(nexigen_videoview_tests PRIVATE
    ${NEXIGEN_VIDEOVIEW_DIR} ${NEXIGEN_VIDEOVIEW_DIR}/ui ${CMAKE_SOURCE_DIR}/tests)
add_test(NAME nexigen_videoview_tests COMMAND nexigen_videoview_tests)
set_tests_properties(nexigen_videoview_tests PROPERTIES TIMEOUT 600 LABELS "tools;videoview")

# Transport test: a real publisher feeds the capture thread; skipped cleanly
# when the transport cannot start in this sandbox.
add_executable(nexigen_videoview_transport_tests tests/transport_test.cpp)
target_link_libraries(nexigen_videoview_transport_tests PRIVATE
    nexigen_videoview_com nexigen_com Threads::Threads)
target_include_directories(nexigen_videoview_transport_tests PRIVATE
    ${NEXIGEN_VIDEOVIEW_DIR} ${CMAKE_SOURCE_DIR}/tests)
add_test(NAME nexigen_videoview_transport_tests COMMAND nexigen_videoview_transport_tests)
set_tests_properties(nexigen_videoview_transport_tests PROPERTIES
    TIMEOUT 120 LABELS "tools;videoview")

# Application (headless CLI always; GUI sources only when the option is on).
add_executable(nexigen-videoview main.cpp cli.cpp)
target_link_libraries(nexigen-videoview PRIVATE
    nexigen_videoview_com nexigen_videoview_model nexigen_app Threads::Threads)
target_include_directories(nexigen-videoview PRIVATE
    ${NEXIGEN_VIDEOVIEW_DIR}
    ${NEXIGEN_VIDEOVIEW_DIR}/model
    ${NEXIGEN_VIDEOVIEW_DIR}/backend)

if(NEXIGEN_VIDEOVIEW_GUI)
    target_link_libraries(nexigen-videoview PRIVATE nexigen_imgui nexigen_glfw)
    target_compile_definitions(nexigen-videoview PRIVATE NEXIGEN_VIDEOVIEW_GUI=1)
    target_include_directories(nexigen-videoview PRIVATE ${NEXIGEN_VIDEOVIEW_DIR}/ui)
    target_sources(nexigen-videoview PRIVATE
        ui/pane_spec.cpp
        ui/videoview_window.cpp)
endif()

add_test(NAME nexigen_videoview_help COMMAND nexigen-videoview --help)
set_tests_properties(nexigen_videoview_help PROPERTIES TIMEOUT 60 LABELS "tools;videoview")

add_test(NAME nexigen_videoview_version COMMAND nexigen-videoview --version)
set_tests_properties(nexigen_videoview_version PROPERTIES
    TIMEOUT 60 LABELS "tools;videoview"
    PASS_REGULAR_EXPRESSION "nexigen-videoview 1\\.0\\.0")

add_test(NAME nexigen_videoview_invalid_args COMMAND nexigen-videoview --no-such-option)
set_tests_properties(nexigen_videoview_invalid_args PROPERTIES
    WILL_FAIL TRUE TIMEOUT 60 LABELS "tools;videoview")

add_test(NAME nexigen_videoview_cli_contract
    COMMAND bash ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli_contract_test.sh
            $<TARGET_FILE:nexigen-videoview>)
set_tests_properties(nexigen_videoview_cli_contract PROPERTIES
    TIMEOUT 60 LABELS "tools;videoview")

if(NEXIGEN_VIDEOVIEW_GUI)
    add_test(NAME nexigen_videoview_ui_smoke
        COMMAND xvfb-run -a $<TARGET_FILE:nexigen-videoview> --ui-smoke)
    set_tests_properties(nexigen_videoview_ui_smoke PROPERTIES
        TIMEOUT 120 LABELS "tools;videoview;gui"
        PASS_REGULAR_EXPRESSION "UI_SMOKE frames=1")

    add_test(NAME nexigen_videoview_ui_splash
        COMMAND xvfb-run -a $<TARGET_FILE:nexigen-videoview> --ui-splash)
    set_tests_properties(nexigen_videoview_ui_splash PROPERTIES
        TIMEOUT 120 LABELS "tools;videoview;gui"
        PASS_REGULAR_EXPRESSION "UI_SPLASH placeholder=1")

    add_test(NAME nexigen_videoview_ui_views
        COMMAND xvfb-run -a $<TARGET_FILE:nexigen-videoview> --ui-views)
    set_tests_properties(nexigen_videoview_ui_views PROPERTIES
        TIMEOUT 120 LABELS "tools;videoview;gui"
        PASS_REGULAR_EXPRESSION "UI_VIEWS live=0 replay=0 mode=live")

    add_test(NAME nexigen_videoview_ui_focus
        COMMAND xvfb-run -a $<TARGET_FILE:nexigen-videoview> --ui-focus)
    set_tests_properties(nexigen_videoview_ui_focus PROPERTIES
        TIMEOUT 120 LABELS "tools;videoview;gui"
        PASS_REGULAR_EXPRESSION "UI_FOCUS panes=4")

    add_test(NAME nexigen_videoview_ui_actions
        COMMAND xvfb-run -a $<TARGET_FILE:nexigen-videoview> --ui-actions)
    set_tests_properties(nexigen_videoview_ui_actions PROPERTIES
        TIMEOUT 120 LABELS "tools;videoview;gui"
        PASS_REGULAR_EXPRESSION "UI_ACTIONS selected= seek=1")
endif()

install(TARGETS nexigen-videoview RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
