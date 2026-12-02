# Proposal

## Why

The project already owns the serializer mandate machinery in
`core/serialization_mandate.hpp`: a constrained generic `std::formatter<T>`
partial that renders any `MandateToString` type through its `to_string()`
(change `refactor-serialization-mandate`). Seven logging struct types still
hand-write the identical delegate specialization:

```cpp
template <> struct std::formatter<T> : std::formatter<std::string_view> {
    template <class Ctx> auto format(const T& v, Ctx& ctx) const {
        const std::string text = v.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
```

Each is byte-for-byte what the generic partial already produces, so they are
pure boilerplate that can drift and that every future logging value type copies.

## What Changes

- Delete the seven delegate `std::formatter` specializations:
  `ConsoleLoggerConfig`, `DroppedStats`, `FileLoggerConfig`,
  `Iceoryx2LoggerConfig`, `LogDaemonConfig`, `LogFrame`, `SpamProtectionConfig`.
  The generic partial (visible transitively through `core/result.hpp`) then
  serves `std::format("{}", value)` identically.

Explicitly out of scope: the eleven free `to_string(const T&)` mirrors stay.
They are the mandate-9 ADL entry points for non-`nexigen` call sites and the
non-template overload that outranks the generic `nexigen::to_string` template —
not boilerplate (established by `refactor-serialization-mandate`).

## Capabilities

### New Capabilities

None.

### Modified Capabilities

None.

Pure refactor: no spec-level behavior change; opts out of specs
(`skip_specs: true`).

## Impact

- **Code:** seven `include/nexigen/logging/*.hpp` files (formatter blocks removed).
- **Performance/latency/memory:** none (cold-path formatting, same call graph).
- **APIs:** none — `std::format("{}", value)` still works for every affected type.
- **Dependencies:** the generic formatter is already transitively included via
  `core/result.hpp`, which every logging header includes.
