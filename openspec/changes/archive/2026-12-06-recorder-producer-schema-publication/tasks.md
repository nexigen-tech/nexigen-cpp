# Tasks

## 1. Shared naming helper

- [x] 1.1 Add a shared service-naming helper (`Nexigen/<run_id>/<stream>` when `NEXIGEN_RUN_ID` is set, else the default) and use it in the log/metric/trace daemon configs and application sink configs; verify the default (unset) path is unchanged.

## 2. Producer schema publication

- [x] 2.1 Wire `com::SchemaPublisher` into an event producer (e.g. `hw/can` `CanPublisher`) so it announces its payload type's schema on `Nexigen/<run_id>/Schema` and re-announces on an interval.

## 3. Verification

- [x] 3.1 Add a test that a run-scoped producer publishes on its run's service and its schema is announced; build and run the affected suites green.
