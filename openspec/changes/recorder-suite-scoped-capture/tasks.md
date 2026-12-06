# Tasks

## 1. Per-suite service names

- [x] 1.1 Add `run_id` (and validation that it is a safe service-name segment) to `RecorderDaemonConfig`; derive `Nexigen/<run_id>/<stream>` names in `main.cpp` when `run_id` is set, falling back to the configured defaults otherwise.

## 2. `run_id` in the session manifest

- [x] 2.1 Add `run_id` to `StorageSettings` and `SessionManifest`, populate it at session open, and serialize it in `session.json` (ADL `to_json`/`from_json`).

## 3. Schema-carrying event capture

- [x] 3.1 Add the `com::SchemaDescriptor` type (fixed, trivially-copyable: name, encoding, bounded descriptor bytes, CRC) and a pub-sub round-trip proof-of-concept test. Producer integration that publishes a descriptor on a companion schema channel is tracked as follow-up and gated on the codegen schema source.
- [ ] 3.2 In the recorder, subscribe to the run's schema and data channels; embed each announced schema as a `SchemaDeclare` and declare a channel referencing it before the first record, so every dataset is schema-decodable (no opaque datasets).

## 4. Run-scoped video capture

- [x] 4.1 Derive the video encoder's session from `run_id` and write frames through `append_video` into that session (transport unchanged).

## 5. Verification

- [ ] 5.1 Add/extend recorder tests: run-scoped service selection, unscoped default fallback, `run_id` manifest round-trip, type-agnostic event capture of multiple payload types, and run-scoped video; build (`cmake --build build -j 64`) and run the recorder suite green.
