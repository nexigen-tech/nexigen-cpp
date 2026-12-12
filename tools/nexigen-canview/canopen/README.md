The viewer's CANopen history glue: `canopen_reindex` reassigns each retained
record's node index after the bindings change. The decoders, the node registry,
the router rebuild and the EDS cache live in the canopen module's decode layer
(`nexigen/canopen/decode/`, target `nexigen::canopen::decode`) — see ADR 0028.
