# MQTT broker: design and contracts

Status: wave 0 (contracts) done on 2026-11-24. The headers of `Include/imtmqtt` are frozen; the classes are
implemented by the cards of [AgentCards.md](AgentCards.md).

## 1. Decisions

| Id | Decision | Why |
|---|---|---|
| M1 | Own broker on Qt Network, no third-party MQTT code (no Mosquitto, no Qt MQTT). | Commercial product; Qt MQTT is GPLv3 or commercial only; no foreign broker to support. |
| M2 | MQTT 3.1.1 first; MQTT 5.0 later as a second codec (`CMqttPacketCodec50`). | 3.1.1 is what the modems and gateways speak; the packet classes do not depend on the level. |
| M3 | Generic broker in ImtCore (`imtmqtt`), device integration in IotPlatform (`iotmqtt`). | The broker knows nothing of meters; other products can use it. |
| M4 | A PUBLISH of QoS 1/2 is acknowledged after the message sink took it (`AckAfterSink`, default on). | A lost reading is worse than a few milliseconds of latency. |
| M5 | Sessions with clean session 0 and the retained messages are kept on disk, in tables of the PostgreSQL of the server (schema `mqtt`), so they survive a restart; a stored session expires after `SessionExpirySec`. The device data on its way to the database is not kept by the broker: it is acknowledged after it is written. | Decision of the owner on 2026-11-24. Persistence is an implementation choice allowed by MQTT 3.1.1 (section 4.1), not a protocol extension. |
| M6 | The port is an attribute of `CMqttBrokerComp`. | `imtcom::IServerConnectionInterface` has no MQTT protocol type; adding `PT_MQTT` there is an open question. |
| M7 | The device data goes through `iotrest::IDevicePackageProcessor`, implemented by `CDevicePackageServletCompBase`. | The existing protocol servlets (GoldCard, Saiman, ...) serve MQTT without copying their pipeline. |

## 2. Classes

Layers, each one uses only the layers below it.

| Layer | Class | State after wave 0 | Card |
|---|---|---|---|
| Data | `CMqttMessage`, `CMqttClientInfo`, `CMqttBrokerConfig` | implemented | — |
| Packets | `CMqttPacket`, `CMqttConnectPacket`, `CMqttConnackPacket`, `CMqttPublishPacket`, `CMqttAckPacket`, `CMqttSubscribePacket`, `CMqttSubackPacket`, `CMqttUnsubscribePacket` | implemented, tested | — |
| Wire | `CMqttWireTools` | implemented, tested | — |
| Codec | `IMqttPacketCodec`, `CMqttPacketCodec311` | header | A1 |
| Framing | `CMqttStreamFramer` | header | A2 |
| Topics | `CMqttTopicFilter` | implemented, tested | — |
| Topics | `CMqttSubscriptionTree` | header | A3 |
| Sessions | `CMqttSession` | header | A4 |
| Transport | `CMqttListener`, `CMqttWorkerThread`, `IMqttConnectionFactory` | header | A5 |
| Extension points | `IMqttAuthenticator`, `IMqttAuthorizer`, `IMqttMessageSink`, `IMqttPublisher`, `IMqttRetainedStore`, `IMqttBrokerStatus` | interfaces | — |
| Components | `CMqttMemoryRetainedStoreComp` | header | A6 |
| Components | `CMqttTopicRouterComp` | header | A7 |
| Components | `CMqttStaticAuthenticatorComp` | header | A8 |
| Components | `CMqttTopicPatternAuthorizerComp` | header | A9 |
| Core | `CMqttConnection` | header | B1 (wave 2) |
| Core | `CMqttBroker` | header | B2 (wave 2) |
| Core | `CMqttBrokerComp`, package `ImtMqttPck` | header | B3 (wave 2) |
| IotPlatform | `iotrest::IDevicePackageProcessor` | interface | I1 |
| IotPlatform | `iotmqtt::CMqttDevicePackageSinkComp` | header | I2 |

## 3. Threads

- `CMqttBrokerComp` and `CMqttBroker` live in the thread of the component (the main thread). The broker owns the
  listener and a timer of the session expiry.
- `CMqttListener` accepts in the same thread and hands the descriptor to the `CMqttWorkerThread` with the fewest sockets.
- A worker thread creates the socket, makes the TLS handshake and calls `IMqttConnectionFactory::CreateConnection()`
  (the broker) in its own thread. The `CMqttConnection` lives there and owns the socket.
- The broker keeps a registry `clientId -> {session, connection}` under one mutex.
  `CMqttSubscriptionTree` has its own read-write lock, `CMqttSession` its own mutex. Lock order: registry, then session;
  the tree is never locked while the registry lock waits for it (take the subscribers, release the tree, then lock the registry).
- A message for a client of another thread: the broker puts it into the session and calls
  `QMetaObject::invokeMethod(connection, "FlushOutgoing", Qt::QueuedConnection)` while it holds the registry lock.
  A connection removes itself from the registry (`DisconnectClient`) under the same lock before `deleteLater()`, so a
  queued call never reaches a destroyed connection.
- The message sink, the authenticator and the authorizer are called in the worker thread of the client. They must be
  thread-safe. A slow sink holds up only the clients of that worker thread.

## 4. Connection (`CMqttConnection`)

States: `S_AWAIT_CONNECT` → `S_CONNECTED` → `S_CLOSED`. "Close" means: stop reading, `DisconnectClient` if the
connection was registered, close the socket after the pending bytes are written, `deleteLater()`.

| State | Event | Action |
|---|---|---|
| any | socket closed by the peer or error | close, not graceful (`CR_NETWORK_ERROR`) |
| any | framer `FS_TOO_LARGE` or `FS_MALFORMED`, codec returns null | close, not graceful (`CR_PROTOCOL_ERROR`) [MQTT-4.8.0-1] |
| any | unsent bytes of the socket > `maxWriteBufferSize` | close, not graceful (`CR_SLOW_CLIENT`) |
| AWAIT_CONNECT | `connectTimeoutMs` passed since the socket was created | close (`CR_CONNECT_TIMEOUT`) |
| AWAIT_CONNECT | first frame is not CONNECT | close without answer [MQTT-3.1.0-1] |
| AWAIT_CONNECT | CONNECT, protocol name not "MQTT" | close without answer [MQTT-3.1.2-1] |
| AWAIT_CONNECT | CONNECT, protocol level without codec (`GetCodec()` null) | CONNACK return code 1, close [MQTT-3.1.2-2] |
| AWAIT_CONNECT | CONNECT valid | `ConnectClient()`. Return code ≠ 0: CONNACK with the code and session present 0, close [MQTT-3.2.2-4, 3.2.2-5]. Accepted: CONNACK 0 with session present, start the keep alive, then resend: `GetMessagesToResend()` (DUP 1) and PUBREL of `GetPacketIdsToRelease()`, then `FlushOutgoing()` [MQTT-4.4.0-1] |
| CONNECTED | CONNECT | close, not graceful [MQTT-3.1.0-2] |
| CONNECTED | CONNACK, SUBACK, UNSUBACK, PINGRESP from the client | close, not graceful (`CR_PROTOCOL_ERROR`) |
| CONNECTED | no packet for 1.5 × keep alive (keep alive > 0) | close, not graceful (`CR_KEEP_ALIVE_TIMEOUT`) [MQTT-3.1.2-24] |
| CONNECTED | PUBLISH, `CanPublish()` false | close, not graceful (`CR_PUBLISH_NOT_AUTHORIZED`) |
| CONNECTED | PUBLISH QoS 0 | `ProcessClientMessage()`; `SR_FAILED` is logged only |
| CONNECTED | PUBLISH QoS 1 | ack after sink: `ProcessClientMessage()`, `SR_FAILED` → close (`CR_SINK_FAILED`) without PUBACK, else PUBACK. Ack before sink: PUBACK, then `ProcessClientMessage()` |
| CONNECTED | PUBLISH QoS 2, `RegisterIncomingQos2()` true | as QoS 1 with PUBREC instead of PUBACK. On `SR_FAILED`: `ReleaseIncomingQos2()` before the close, so the repeated PUBLISH is delivered |
| CONNECTED | PUBLISH QoS 2, `RegisterIncomingQos2()` false | PUBREC only, the message is not delivered again |
| CONNECTED | PUBREL | `ReleaseIncomingQos2()`, PUBCOMP in any case [MQTT-4.3.3-2] |
| CONNECTED | PUBACK | `AcknowledgePuback()`; unknown id is logged and ignored; `FlushOutgoing()` |
| CONNECTED | PUBREC | `AcknowledgePubrec()` true → PUBREL; unknown id is logged and ignored |
| CONNECTED | PUBCOMP | `AcknowledgePubcomp()`; `FlushOutgoing()` |
| CONNECTED | SUBSCRIBE | `SubscribeClient()`, SUBACK with the codes, then `FlushOutgoing()` (retained messages) [MQTT-3.8.4-1] |
| CONNECTED | UNSUBSCRIBE | `UnsubscribeClient()`, UNSUBACK in any case [MQTT-3.10.4-5] |
| CONNECTED | PINGREQ | PINGRESP [MQTT-3.12.4-1] |
| CONNECTED | DISCONNECT | close, graceful: the will is dropped [MQTT-3.14.4-3] |
| any | `Close(reason)` from the broker | close, not graceful, with the reason |
| CONNECTED | `FlushOutgoing()` | `TakeMessagesToSend()`, encode PUBLISH packets, write |

Every PUBLISH that the connection receives or sends counts as activity for the keep alive only when it is received.
The log line of a closed connection has the client id, the peer address, the reason; never the password or the payload.

## 5. Broker rules (`CMqttBroker`)

### Connecting (`ConnectClient`)
1. Empty client id: with clean session 0 → return code 2 [MQTT-3.1.3-8]; with clean session 1 the broker assigns a
   unique id `auto-<uuid>` and sets it in `clientInfo` [MQTT-3.1.3-6].
2. Client id longer than `maxClientIdLength` → return code 2.
3. No user name and `isAnonymousAllowed` false → return code 5.
4. Authenticator: `AR_BAD_CREDENTIALS` → 4, `AR_NOT_AUTHORIZED` → 5, `AR_IDENTIFIER_REJECTED` → 2, `AR_SERVER_UNAVAILABLE` → 3.
5. Another connection has the client id: the broker publishes the will of the old session (if any, as in "Disconnecting"),
   clears it and closes the old connection with `Close(CR_TAKEN_OVER)` [MQTT-3.1.4-2]. The registry now points to the new
   connection; the later `DisconnectClient` of the old one finds another connection there and only logs.
6. Session: clean session 1 → drop the old session and its subscriptions, create a new one [MQTT-3.1.2-6].
   Clean session 0 → resume the stored session of clean session 0 (session present 1), else create one (session present 0)
   [MQTT-3.1.2-4, 3.2.2-2, 3.2.2-3].
7. Keep the will of the packet in the session, set the session online, register the connection, return code 0.

### Publishing by a client (`ProcessClientMessage`)
1. Message sink; `SR_FAILED` → return, the message is neither retained nor routed.
2. Retain flag and a retained store: `SetRetainedMessage()`; an empty payload removes the retained message
   [MQTT-3.3.1-5, 3.3.1-10, 3.3.1-11].
3. Route: subscribers from the tree; for each one with a session: QoS = min(message, subscription) [MQTT-3.8.4-6],
   retain flag 0 [MQTT-3.3.1-9], `EnqueueMessage()`, and `FlushOutgoing()` if online. The publisher gets its own messages
   if it is subscribed (MQTT 3.1.1 has no "no local"). A dropped message is logged with the client id.

### Publishing by the server (`PublishMessage`)
Invalid topic name or QoS not 0..2 → false. Otherwise steps 2 and 3 above, without the sink.

### Subscribing (`SubscribeClient`)
For each filter in order: authorizer false → 0x80; else `Subscribe()` in the tree, `SetSubscription()` in the session,
granted QoS = requested QoS. Then the retained messages of each granted filter go into the session with retain flag 1 and
QoS = min(retained, granted) [MQTT-3.3.1-6]; a repeated subscription sends them again [MQTT-3.8.4-3].

### Disconnecting (`DisconnectClient`)
If the registry has another connection for the client id: log and return. Otherwise: not graceful and a will → publish
the will as a client message (`ProcessClientMessage`, so the application sees it) [MQTT-3.1.2-8]; clear the will;
clean session → remove the subscriptions from the tree and drop the session [MQTT-3.1.2-6]; else `SetOnline(false)`;
remove the connection from the registry. During `Stop()` the wills are not published.

### Expiry
Every 60 s the broker drops the offline sessions whose `GetOfflineSinceMs()` is older than `sessionExpirySec`, with
their subscriptions.

## 6. Limits and security
- Packet size, connections, in-flight and queued messages, write buffer, client id length, connect timeout:
  `CMqttBrokerConfig`, all attributes of `CMqttBrokerComp`.
- TLS through `imtcom::ISslConfigurationManager`, as `imtrest::CTcpServerComp`.
- Passwords are never logged or stored; `CMqttStaticAuthenticatorComp` keeps SHA-256 only.
- `CMqttTopicPatternAuthorizerComp` refuses to insert client values with `/`, `+` or `#` into patterns.

## 7. Rules for the implementers (all cards)
- The public and protected parts of the headers are frozen. The private part (`struct Data`, `struct Node`, private
  members and methods) may change. A needed change of the public part is reported, not made.
- Style: `IotPlatform/AGENTS.md` section 3 and the ImtCore files around: tabs, CRLF, two empty lines between functions,
  `// reimplemented (...)` comments, include groups, `QStringLiteral`/`QByteArrayLiteral`, no anonymous namespaces,
  no one-line forwarding methods. Each new file starts with the SPDX line of ImtCore.
- Tests: `Include/imtmqtt/Test/C<Class>Test.h/.cpp`, Qt Test with data-driven cases where it fits; the test `.cpp` ends with
  `I_ADD_TEST(C<Class>Test);` — `main.cpp` is not changed.
- Build check without the ImtCore build tree: the standalone project of wave 0 (`Docs/Mqtt/WaveCheck`) compiles all of
  `Include/imtmqtt` at `/W4` and runs `imtmqttTest`; the exit code is the number of failures.
- Done = the class compiles without warnings at `/W4`, all tests of the card pass, the report lists what was run.

## 8. Open questions
- Persistent store (M5): an interface `IMqttSessionStore` (load the stored sessions at start, save the changes of a session: subscriptions, queued and in-flight messages, incoming QoS 2 ids; remove an expired session) must be added to the frozen contracts before wave 2, as `CMqttBroker` calls it. Implementations: `CMqttMemorySessionStoreComp` (tests) and a database store; the retained messages get a database implementation of `IMqttRetainedStore`. In version 1 or as the first step after it: to be decided by the owner.
- Q3 (owner): how the devices authenticate — a login and password per device (where are they stored), client
  certificates, or the device number only behind a VPN. Blocks card I3 (`CMqttDeviceAuthenticatorComp`).
- Add `PT_MQTT` to `imtcom::IServerConnectionInterface`, so the MQTT port is configured like the HTTP port?
- Topic scheme `devices/<number>/up` and `devices/<number>/down` — confirm or give another.

