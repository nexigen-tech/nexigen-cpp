# Tasks

## 1. Document the one-shot bind_meter contract

- [x] 1.1 Add a `@note` to `detail::Producer::bind_meter` (producer.hpp) stating the binding is effectively one-shot: re-binding a real meter creates a fresh counter set and orphans the previous one (the provider owns counter storage for its lifetime; there is no release API). Verify: the note is present and the Debug build compiles.

- [x] 1.2 Add the same `@note` to `detail::LoggerCore::bind_meter` (logger_core.hpp). Verify: note present; Debug build compiles.

## 2. Verification

- [x] 2.1 Debug build (`scripts/build.sh build-debug`) green. Verify: no compile errors from the doc-only edits.

- [x] 2.2 `openspec validate "clarify-bind-meter-contract"` clean. Verify: change remains valid with `skip_specs: true`.

## Workflow follow-up

- Archive the change after review; `skip_specs: true` means the archive performs no spec-update operations.
