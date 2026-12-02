# Design

## Context

See `proposal.md` - Why. `CompositeLogger` already folds `dropped()` and
`pending()` with constrained `for_each` loops. `NullLogger` already returns zero
for those two. The new async logger diagnostics (`flush_diagnostic`,
`startup_diagnostic`, `skipped_records`) have no composite/null counterpart.

## Goals / Non-Goals

**Goals:**

- Make the composite answer the same diagnostic questions as its members.
- Keep zero/empty behavior for an empty composite and `NullLogger`.
- Preserve compile-time availability: a member without a snapshot removes only
  that aggregate.
- Keep the fold cold and allocation-free.

**Non-Goals:**

- Changing `dropped()`/`pending()` or async logger diagnostics.
- Adding per-member history or a new public diagnostic type.
- Changing the `Logger` concept or hot paths.

## Decisions

### D1: NullLogger zero snapshots

Add:

```cpp
[[nodiscard]] std::string_view flush_diagnostic() const noexcept { return {}; }
[[nodiscard]] std::string_view startup_diagnostic() const noexcept { return {}; }
[[nodiscard]] std::size_t skipped_records() const noexcept { return 0U; }
```

`NullLogger` includes `<string_view>`. Its existing zero `dropped()`/`pending()`
remain unchanged.

### D2: Composite constrained folds

`CompositeLogger` gains:

```cpp
[[nodiscard]] std::size_t skipped_records() const noexcept
    requires(requires(const Loggers& lg) {
        { lg.skipped_records() } noexcept -> std::same_as<std::size_t>;
    } && ...)
{
    std::size_t total = 0U;
    this->for_each([&total](const auto& lg) noexcept {
        total += lg.skipped_records();
    });
    return total;
}
```

and first-non-empty folds:

```cpp
[[nodiscard]] std::string_view flush_diagnostic() const noexcept
    requires(requires(const Loggers& lg) {
        { lg.flush_diagnostic() } noexcept -> std::same_as<std::string_view>;
    } && ...)
{
    std::string_view result{};
    this->for_each([&result](const auto& lg) noexcept {
        if (result.empty()) {
            result = lg.flush_diagnostic();
        }
    });
    return result;
}
```

`startup_diagnostic()` mirrors this fold. Pack order is the tie-breaker; the
first non-empty member wins. The returned view is borrowed from the member and
stays valid while the composite owns that member.

The empty pack satisfies the requires-expressions vacuously and returns zero or
empty. A member that hides/lacks a method makes only that aggregate unavailable,
matching the existing `dropped()`/`pending()` pattern.

### D3: Tests

Extend the composite test fixtures:

- `SnapshotProbe` gains `skipped_count`, `flush_text`, `startup_text`;
- `SnapshotlessLogger` hides the three new methods alongside `dropped`/`pending`;
- availability probes `HasAggregateSkipped`, `HasAggregateFlushDiagnostic`,
  `HasAggregateStartupDiagnostic`;
- static assertions for empty/Null true and Snapshotless false;
- runtime test: sum skips; first non-empty diagnostics (first empty, second set;
  both set picks first); `CompositeLogger<NullLogger>` and empty report zero/empty;
- NullLogger test: all three snapshots zero/empty.

### D4: Documentation

Update composite/null Doxygen and specs. No hot-path or async logger change.

## Risks / Trade-offs

- **First-non-empty diagnostic** -> a composite with several failures reports
  one reason in pack order. Per-member details remain available through
  `get<>()`.
- **Borrowed string_view** -> the composite owns its members, so the returned
  view is valid for the composite's lifetime; member destruction invalidates it
  like any other borrowed diagnostic.
- **Compile-time availability** -> a member without the hook removes only that
  aggregate, not the whole composite.
- **No allocation** -> folds are `const noexcept` snapshots; no new member state.

## Migration Plan

1. Add NullLogger snapshots.
2. Add composite constrained folds.
3. Extend availability probes and composite/null tests.
4. Update docs and run the full matrix.

Rollback is a revert; no persisted data or hot-path impact.

## Open Questions

None.
