# Spec Delta

## ADDED Requirements

### Requirement: Live-pool registration is unbounded

Every live `ShardPool` of one instantiation SHALL remain discoverable by TLS slot
release regardless of how many pools are alive. Registration SHALL NOT silently
drop entries at a fixed cap; destruction SHALL unregister the pool, and a stale
TLS entry SHALL NOT touch a destroyed pool. The registry SHALL remain cold-path;
producer steady state SHALL NOT access it.

#### Scenario: More than 64 live pools keep slot release

- **WHEN** more than 64 pools of the same instantiation are alive and a producer
  thread that claimed a slot in each exits
- **THEN** every pool observes the exited owner's slot as `Draining`, with no
  silently unregistered pool

#### Scenario: A destroyed pool is never touched by a stale TLS entry

- **WHEN** a pool is destroyed while a producer thread still holds its TLS
  registration and that thread later exits
- **THEN** the release path finds no live owner, performs no write into the
  destroyed pool, and no sanitizer reports a use-after-free

#### Scenario: Producer steady state stays registry-free

- **WHEN** a registered producer logs in a measured loop
- **THEN** no registry lock, head traversal, or registry mutation occurs on the
  enqueue path
