# Design

## Context

See proposal.md. `core/serialization_mandate.hpp` provides
`std::formatter<T>` (partial, constrained on `MandateToString`) and a generic
`nexigen::to_string` template. The seven logging struct formatters are pure
delegates to `to_string()`, exactly what the generic partial renders.

## Goals / Non-Goals

**Goals:**

- Delete the seven redundant delegate formatters and rely on the generic partial.

**Non-Goals:**

- No removal of the free `to_string(const T&)` mirrors (deliberate ADL + overload).
- No change to the mandate machinery in `core`.

## Decisions

### D1 — Delete the seven delegate formatters

Remove the `std::formatter<T>` specializations for the seven structs. Each type
satisfies `MandateToString` (member `to_string()` returning `std::string`,
convertible to `std::string_view`), so the partial
`std::formatter<T> : MandateFormatter<T>` applies and renders identically. The
`MandateFormatter::format` member arm (`value.to_string()`) matches the deleted
bodies exactly.

Rationale: one generic body instead of seven copies; a future logging value type
needs no formatter.

Alternatives considered:

- Deleting the free `to_string` mirrors too — rejected: they are the mandate-9
  ADL entry points and the preferred non-template overload, established by
  `refactor-serialization-mandate`.
- A logging-local formatter base — rejected: the core generic partial already
  exists and is the project-wide mechanism.

### D2 — Visibility is already guaranteed

Every affected logging header includes `core/result.hpp`, which includes
`core/serialization_mandate.hpp`, so the generic partial is visible in any TU
that includes a logging header. No new include is required.

## Risks / Trade-offs

- **A type whose `to_string()` is not `string_view`-convertible** → none of the
  seven; all return `std::string`.
- **Ambiguity with the free mirror** → none; the generic formatter uses the
  member `to_string()` arm, the free mirrors serve `to_string(v)` calls, and the
  two surfaces do not overlap.

## Migration Plan

None — delete seven blocks. Rollback is a revert.
