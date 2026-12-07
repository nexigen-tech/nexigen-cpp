# Spec Delta

## ADDED Requirements

### Requirement: Variable-size payload publication

`com` SHALL support a bounded variable-size payload for messages whose length varies per sample, such as compressed video frames. A publisher SHALL declare a maximum payload size and publish samples whose actual byte length is carried with the sample, and a subscriber SHALL receive the exact bytes and length of each sample without padding.

#### Scenario: a variable-length sample round-trips

- **WHEN** a publisher sends samples of differing lengths up to the declared maximum
- **THEN** a subscriber receives each sample's exact bytes and length

#### Scenario: an oversized sample is rejected

- **WHEN** a producer attempts to publish a sample larger than the declared maximum
- **THEN** the publication fails without corrupting the service
