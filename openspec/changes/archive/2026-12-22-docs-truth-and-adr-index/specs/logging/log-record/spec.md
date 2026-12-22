# Spec Delta

## MODIFIED Requirements

### Requirement: Fixed-size trivially-copyable record

`LogRecord` SHALL be trivially copyable, `alignas(64)`, with inline fields and no heap
indirection; size SHALL be a multiple-of-64 constant from `MessageCapacity`. String
arguments SHALL copy bounded into `arg_payload_` behind a 2-byte length prefix and
truncation flag, never retaining pointers. Other scalar/enum/`chrono::Timestamp`/pointer
arguments SHALL use `align_up(max(8, sizeof(T)), 8)` bytes; string slots divide
proportionally after scalar reservation so `arg_total <= MessageCapacity`.

#### Scenario: Record type properties hold at compile time

- **WHEN** `LogRecord` is inspected in a static assertion
- **THEN** `std::is_trivially_copyable_v` and `alignof(...) == 64` hold, and
  `sizeof(...)` is a compile-time constant that is a multiple of 64

#### Scenario: String-like arguments are copied into record-owned storage

- **WHEN** a `std::string_view`, `const char*` or `char[N]` argument references
  a stack buffer that is destroyed before the record is drained
- **THEN** the consumer observes the copied bytes intact (truncated to the
  string slot with the truncation flag set when too long), never a dangling
  pointer, and ASan reports no use-after-free

#### Scenario: String literal and character array arguments compile

- **WHEN** `logger.info("{}", "hello")` or `logger.info("{}", char_array)` is
  compiled and drained
- **THEN** the call compiles, the consumer renders `hello` (or the array
  content), and no pointer is retained

#### Scenario: Wide scalar does not overwrite its neighbour

- **WHEN** a `long double` is packed immediately before a `std::uint64_t`
- **THEN** both arguments render exactly as `std::format` would render them at
  the call site, and the second argument is not overwritten

#### Scenario: Multiple string arguments fit the default blob

- **WHEN** two `std::string_view` arguments are passed to a logger with the
  default 128-byte message capacity
- **THEN** the call compiles, both strings render, and the compile-time slot
  layout reports `arg_total <= 128`

#### Scenario: Long messages truncate in place

- **WHEN** a packed string-like argument exceeds its inline string-slot
  allowance
- **THEN** the stored copy is truncated to capacity with the truncation flag
  set, the call completes without blocking or allocating, and the consumer
  renders the truncated text

#### Scenario: Short-circuit fields survive the handoff

- **WHEN** a record is enqueued by the producer and dequeued by the consumer
- **THEN** every field - timestamp, level, thread id, location triplet, format
  pointer, callback pointer, payload bytes, length - is observed by the
  consumer exactly as the producer stored it
