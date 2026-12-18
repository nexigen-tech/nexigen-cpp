# Spec Delta

## ADDED Requirements

### Requirement: HTTP server separates routing, SSE hub and transport seams

`HttpServer` internals SHALL separate socket-free HTTP routing/response construction, socket-free SSE session/protocol handling and the epoll/socket transport loop, with direct unit tests for the routing and SSE seams. Public API, limits, status codes, headers, JSON, embedded assets and SSE behavior SHALL remain unchanged, and no new public header SHALL be added.

#### Scenario: Routing seam is socket-free and directly tested

- **WHEN** request parsing, route matching and non-SSE handlers are exercised for health, tree, streams, recent, assets, errors and keep-alive
- **THEN** they return the same status, headers, bodies and HTTP limits without opening sockets or epoll, and the routing unit tests cover those cases

#### Scenario: SSE seam owns session protocol without sockets

- **WHEN** SSE start/replay, `Last-Event-ID` cursor, snapshot boundaries, gaps, tree events, live dispatch, heartbeat and overflow/close decisions are exercised at the SSE hub seam
- **THEN** it formats the same chunked frames and event ordering with in-memory output and no socket calls, and returns close decisions to the transport

#### Scenario: Transport behavior and budgets are preserved

- **WHEN** the full hub unit, CLI, raw-socket, fuzz/fault/pressure, coverage and matrix tests run
- **THEN** all existing HTTP/SSE behavior passes unchanged, each function stays within CCN 15 (target 12), hub coverage remains at least its 97.0 floor, `http_server.cpp` is slimmed within its recorded size target, and public headers/module edges/targets are unchanged
