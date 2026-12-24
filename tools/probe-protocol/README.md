# tools/probe-protocol — shared probe protocol library

Tool-only static library `nexigen_probe_protocol` (namespace
`nexigen::tools::probe::protocol`) shared by the privileged `nexigen-probe`
tool and unprivileged clients such as `nexigen-metrics-bridge`. It contains no
privileged syscalls, requires no COM/Rust dependency, and installs no headers.

## Build isolation

`tools/probe-protocol` is configured when `NEXIGEN_BUILD_PROBE=ON` or
`NEXIGEN_BUILD_BRIDGE=ON`. It links only `nexigen_core` and is never installed
or exported through the package configuration. Its conversion/codec tests are
registered as `nexigen_probe_protocol_tests` (`ctest -R probe_protocol`).

## Binary protocol schema

All wire encoding is fixed little-endian; JSON is cold diagnostics/config only.

- **Frame header**: exactly 32 bytes — `magic` u32 (`NXP1`), `kind` u16,
  `flags` u16 (bit0 `resync_required`), `schema_version` u32 (currently `1`),
  `payload_size` u32, `sequence` u64, `request_id` u64.
- **Bounds**: `payload_size <= max_payload_bytes` (probe configuration
  23402..65536, hard cap 65536); decoders reject truncated, trailing, wrong-version,
  unknown-kind, wrong-magic, and oversized payloads with bounded allocations.
- **Messages**: `Hello`, `HelloAck`, `Request`, `Response`, `Batch`, `Gap`,
  `Health`, `Bye`. `Response` payloads are an encoded `ProbeResponse` followed
  by an optional cold payload (health status, metric catalog, client list,
  value snapshot, or health + value snapshot for `Resync`).
- **Versioning**: `ProbeProtocolVersion` negotiates major/minor; major mismatch
  returns `VersionMismatch` and closes, compatible minors negotiate the lower
  minor. Unknown future frame kinds return `Unsupported` without state change.
- **Authentication**: `ProbeHello` carries only version/client id/nonce; the
  auth token is a separate bounded handshake credential (`u16` length <= 4096
  bytes followed by token bytes), compared in constant time and zeroized;
  diagnostics/JSON redact authentication material.

## Fixed encoded and public layout sizes

The `static_assert`s in the headers and the unit tests pin these values:

| Type | Bytes |
|---|---:|
| `ProbeFrameHeader` | 32 |
| `ProbePlacementStatus` | 4 |
| `ProbeResourceLimitsStatus` | 56 |
| `ProbeSeriesLabels` | 328 |
| `ProbeGapMarker` | 32 |
| `ProbeSeriesEnvelope` | 2136 |
| `ProbeBatch` | 17104 |
| `ProbeMetricCatalogEntry` | 72 |
| `ProbeMetricCatalog` | 4632 |
| `ProbeClientStatus` | 176 |
| `ProbeClientList` | 2832 |
| `ProbeMetricValue` | 360 |
| `ProbeValueSnapshot` | 23064 |
| `ProbeOfflineSnapshotHeader` | 64 |
| `ProbeOfflineRecordHeader` | 16 |

## Codec rules

- `encode_*` writes into a caller-owned span, rejects undersized buffers,
  invalid enum values, missing NUL terminators, and out-of-range counts.
- `decode_*` requires the exact encoded size, validates counts and schema
  versions, forces fixed-char buffers to stay NUL-terminated, and performs no
  heap allocation inside the protocol library.
- All message payload codecs (`encode_probe_*` / `decode_probe_*`) share the
  same bounded little-endian helpers; callers preallocate payload buffers and
  reuse them per connection.

## Offline snapshot record reuse

The offline snapshot format reuses the exact protocol payload codecs:

- 64-byte file header (`ProbeOfflineSnapshotHeader`): magic `NXPP`,
  `format_version=1`, `header_size=64`, `schema_version=1`, flags (bit0
  complete, bit1 limit-truncated, bit2 UTC-valid), creation timestamps,
  record/payload/max-byte counts, and a CRC-32C over the first 56 header bytes.
- 16-byte record header (`ProbeOfflineRecordHeader`): `record_type` u16
  (1 batch, 2 gap, 3 health), `flags` u16, `payload_size` u32,
  `payload_crc32c` u32, `sequence` u32 (starts at 1, strictly increasing).
- Record payload starts 8-byte aligned and is padded to an 8-byte boundary;
  payload bytes are exactly `ProbeBatch`, `ProbeGapMarker`, or
  `ProbeHealthStatus` encoded by the same protocol codecs. Readers validate
  CRCs, sizes, sequence, trailing bytes, and decode each record type.
