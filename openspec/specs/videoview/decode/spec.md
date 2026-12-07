# videoview/decode Specification

## Purpose

Turns a raw video payload into a displayable RGB frame off the render thread,
covering the uncompressed codecs the recorder can carry without a media library.

## Requirements

### Requirement: Raw codec coverage

The decoder SHALL decode the raw video codecs `RawRgb24`, `RawBgr24`,
`RawNv12`, `RawYuv420p`, and `RawBayer8` into RGB pixels. It SHALL NOT require
an external media library for these codecs.

#### Scenario: Packed RGB is uploaded directly
- **WHEN** a `RawRgb24` frame is decoded
- **THEN** its pixels become an RGB image without channel conversion

#### Scenario: Planar YUV is converted to RGB
- **WHEN** a `RawNv12` or `RawYuv420p` frame is decoded
- **THEN** the result is a correct RGB image of the declared dimensions

#### Scenario: Bayer is demosaiced
- **WHEN** a `RawBayer8` frame is decoded
- **THEN** the result is an RGB image of the declared dimensions

### Requirement: Off-thread decode, on-thread upload

Pixel decoding SHALL run on a dedicated decode thread that never touches the
graphics context, and the render thread SHALL only upload the latest decoded
frame into a texture and draw it. A frame SHALL NOT block the render loop while
a newer frame is already available.

#### Scenario: Decode thread does not touch GL
- **WHEN** the decode thread converts a frame
- **THEN** it writes only to the shared decoded-frame slot and calls no graphics API

#### Scenario: Render skips to latest
- **WHEN** several frames are decoded between two render passes
- **THEN** the render uploads only the newest one

### Requirement: Unsupported codec is explicit

A compressed codec (`JpegXs`, `H264`, `H265`, `Av1`) or an unknown codec SHALL
be rejected with a named status rather than decoded incorrectly. Compressed
decode is deferred and SHALL NOT be attempted.

#### Scenario: Compressed codec reports unsupported
- **WHEN** a frame declares `H265`
- **THEN** the viewer reports that the codec is not supported and displays no corrupt frame

#### Scenario: Unknown codec reports unsupported
- **WHEN** a frame declares an unrecognized codec tag
- **THEN** the viewer reports it and counts the rejection

### Requirement: Decode status serialization

The decode status vocabulary SHALL provide `to_string`, `from_string`,
`std::formatter`, and non-throwing `to_json`/`from_json` under
`JSON_NOEXCEPTION=1`.

#### Scenario: Decode status round-trips
- **WHEN** every decode status value passes through text and JSON
- **THEN** its canonical spelling round-trips
