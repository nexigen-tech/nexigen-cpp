# Spec Delta

## MODIFIED Requirements

### Requirement: Observe application and tool-local packaging

`tools/nexigen-observe/` SHALL build the read-only `nexigen-observe` executable from tool-local static libraries under the tool directory (not installed library headers), linking only public lower-rank modules. It SHALL embed an English static Web UI and a vendored chart library with no CDN, Node runtime, or build-time network access, SHALL have no dependency on the retired `nexigen-hub`/`nexigen_hub` target, headers or runtime, and SHALL serve one host with one backend per host in v1.

#### Scenario: Tool-local targets build without library headers

- **WHEN** a Linux COM-enabled build configures with observe enabled
- **THEN** the `nexigen-observe` target and its tool-local libraries build from `tools/nexigen-observe/`, and no observe header is installed under `include/nexigen/`

#### Scenario: Static UI assets are embedded

- **WHEN** the UI is requested from a running observer with outbound network access blocked
- **THEN** the page and vendored chart assets load from the binary origin without any external asset request

#### Scenario: Observer is independent of nexigen-hub

- **WHEN** the observer is built and run
- **THEN** no `nexigen_hub` target or hub header exists in the tree and the observer neither links nor starts a hub executable nor depends on hub files, services, or metadata

#### Scenario: One backend per host

- **WHEN** a second observer attempts to bind the same listen address on the host
- **THEN** startup fails with a bind diagnostic and no multi-host or federation endpoint exists
