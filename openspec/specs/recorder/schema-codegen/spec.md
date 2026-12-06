# recorder/schema-codegen Specification

## Purpose

Generates the schema descriptor of a POD message type from its definition, so producers embed the exact field layout without hand-authoring it.

## Requirements

### Requirement: Descriptors are generated from the type definition

The codegen SHALL produce a `nexigen.pod` field-layout descriptor for a given POD type, listing every field's name, type, byte offset, element size, count, and stride. The generated descriptor SHALL equal the layout the compiler assigns, so a reordered or renamed field SHALL change the descriptor in lockstep with the struct.

#### Scenario: a generated descriptor matches the struct layout

- **WHEN** a descriptor is generated for a `CanMessageBatch` POD
- **THEN** each field's offset, element size, and stride equal the values a hand-written layout would record

#### Scenario: a struct change updates the descriptor

- **WHEN** a field is reordered or renamed in the struct and the descriptor is regenerated
- **THEN** the descriptor reflects the new layout without a separate hand edit

#### Scenario: generated descriptors round-trip through the recorder

- **WHEN** a generated descriptor is embedded as a `SchemaDeclare`
- **THEN** `nexigen-export` decodes the payload into the fields using the descriptor alone
