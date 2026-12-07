# Tasks

## 1. Named video streams — transport (A)

- [x] 1.1 Add a shared `safe_id` stream-name validator in `nexigen::com` (reusing the `app` contract: `[A-Za-z0-9._-]`, non-empty, no `..`, bounded); verify unit tests cover valid and invalid names
- [x] 1.2 Add `stream_name` to `VideoStreamConfigDescriptor`, bump the encoding to `nexigen.video.config.v2`, keep `static_assert(sizeof(...) == kSchemaDescriptorDataBytes)`, extend `to_string`/formatter/JSON, and update `parse_video_stream_config_descriptor`; verify descriptor round-trip and invalid-name tests pass
- [x] 1.3 Add a per-stream service-naming helper producing `Nexigen/<run_id>/Video/<stream_name>`; verify a unit test asserts the exact name and rejects an empty/invalid run id
- [x] 1.4 Update `tests/tools/recd_video_producer.cpp` to declare a stream name, announce it in the config descriptor, and publish on `Video/<name>`; verify the recorder video smoke test still records end to end
- [x] 1.5 Update Doxygen comments (`/// @brief/@param/@return/@tparam`) in the touched `include/nexigen/com/*.hpp` headers; verify the docs build has no warnings for them

## 2. Recorder — multi-stream named capture (B)

- [x] 2.1 Add `stream_name` to stored `VideoStreamConfig`/`VideoFrameRef` and the segment catalog, bump the storage format version, and read old sessions back as `unnamed`; verify serialization (`to_string`/formatter/JSON) and fallback tests pass
- [x] 2.2 Make the recorder subscribe to the run's `Video/<name>` streams (enumerated from schema announcements) and drain each into its own segment; verify an integration test with two named producers lands both streams
- [x] 2.3 Keep video gap reporting per stream; verify a sequence jump on one stream reports a gap without affecting the other
- [x] 2.4 Make `nexigen-export` list video datasets and extract each by stream name; verify `list`, `info`, and `video` commands separate `up_right_front_cam` and `rear`
- [x] 2.5 Update Doxygen comments in the touched `include/nexigen/recorder/*.hpp` headers; verify the docs build is clean

## 3. Viewer skeleton (C)

- [x] 3.1 Create `tools/nexigen-videoview/` from the sibling layout (option-gated CMake, `main.cpp`, `cli.*`, `model/`, `backend/`, `ui/`, empty panes) with `nexigen_videoview_tests` registered in CTest and coverage; verify the GUI build links and `check_complexity.py` stays green
- [x] 3.2 Add the stable `--help`/`--version`/unknown-flag/`--session` CLI contract; verify a CLI test diffs the outputs

## 4. Viewer model — registry, sources, decode, config

- [x] 4.1 Implement `StreamRegistry` (live + offline entries, alias map, TTL expiry; pin and document the default TTL); verify model tests cover add, expire, and alias lookup
- [x] 4.2 Implement the `FrameSource` interface plus `LiveFrameSource` and `OfflineFrameSource`; verify model tests show both expose the same acquire/seek/play/pause surface
- [x] 4.3 Implement the raw decode seam (`RawRgb24`, `RawBgr24`, `RawNv12`, `RawYuv420p`, `RawBayer8`) and the explicit unsupported-codec status for `JpegXs`/`H264`/`H265`/`Av1`; verify pixel-correctness and rejected-codec tests pass
- [x] 4.4 Implement `VideoViewConfig`, viewer state, and resource-settings serialization under mandates 9/10/11; verify round-trip and hostile-JSON tests pass
- [x] 4.5 Update Doxygen comments in the new `tools/nexigen-videoview/model/*.hpp` headers; verify the docs build is clean

## 5. Viewer backend — capture, replay, resources

- [x] 5.1 Implement `LiveCaptureThread` (open `Video/<name>`, `parse_video_frame`, decode, publish to an SPSC latest-frame hand-off with `alignas(64)` cursors and release/acquire ordering); verify a transport test with a real publisher/consumer passes and skips cleanly without transport
- [x] 5.2 Implement `ReplayThread` over `SessionReader::for_each` + `read_video` with a bounded lookahead; verify an offline test replays a recorded stream and seeks without unbounded memory
- [x] 5.3 Wire `ResourceGuard` ECO throttling and drop/decode-latency/hand-off-depth metrics and transport-error logging; verify the resource tests enter/exits ECO and account drops
- [x] 5.4 Update Doxygen comments in the new `tools/nexigen-videoview/backend/*.hpp` headers; verify the docs build is clean

## 6. Viewer UI — panes and scripted tests

- [x] 6.1 Implement the `PaneSpec` table (`draw_stream_list`, `draw_video`, `draw_controls`, `draw_stats`), the shared frame loop, aspect-fit GL texture upload, and the empty-stream placeholder
- [x] 6.2 Add scripted UI tests (`smoke`, `views`, `focus`, `splash`, `actions`) under `xvfb-run`, registered in CTest; verify each asserts its exact output lines
- [x] 6.3 Add a golden pane-list test (labels and order snapshot); verify it is unchanged by a pane refactor
- [x] 6.4 Update Doxygen comments in the new `tools/nexigen-videoview/ui/*.hpp` headers; verify the docs build is clean

## 7. Integration and cross-cutting quality

- [x] 7.1 Compile and pass 100% of unit tests under Debug, Release (`-O3 -march=native -flto` with latency gates), ThreadSanitizer (`-DNEXIGEN_ENABLE_TSAN=ON`), and AddressSanitizer (`-DNEXIGEN_ENABLE_ASAN=ON`)
- [x] 7.2 Keep the complexity gate green: `python3 cmake/check_complexity.py` reports 0 functions > 15, tool mean CCN <= 3.0 (target 2.5), and every 12–15 function is split or allowlisted with a reason
- [x] 7.3 Meet coverage floors: `scripts/validate.sh --tier coverage` passes with the `tools` module at or above its floor
- [x] 7.4 Update `docs/architecture.md` Mermaid diagrams, `GLOSSARY.md`/`GLOSSARY_RUS.md` for new terms and the observability path, and add a `docs/agents/monitor-tool-recipe.md` refinement-log row
- [x] 7.5 Run `graphify update .` and verify the knowledge graph is current

## Deferred (TODO, not this change)

- Compressed codec decode: H264/H265/AV1/JPEG XS (needs a decoder or `nexigen_media`).
- Multi-view layout: camera grid / picture-in-picture.
- Thumbnails in the stream list (only after a thorough cost investigation).

## Workflow follow-up

- Archive the change after the project's review requirements are satisfied.
