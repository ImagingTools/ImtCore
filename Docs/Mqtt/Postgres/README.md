# MQTT persistence (M5): autonomous continuation

## Setup and migration

Apply `Docs/Mqtt/Postgres/schema.sql` to a dedicated PostgreSQL 12+ database as the database owner (also rerun it when upgrading from the earlier M5 patch):

```sh
psql -v ON_ERROR_STOP=1 -f Docs/Mqtt/Postgres/schema.sql
```

Grant the service role USAGE on `mqtt` and SELECT, INSERT, UPDATE, DELETE on its five tables. Use TLS with a trusted CA and a hostname matching the certificate (Qt QPSQL driver, `sslmode=verify-full`). In the ACF composition configure both `SessionStore` and `RetainedStore` to the **same** `MqttPostgresStore` instance from `ImtMqttPck`. Set `Database`, `Host`, `Port`, `User`, and optionally `PoolSize` (default 4, clamped to 1..32). Supply `MQTT_PG_PASSWORD` in the process environment; do not put it in a composition, SQL or a log. The pool opens connections lazily in dedicated QThreads and closes them in their owning threads. SQL statement and lock timeouts are 10s and 5s, respectively. A failed operation closes its connection; an ambiguous commit is never automatically retried.

Use exactly one broker instance per database/schema. Do not run two instances against this schema. Clustering, distributed locking and split-brain prevention are out of scope. A broker without a session store uses volatile sessions. A memory session store is provided for tests, not process durability.

## Durable state and publication

- `mqtt.sessions`: versioned session snapshots (subscriptions, queued QoS 1/2, in-flight PUBLISH messages and their identifiers/order, released QoS 2 identifiers/order, incoming QoS 2 IDs, next ID and offline timestamp). Version 2 includes checkpoint wall-clock time; version 1 remains readable. QoS 0 and live sockets are not persisted.
- `mqtt.retained`: binary topic, payload and QoS. Empty payload removes a retained message. Hash indexes accommodate long binary topic/client IDs; conflicting full keys are compared.
- `mqtt.pending_wills`: independent 16-byte event IDs, client metadata and Will messages. CONNECT atomically checkpoints session creation/reset and the new Will record, including clean sessions. Graceful disconnect/controlled shutdown removes the record in the same transaction as the session transition. Unclean disconnect or takeover leaves it until successful publication. Startup recovers records before accepting connections; storage/sink recovery failures leave the record and fail startup. A Will blocked by a full restored queue stays journaled and is retried after admission, allowing the offline subscriber to reconnect and drain. Failed runtime Will delivery is retried by the separate 1s Will timer while the storage remains healthy. Passwords are never serialized.
- `mqtt.broker_state`: heartbeat every 10 seconds, used with snapshot checkpoint time to approximate the crash time for formerly online sessions. Existing offline timestamps are preserved. Recovered offline snapshots are saved before the heartbeat is advanced, preventing repeated restarts from resetting expiry. This is a conservative last-known-alive estimate, not the exact instant of failure; clock changes and delayed timers can increase error.
- `mqtt.incoming_events`: a stable delivery event ID reserved before external application delivery for persistent inbound QoS 2, keyed by session ID and packet ID, with a SHA-256 fingerprint. A retry of the same PUBLISH retrieves the same ID; a conflicting fingerprint is rejected. Clean session/reset/expiry removes old reservations. This reservation is completed in the same transaction as the incoming QoS 2 marker, retained change, durable subscriber snapshots and any pending-Will deletion. In-memory sessions are not equivalent to this guarantee.

`PublishWithCheckpoint` batches all changed durable session snapshots and retained changes in one transaction when both store interfaces refer to the same PostgreSQL component. Subscribers are notified only after commit. If different stores are configured, atomicity across them is unavailable. On checkpoint failure the broker refuses new connections and schedules shutdown of registered connections; repair storage and restart. `AckAfterSink=false` explicitly permits acknowledgements before delivery and is incompatible with strong delivery guarantees.

### Commit sequencer and group commit

The broker changes only memory under its registry mutex. Each durable change (publication, session checkpoint, CONNECT/DISCONNECT, incoming-event reservation, session removal, heartbeat) is submitted with its snapshots to `CMqttCommitSequencer`, which numbers the changes (tickets) in the order of the in-memory state. The database write runs after the mutex is released: the first waiting thread becomes the leader and commits all pending changes in ticket order with one `IMqttSessionStore::CommitChanges()` call, which `CMqttPostgresStoreComp` executes as one transaction (at most 256 changes). A ticket commits only together with all smaller tickets, so the durable state is always a prefix of the in-memory history; within a batch a session snapshot or retained row superseded by a later change of the same batch is not written (never across a session delete or an incoming-event reservation of that session, see the foreign key of `mqtt.incoming_events`).

- A caller acknowledges nothing (CONNACK, PUBACK, PUBREC, PUBREL, PUBCOMP, SUBACK, UNSUBACK) before its ticket commits.
- A queued delivery carries the ticket of its publication; `CMqttSession::TakeMessagesToSend()` stops at a message whose ticket is not committed and the publisher wakes the subscribers after the commit. Otherwise a subscriber could receive a message whose publication a crash loses and receive it again after the publisher retransmits.
- A retained publication that is submitted but not committed is kept in memory and merged into the retained replay of a new subscription, with its ticket.
- A failed or ambiguous commit fails the batch and every later ticket; the broker fails closed (`persistenceFailed`) as before. A refused incoming-event reservation (conflicting fingerprint) fails only its delivery.
- A non-durable publication (no persistent recipient with QoS 1/2, no durable retained, Will or incoming event) does not wait for the database.

The incoming-event reservation now runs in the same ordered commit stream; an SQL error in it fails the broker closed (earlier: only the delivery). The retained read of a SUBSCRIBE still runs under the registry mutex.

## External application transaction contract

`IMqttIdempotentMessageSink::ProcessMessageOnce(eventId, clientInfo, message)` is an optional application-level contract. For a persistent inbound QoS 2 delivery with `AckAfterSink=true` and the atomic PostgreSQL configuration, the broker passes the same stable 16-byte event ID across ambiguous failures, process restarts and retransmissions. Recovered Wills also have stable event IDs. `CMqttTopicRouterComp` forwards deterministically derived route-specific IDs to capable child sinks (keep the route order stable while events may be retried); legacy child sinks still receive ordinary calls and can duplicate side effects.

To obtain an exactly-once **application effect**, the application's own database transaction must atomically record the event ID and all business changes. For example, in the application-owned schema:

```sql
CREATE TABLE application.mqtt_delivery_receipts (
    event_id bytea PRIMARY KEY CHECK (octet_length(event_id) = 16)
);
```

The application implementation begins a transaction, inserts the ID with `ON CONFLICT DO NOTHING RETURNING event_id`, applies its business changes only if an ID was inserted, and commits both together. Return `SR_ACCEPTED` on a previously committed ID and on a successful new commit; return `SR_FAILED` on errors. Keep receipts for the entire retry horizon; do not delete them while an event can be retried. Roll back the receipt if the business write fails. The actual device-table writes and schema belong to IotPlatform/application code, not to the generic ImtCore broker.

**Do not claim distributed exactly-once for a legacy `IMqttMessageSink`.** The external sink is a separate transaction: it may be invoked again after a crash between its commit and the broker transaction. The new interface allows the application to make that retry idempotent, but the application-specific implementation is not part of this patch. QoS 1 is at-least-once; clean sessions and QoS 0 do not promise process durability. If the broker transaction commits and a network acknowledgement is lost, the stored QoS 2 marker suppresses the repeated PUBLISH and produces PUBREC again. On an uncertain database commit the broker fails closed rather than speculatively replaying the transaction.

## Verification and deployment gates

Build WaveCheck with Qt6 Core, Network, Sql, Test and ACF. For PostgreSQL tests, use an isolated migrated database with TLS:

```sh
export MQTT_PG_TEST=1
export MQTT_PG_DATABASE=mqtt_test
export MQTT_PG_HOST=postgres.example.test
export MQTT_PG_PORT=5432
export MQTT_PG_USER=mqtt
# Provide MQTT_PG_PASSWORD securely in the environment.
```

`CMqttPersistenceTest` contains snapshot round-trip/corruption, broker restart with stored session, checkpoint failure, seeded crash recovery/expiry, clean-session Will shutdown, PostgreSQL round-trip and atomic rollback/reservation tests. The seeded restart tests are not a real killed-process test. `CMqttListenerTest`, `CMqttComponentsTest`, `CMqttConformanceTest`, and the A3/A4 scale/concurrency tests extend the earlier suite. `MQTT_ENFORCE_PERFORMANCE=1` enables the 1s matching budget on a controlled benchmark machine. See `Docs/Mqtt/ConformanceCoverage.md` for the coverage boundaries.

This continuation has not been compiled or run with the real Qt6/ACF SDK and PostgreSQL. Production deployment requires both platform builds, all tests, actual forced process termination/failover and load testing against PostgreSQL, plus a reviewed application-specific idempotent sink. Database writes run outside the registry mutex as an ordered group commit (see above); one writer connection of the pool is busy with them at a time, the others serve reads. Database throughput must be measured for the deployment. Full normative MQTT 3.1.1 conformance and cluster support are not claimed.

### Process-crash test harness

`../CrashCheck` now includes a separate executable and Python driver for real
forced termination, including external-commit, broker-commit, lost-CONNACK,
outgoing QoS 2, Will recovery, expiry and injected ambiguous store-result cases.
The sample sink performs a receipt/effect transaction on a **disposable** database;
it is not a production IotPlatform integration. See `../CrashCheck/README.md`.
The Python wire and subprocess unit tests do not require Qt; the full recovery
scenario still requires compiled Qt/ACF code and a real isolated PostgreSQL server.


### Bounded queues and overload recovery

A reliable publication is admitted only if every matching recipient with effective QoS 1 or 2 has room. The definitive check runs under the registry mutex before changing retained state, incoming QoS 2 markers or recipient queues. If admission fails, `PublishMessage` returns false; in `AckAfterSink=true` mode a publishing client is closed without PUBACK/PUBREC and may retransmit. QoS 0 remains best effort. A subscription whose full retained replay exceeds the available slots gets SUBACK 0x80 without altering an existing subscription for that filter. A pending durable Will waits for queue space and is retried by the separate 1-second Will timer; recovery does not refuse startup merely because an offline queue must drain. Without the recovery store, an undeliverable Will is queued in memory and retried with a stable event ID; it cannot survive process death. Pending Wills can grow under sustained failure; monitor memory/journal growth. The independent retry timer does not require session expiry or heartbeat to be enabled.

This policy deliberately prioritizes reliable delivery over partial fan-out and may block an entire topic behind an offline recipient. It does not create unlimited capacity or provide per-recipient overflow isolation. Applications should use persistent publisher sessions and retry rejected server publications. If a separate application transaction finishes before the second capacity check, retries can repeat side effects for a legacy sink; the idempotent contract is required for persistent QoS 2. Early ACK, finite expiry and volatile modes remain explicit reliability limitations.

### Connection takeover and application side effects

Network publications now carry the actual connection identity through the
broker's preflight and final routing checkpoint. After a successful replacement
CONNECT, an old in-progress callback cannot commit new retained or subscriber
state. This applies to QoS 0/1 and both QoS 2 modes; durable QoS 2 additionally
retains its existing incoming-event reservation. The external callback itself
cannot be undone. An already committed application effect may therefore be
retried; transactional idempotency is still required for durable QoS 2.
Early acknowledgement is not a no-loss mode, and QoS 1 permits duplicate
application effects. No multi-instance locking/cluster support is implied.

## Opt-in durable startup policy and Will admission

For production deployments requiring persisted broker ownership, configure
`RequireDurableStorage=true`, `AckAfterSink=true`, `SessionExpirySec=0`, and
point both `SessionStore` and `RetainedStore` at the same `MqttPostgresStore`.
If a MessageSink is configured, it must implement `IMqttIdempotentMessageSink`
and advertise `SupportsIdempotentDelivery()`. The router checks every configured
child and rejects incomplete or cyclic routes in this mode. These declarations
cannot verify the application's database transactions. A plain or legacy sink
is still supported when RequireDurableStorage is false (default).

In this mode administrative Stop preserves journaled Wills for delivery after
restart instead of discarding them. An actual DISCONNECT cancels its own record.
This follows MQTT 3.1.2.5's shutdown deferral allowance. QoS 0 processing errors
also cause disconnection. SessionExpirySec=0 disables the optional finite TTL;
monitor database growth and explicitly provision storage. Bounded reliable
queues still apply backpressure; QoS 1 remains at least once and clean-session
state is not durable across disconnect. This mode is not a full conformance or
exactly-once guarantee.

The Will admission limit reserves one slot per active or pending Will; it equals
MaxConnections (10000 when MaxConnections=0). A slot is not released during a
failed delivery, and the same pending event cannot execute concurrently through
the retry timer and a worker. New Will-bearing CONNECT is refused with CONNACK 3
when the budget is full, even on takeover, leaving the prior session untouched.
Non-Will connections can still drain subscribed queues. Existing journal rows
are never deleted to satisfy a reduced budget. Volatile retries survive
Stop/Start of the same process only. Count bounds are not absolute memory/disk
bounds, and prolonged DB/sink failures require monitoring and recovery.
