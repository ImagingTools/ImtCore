# MQTT broker verification coverage (development)

The following source-level test inventory supplements `Docs/Mqtt/AgentCards.md` and `Docs/Mqtt/Design.md`. This is not a compliance certificate, not a record of executed tests, and not an independent review of every normative statement in the OASIS standard. The raw-wire tests use literal packets rather than the production codec for their expectations.

| Card / area | Test source and scenarios |
|---|---|
| A1/A2 | Codec known bytes, round trips, flags, malformed data; framer fragmentation, size/malformed handling, protocol levels |
| A3 | Topic match table subset, overlapping filters, removal, concurrent readers/writer, 100,000 subscriptions and 10,000 lookups (optional 1s gate) |
| A4 | Offline queues, inflight limit and ordering, full packet-ID space, QoS flows, duplicate incoming IDs, clearing and 4 concurrent producers |
| A5 | TCP echo across 4 workers/20 clients, busy port, connection limit, stop/restart, TLS echo and plaintext TLS handshake timeout. The embedded key is deliberately public test data only. |
| A6 | Retained replace/remove, limits, retain flag, $SYS separation, concurrent access |
| A7 | Router no-match/multiple match/first-only/failed result, invalid or missing entries, stable per-route delivery IDs |
| A8 | Correct/wrong/missing password, unknown/missing user, invalid/uppercase hashes |
| A9 | Own topics, client/user placeholders, wildcard injection, subscribe coverage, $SYS namespace |
| B1/B2 | Invalid CONNECT, protocol level refusal, empty ID rules, duplicate CONNECT, wrong-direction packets, keepalive, connect timeout, packet limit, QoS downgrade, QoS 2 duplicate and repeated PUBREL, subscribe/unsubscribe, retained, sink failure before/after ACK, clean reset, takeover Will |
| B3 | Simulated ACF composition with authentication, authorization, router and sink, start/connect/publish/stop |
| M5 | Snapshot v1/v2 restore and corruption, session restart, failed checkpoint, seeded previous-process Will with stable key and expiry, graceful shutdown, opt-in PostgreSQL rollback and reservation reuse |

## Remaining independent T1 and fault-injection work

The design covers MQTT 3.1.1 server rules (e.g. MQTT-3.1.0-1/2, MQTT-3.1.2-1/2/24, MQTT-3.1.3-6/8, MQTT-3.2.2-2/3/4/5, MQTT-3.3.1-5/6/9/10/11, MQTT-3.8.4-1/3/6, MQTT-3.10.4-5, MQTT-3.12.4-1, MQTT-3.14.4-3, MQTT-4.3.3-2, MQTT-4.4.0-1 and MQTT-4.8.0-1); the source tests cover representative paths, not all normative cases. Do not mark the entire T1 card done until a separate reviewer has mapped each server MUST/MUST NOT and run the complete suite. Gaps include exhaustive UTF-8/length/flag permutations, authorization negative paths at the socket, logging assertions (including password non-disclosure), all ordering and retransmission cases, slow-reader/backpressure scenarios, cross-thread takeover races, loss of a CONNACK after commit, abrupt process kill before/after each SQL commit and acknowledgement, PostgreSQL disconnect/ambiguous commit, and long-duration throughput/latency/connection exhaustion measurements. Use independent clients and actual process termination, not only graceful `Stop()` or injected records. Design deviations include finite session expiry and configured resource limits; document them rather than marking them as standard compliance.

The external application must implement the `IMqttIdempotentMessageSink` receipt/business-write transaction before end-to-end QoS 2 idempotency is asserted. Clustering and application-specific IotPlatform integration remain outside this generic ImtCore patch.

## Additional raw-wire regression cases

Reference: [OASIS MQTT Version 3.1.1](https://docs.oasis-open.org/mqtt/mqtt/v3.1.1/mqtt-v3.1.1.html), sections 1.5, 2, 3 and 4; Appendix B provides the numbered statement index. The following cross-reference is a development inventory, not an independent exhaustive audit. Test source exists; executable C++ test results are still required.

| Rule identifiers / section | Additional test evidence in source |
|---|---|
| 1.5.3, MQTT-4.7.3-1/2, MQTT-3.3.2-1/2 | `MalformedConnectedPacket`: NUL, surrogate, overlong UTF-8, empty/wildcard topics |
| MQTT-3.3.1-2/4, MQTT-3.6.1-1, MQTT-3.8.1-1, MQTT-3.8.3-3, MQTT-3-8.3-4 | `MalformedConnectedPacket`: invalid flags, QoS, empty/invalid subscriptions, zero IDs |
| MQTT-4.8.0-1 | 23 malformed connected-state packet rows, plus CONNECT and server-only cases |
| MQTT-3.2.2-4/5, section 3.2.2.3 | `ConnectReturnCodes`: accepted and four authenticator refusal mappings |
| MQTT-3.3.5-2, MQTT-3.8.4-5, MQTT-3.9.3-1 | `Authorization`: mixed permitted/denied filters, unauthorized PUBLISH and Will |
| MQTT-4.4.0-1, section 4.3.3 | `ReconnectOutgoingQos2`, `IncomingQos2Reconnect`: identifier reuse, DUP, repeated PUBREL/PUBCOMP |
| MQTT-3.3.5-1, MQTT-4.6.0-1/2/6, MQTT-4.7.2-1 | `OrderedOverlappingSubscriptions`: highest matching QoS, send/retry order and $SYS isolation |
| MQTT-4.8.0-2 | `TransientRetainedReadFailure`: failed storage read closes without SUBACK; broker refuses new connections until restart |
| Section 2.2.3 | `MultiByteRemainingLength`: independent 128-byte packet encoding/decoding |
| Configured transport limit (not a normative test) | `WriteBufferLimit`: deterministic rejection of a frame exceeding the output-buffer cap |
| M5 and sections 3.1.2, 4.1, 4.3.3, 4.4 | `Docs/Mqtt/CrashCheck`: real process termination and recovery driver with PostgreSQL; see its README for expected invariants |

Known deviations to resolve or explicitly accept before claiming full conformance: a configured finite session expiry, bounded reliable queues (see the backpressure policy below), disabled retained storage, and early-ACK configuration can conflict with the durable-state/ownership obligations of sections 3.1.2.4, 3.3.1, 4.1, 4.3 and 4.5. MQTT-over-WebSocket is not implemented (TCP/TLS only); conditional WebSocket-specific requirements do not apply to the offered transports. The new tests do not establish exhaustive coverage or independence from the implementation. Logging assertions, full normative inventory, race/load execution, actual PostgreSQL disconnect/failover execution and application-specific IotPlatform integration remain open.


## Reliable queue backpressure and additional verification

- `ReliableQueueBackpressure` (QoS 1 and QoS 2 data rows): a full offline subscriber prevents acknowledgment of an inbound reliable publication, does not call the sink when overload is already known, does not change retained state or partially deliver to another subscriber, and allows successful retransmission when the offline subscriber drains. Also checks the public server publish return value and repeated PUBREC handling.
- `RetainedReplayBackpressure`: a subscription whose retained replay cannot fit is refused with SUBACK 0x80; a narrower filter from the same packet succeeds. No silent loss of retained replay and no accidental wildcard grant.
- `RecoverWillWithFullQueue`: a pending durable Will blocked by a restored offline queue remains journaled, broker startup is allowed so the subscriber can reconnect, and the independent Will retry timer delivers it and removes the journal record.
- `network_fault_check.py`: an opt-in real TCP interruption between the application commit and broker checkpoint, with TLS verification left on; validates no acknowledgment, fail-closed admission and idempotent retry after restoring connectivity.
- `load_check.py`: concurrent durable QoS 2 publish/receive handshakes, payload/order checks, database row invariants and measured throughput/p50/p95/p99. The Python helper tests exercise the proxy and metric calculations; they do not execute the C++ broker.

The queue policy is bounded all-recipient admission, not an unbounded durable spool. In `AckAfterSink=true` mode a publication with any full effective QoS 1/2 queue is refused without PUBACK/PUBREC (connection is closed); QoS 0 may still be dropped. Server publishers must inspect false and retry. A subscriber that never drains can prevent reliable publication to its topic until its session expires or is reset. A full queue is checked twice, before and after the application callback: an application transaction that already committed may be retried if another publisher fills the queue during that callback. Persistent inbound QoS 2 needs the documented idempotent sink for this race. Early-ACK mode cannot provide this no-loss property. This is a conservative resource-exhaustion policy, not proof of exhaustive MQTT conformance or a fairness guarantee.

## Numbered-rule inventory and connection ownership fencing

`NormativeMatrix.tsv` maps the numbered Appendix B index of the [OASIS MQTT
3.1.1 standard, 29 October 2014](https://docs.oasis-open.org/mqtt/mqtt/v3.1.1/os/mqtt-v3.1.1-os.html)
to our test source and explicit open items. Chapter 7.1.1, rather than the
non-normative appendix, determines server conformance. The matrix contains
only rule identifiers and project-specific evidence; consult the standard for
its wording. `test-source` means at least one named test is present, **not**
that the rule has passed or that all its subconditions were verified. `partial`
means additional cases are needed, `gap` means no targeted case was found,
`deviation` records a known behavior/configuration conflict, `client-only`
and `conditional-na` exclude requirements outside this server/transport scope.
This is a developer audit of existing tests, not the independent T1 review.

New socket-level cases: `TakeoverDuringSink` (five QoS/ACK rows),
`KeepAliveDeadline`, `TopicByteIdentity`, `RetainAndResubscribe`,
`UnsubscribeWithInflight`, `Qos1IdentifierReuse`, `RejectedConnectPipeline`.
Connection-scoped publishing checks the registry both before the application
callback and at the routing commit, including QoS0, QoS1 and early-ACK QoS2.
The old worker cannot mutate the subscriber queues/retained store after a
replacement CONNECT. The callback itself can already have committed an
external effect; only a transactional application sink can deduplicate retry.
The early-ACK setting can acknowledge an ultimately rejected publication by
design and is not recommended for reliable operation. Keep-alive/connect and
TLS handshake timers use precise deadlines. TLS write-buffer accounting also
includes bytes already encrypted but not written to the peer. Neither change
establishes a hard per-socket memory cap including TLS library allocations.

The matrix lists 141 numbered entries: 84 with named test evidence, 29
partial, 11 known deviations/conditional behavior gaps, 11 client-only and
6 conditional-not-applicable. These numbers count source classifications,
not execution results. Additional data rows exercise 15 invalid CONNECT
flag combinations and 120 invalid connected-state reserved-flag combinations;
`ClientIdBoundaries` and `GracefulWillDiscard` cover the ID limits and explicit
DISCONNECT/no-Will paths. Remaining deviations need an owner decision about
strict conformance versus resource/early-ACK/administrative-shutdown policy.

## Additional CONNECT, UTF-8 and Will retry cases

- `ConnectFlagMatrix`: all 256 flag combinations, with a matching payload; valid combinations must receive CONNACK 0, invalid combinations must close without CONNACK. Binary Will/password fields include NUL and FF intentionally.
- `ConnectFieldTruncation`: independently reframe each truncated suffix of a CONNECT carrying Will, username and password.
- `InvalidUtf8Fields`: nine invalid encodings across Client ID, Will topic, username, PUBLISH topic, SUBSCRIBE and UNSUBSCRIBE filters (54 rows).
- `MaximumTopicLength`: 65,535-byte filter, publish, unsubscribe over TCP.
- `VolatileWillRetry`: network loss and Client ID takeover with a full offline queue, no session store and expiry disabled; reconnect and drain, then check one Will delivery.

The retry timer is separate from the heartbeat/expiry timer. Volatile Wills have stable in-process IDs and retry every second; journal deletion is requested only for recovery-capable stores. This does not change the administrative Stop suppression policy or make volatile state durable. Legacy sink side effects may repeat; the later Will-admission policy below bounds new reservations. C++ execution is still required.

## Bounded Will admission and opt-in durable policy

`WillAdmissionLimit` and `WillRetrySurvivesRestart` exercise a full reservation
budget, failed takeover without disconnecting the existing client, cancellation
on DISCONNECT, non-Will admission while saturated, recovery after the sink is
healthy, and retention across Stop/Start of the same process. One slot covers
each active Will or pending Will, including an in-progress callback. The broker
refuses new Will-bearing CONNECT with CONNACK 3 before mutating an existing
session. The budget is MaxConnections, or 10000 if the network connection cap
is disabled. Previously persisted records exceeding the budget are not evicted;
new Will-bearing CONNECT is refused until the backlog falls below the budget.
This bounds newly admitted records, not total process RSS or a pre-existing
oversized database. No hard byte budget or disk spool is added.

`RequireDurableStorage=true` (C++ `isDurableStorageRequired`) rejects startup
unless AckAfterSink is enabled, SessionExpirySec is zero, both storage interfaces
are the same atomic/recovery/durable-incoming-capable object, and an external
sink, if configured, declares idempotent capability. A router must have valid
routes and capable children; cyclic capability checks fail. This is capability
validation, not proof that the external sink implements a correct transaction.
Compatibility defaults remain unchanged. In durable mode administrative shutdown
preserves active Will journal records and publishes them after restart, as
permitted by MQTT 3.1.2.5. An explicit DISCONNECT still cancels the Will. QoS0
processing errors close the connection in durable mode. `DurableStartupPolicy`,
`RouterDurabilityCapability`, `DurableShutdownDefersWill` and
`DurableQos0TransientFailure` use simulated components and do not test a real DB.

`MixedQosReconnectOrder` and `ConcurrentRetainedResubscribe` add mixed
in-flight retransmission and simultaneous subscription/publication cases.
The unknown authenticator-result row in `ConnectReturnCodes` verifies refusal
code 3. The matrix continues to report compatibility-mode deviations rather
than claim full compliance, and C++ execution remains required.

The new `pg_restart_check.py` stops an explicitly identified local disposable
PostgreSQL process after the application commit, checks fail-closed behavior,
restarts the same cluster, and verifies idempotent retry. Driver guard/restart
unit tests use fixtures/mocks; the database scenario is still unexecuted.
`paho_interop_check.py` adds an independent Paho 2.x client scenario; it too
requires a real compiled broker and isolated PostgreSQL.
