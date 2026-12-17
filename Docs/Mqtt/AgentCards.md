# MQTT broker: task cards

One card is one task for one implementer. Read [Design.md](Design.md) first, sections 3 to 7 apply to every card.
The cards of the IotPlatform part are in `IotPlatform/Documentation/Mqtt/AgentCards.md`.

Common to all cards:
- Work in your own worktree of ImtCore on a branch from `feature/mqtt-broker`; touch only the files of your card.
- The header of your class is frozen (public and protected parts). Need a change? Stop and report it with the reason.
- Build and test: `Docs/Mqtt/WaveCheck/Build.bat` with your own `MQTT_CHECK_BUILD_DIR`; done = no warnings at `/W4`,
  `imtmqttTest failures: 0`.
- Report: files changed, test cases added, the output of the check, anything the contract did not settle.

## Wave 1 (parallel)

### A1. `CMqttPacketCodec311`
Files: `CMqttPacketCodec311.cpp`, `Test/CMqttPacketCodec311Test.h/.cpp`.
Uses: packet classes, `CMqttWireTools`, `CMqttTopicFilter`. Contract: `IMqttPacketCodec.h`, `CMqttPacketCodec311.h`.
Tests (each data-driven where it fits):
- round trip of every packet type: encode, decode, compare all fields; CONNECT with every combination of will, user name, password;
- known bytes from the standard: CONNECT of a minimal client, CONNACK `20 02 00 00`, PINGREQ `c0 00`, PINGRESP `d0 00`, DISCONNECT `e0 00`;
- PUBLISH: QoS 0 has no packet id; empty payload; payload of 1 MB; DUP and RETAIN bits; QoS 3 → null;
  DUP 1 with QoS 0 → null; topic with `+` or `#` → null; packet id 0 for QoS 1 → null;
- reserved flags: PUBREL, SUBSCRIBE, UNSUBSCRIBE with flags other than `0010` → null; other packets with flags ≠ 0 → null;
- CONNECT: protocol name "MQIsdp" → null with error; reserved flag 1 → null; will QoS 3 → null; will retain without will → null;
  password without user name → null; invalid UTF-8 in client id → null; level 5 is decoded far enough to read the level (see header);
- SUBSCRIBE without filters → null; requested QoS 3 or upper bits set → null; invalid filter `a/#/b` → null;
- UNSUBSCRIBE without filters → null;
- remaining length larger or smaller than the content → null;
- encode: string longer than 65535 → empty; SUBACK codes 0, 1, 2, 0x80.

### A2. `CMqttStreamFramer`
Files: `CMqttStreamFramer.cpp`, `Test/CMqttStreamFramerTest.h/.cpp`. Uses: `CMqttWireTools`.
Tests:
- one packet in one piece; several packets in one piece; one packet byte by byte; random cuts of a stream of 100 packets
  (fixed seed), the frames equal the packets;
- remaining length of 4 bytes; packet of exactly `maxPacketSize` → frame; one byte more → `FS_TOO_LARGE` as soon as the
  length is read, before the payload comes;
- 5-byte remaining length → `FS_MALFORMED`; the buffer is not changed after an error;
- `Reset()`, `GetBufferedSize()`;
- `GetConnectProtocolLevel()`: level 4, level 5, level 3 with name "MQIsdp", not a CONNECT → -1, truncated → -1.

### A3. `CMqttSubscriptionTree`
Files: `CMqttSubscriptionTree.cpp`, `Test/CMqttSubscriptionTreeTest.h/.cpp`. Uses: Qt Core only.
Tests:
- the whole table of `CMqttTopicFilterTest::IsMatchTest_data` through the tree (one client per row);
- several clients and filters; a client with two matching filters gets the larger QoS;
- `Subscribe` again changes the QoS and returns false; `Unsubscribe` of an unknown filter returns false;
- `RemoveClient` removes all its filters and leaves no empty nodes behind (check through `GetSubscriptionCount` and a
  second subscription to the same path);
- `$SYS/...` names are not matched by `#` and `+/...`;
- 100 000 subscriptions of 10 000 clients: `Match` of 10 000 names is under 1 s in Debug (report the time);
- concurrency: 8 threads calling `Match` while 1 thread subscribes and unsubscribes for 1 s, no crash, consistent results.

### A4. `CMqttSession`
Files: `CMqttSession.cpp`, `Test/CMqttSessionTest.h/.cpp`. Uses: `CMqttMessage`.
Tests:
- offline: QoS 0 → `ER_DROPPED_OFFLINE`, QoS 1 and 2 queued; `TakeMessagesToSend` returns nothing while offline;
- queue limit → `ER_DROPPED_QUEUE_FULL`;
- in-flight limit: with limit 2, five QoS 1 messages → 2 taken, 3 wait; after one PUBACK the next one is taken;
- order: QoS 0 behind a waiting QoS 1 waits too;
- packet ids: never 0, never one in use, wrap around after 65535; full id space → messages wait;
- QoS 1 flow; QoS 2 flow PUBREC → PUBCOMP; repeated PUBREC → true; PUBCOMP before PUBREC → false; unknown ids → false;
- resend: `GetMessagesToResend` has DUP and the original ids in sending order; `GetPacketIdsToRelease`;
- incoming QoS 2: register, repeat, release, release unknown;
- `ClearMessages` keeps subscriptions and will; `SetOnline(false)` sets `GetOfflineSinceMs`;
- concurrency: 4 threads enqueue while 1 thread takes and acknowledges, every message is taken exactly once.

### A5. `CMqttListener` and `CMqttWorkerThread`
Files: `CMqttListener.cpp`, `CMqttWorkerThread.cpp`, `Test/CMqttListenerTest.h/.cpp`.
Uses: Qt Network, `IMqttConnectionFactory`. The tests use a test factory `CSimConnectionFactory` in the test folder that
echoes the bytes of each socket and records the thread of each connection.
Tests:
- start on port 0 (free port), connect 20 clients, each gets its echo; the connections spread over 4 threads (max − min ≤ 1);
- `maxConnections` 5: the 6th client is closed at once; after one closes, a new one is accepted; `GetConnectionCount`;
- TLS with the test certificate of `imtrest/Test/SslTestCertificates.h` (copy the needed data): handshake and echo;
  a plain client on a TLS listener is closed after the handshake time;
- `Stop()` closes all clients and ends the threads; `Start()` again works; start on a busy port → false.

### A6. `CMqttMemoryRetainedStoreComp`
Files: `CMqttMemoryRetainedStoreComp.cpp`, `Test/CMqttMemoryRetainedStoreTest.h/.cpp`.
Tests: set, replace, remove by empty payload; matching by the filter table; limit: new topic refused, existing replaced;
retain flag set in the result; concurrency of reads and writes. The component is created in the test with
`icomp::TSimComponentWrap` (see how other ImtCore component tests do it) with the attribute `MaxMessages`.

### A7. `CMqttTopicRouterComp`
Files: `CMqttTopicRouterComp.cpp`, `Test/CMqttTopicRouterTest.h/.cpp`. Test sinks `CSimMessageSink` return a set result and count calls.
Tests: no match → `SR_IGNORED`; one match; several matches with and without `FirstMatchOnly`; result rules of the header
(failed wins, then accepted); invalid filter and filter without sink are logged and skipped.

### A8. `CMqttStaticAuthenticatorComp`
Files: `CMqttStaticAuthenticatorComp.cpp`, `Test/CMqttStaticAuthenticatorTest.h/.cpp`.
Tests: right password; wrong password; no password; unknown user; no user name; hash in upper case; a malformed hash
(not 64 hex digits) is logged and the user is not accepted; the password never appears in the log (check the test log consumer).

### A9. `CMqttTopicPatternAuthorizerComp`
Files: `CMqttTopicPatternAuthorizerComp.cpp`, `Test/CMqttTopicPatternAuthorizerTest.h/.cpp`.
Tests: publish to own topic yes, to another device no; `{clientId}` and `{userName}`; client without user name;
user name with `/`, `+`, `#` → pattern not used; subscribe coverage: equal filter, filter below `.../#`, `+` in the pattern,
filter with `#` where the pattern has a plain level → no; no patterns → nothing allowed.

## Wave 2 (after wave 1 is merged)

### B1. `CMqttConnection`
Files: `CMqttConnection.cpp`, `Test/CMqttConnectionTest.h/.cpp`. Contract: Design.md section 4, every row is one test at least.
The tests run a real `CMqttBroker` on port 0 with test sinks and a raw `QTcpSocket` client that sends bytes made by
`CMqttPacketCodec311` and decodes the answers.

### B2. `CMqttBroker`
Files: `CMqttBroker.cpp`, `Test/CMqttBrokerTest.h/.cpp`. Contract: Design.md sections 3 and 5, every numbered rule is one
test at least: take-over with will, clean and stored sessions, resend after reconnection, retained on subscribe,
QoS downgrade, own messages, sink failure with and without `AckAfterSink`, expiry, `Stop()` without wills.
B1 and B2 are one implementer, or two working on one branch in turns: they call each other.

### B3. `CMqttBrokerComp` and `ImtMqttPck`
Files: `CMqttBrokerComp.cpp`, `Impl/ImtMqttPck/` (package with the components of imtmqtt, like `ImtComPck`),
`Build/CMake/CMakeLists.txt` (package entry). Tests: a composition with the broker, the static authenticator, the pattern
authorizer, the router and a test sink; start, connect, publish, stop.

### T1. Conformance tests
Files: `Include/imtmqtt/Test/CMqttConformanceTest.h/.cpp`. Written from the text of MQTT 3.1.1 by an implementer who has
not seen the broker code: one test per normative statement `[MQTT-x.y.z-n]` that a server must meet, through a raw
socket client. Statements that the design deliberately does not meet are listed in the report, not skipped silently.

