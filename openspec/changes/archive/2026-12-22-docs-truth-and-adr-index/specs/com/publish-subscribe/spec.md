# Spec Delta

## MODIFIED Requirements

### Requirement: Zero-copy publication

`nexigen::com::Publisher<T, H = void>` SHALL let the producer borrow a shared-memory
slot through `loan_uninit()` returning `SampleMut<T, H>`, construct the payload in
place, and hand it over with `send()`. The payload SHALL never be serialized, copied
between buffers or heap-allocated: the subscriber observes the very bytes the producer
wrote. With a non-void custom header `H`, `SampleMut<T, H>::user_header_mut()` SHALL
give mutable access to the header before `send()`.

#### Scenario: Loan and send delivers the message

- **WHEN** a publisher loans a sample, writes fields into it, and sends it to a connected subscriber
- **THEN** the subscriber receives a sample whose bytes equal the values the producer wrote

#### Scenario: Loan without send returns the slot

- **WHEN** a producer loans a sample and drops it without calling `send()`
- **THEN** the slot returns to the shared pool and the next `loan_uninit()` reuses it without pool exhaustion

#### Scenario: Custom header is written before send and read after receive

- **WHEN** a publisher and subscriber are created with a non-void custom header type `H`, the publisher writes into `user_header_mut()` before `send()`, and the subscriber reads `user_header()` after `receive()`
- **THEN** the subscriber observes the exact same header bytes the publisher wrote
