# Tasks

## 1. Intrusive live-pool registry

- [ ] 1.1 Replace `max_live_pools`/`live_pools_` with a private
      `ShardPool* registry_next_`, `inline static std::atomic_flag
      registry_lock_` and `inline static ShardPool* registry_head_`; add the
      `RegistryGuard` acquire/yield/release helper.
- [ ] 1.2 Rewrite `register_live()` to push under the lock,
      `unregister_live()` to unlink under the lock, and `release_tls()` to scan
      and release under the same lock; keep `instance_id_` checks unchanged.
- [ ] 1.3 Update `ShardPool` Doxygen: unbounded intrusive registry, cold-path
      lock, no producer steady-state access, destructor removes the node.

## 2. Tests

- [ ] 2.1 Add a core test with 65 live `ShardPool` instances of one
      instantiation: one producer thread per pool claims a slot and exits; assert
      every pool's slot becomes `Draining`.
- [ ] 2.2 Keep/verify the stale-TLS test: a pool destroyed before its producer
      exits causes no write into the destroyed object and no sanitizer report.
- [ ] 2.3 Verify the producer steady-state path does not reference the registry
      lock/head (source inspection plus the existing latency/throughput tests).

## 3. Documentation

- [ ] 3.1 Update the logging article/GLOSSARY if they mention the live-pool
      registry or its 64-pool cap; otherwise add a short note that the registry
      is unbounded and cold-path only.

## 4. Integration verification

- [ ] 4.1 Build and run Debug and Release with
      `scripts/build.sh build-debug build-release`; run the core and logging
      suites and verify 0 failures.
- [ ] 4.2 Build and run TSan and ASan
      (`-DNEXIGEN_ENABLE_TSAN=ON` / `-DNEXIGEN_ENABLE_ASAN=ON`); verify 0
      failures, including the 65-pool registry test.
- [ ] 4.3 Run `clang-format` and `clang-tidy` on the changed sources (or
      `scripts/validate.sh`) and verify the gates are clean.
- [ ] 4.4 Run `openspec validate --strict fix-shard-pool-registry` and verify the
      change is valid.
- [ ] 4.5 Run `graphify update .` after the code changes and verify the graph
      refresh completes.

## Workflow follow-up

- Archive the change after the project's review requirements are satisfied.
- Verify the archived spec and the graph output.
