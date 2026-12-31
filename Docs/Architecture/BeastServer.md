# Server on Boost.Beast (`imtbeast`)

Status: prototype. The servers of `imthttp` (`CTcpServerComp`, `CWebSocketServerComp`) stay the default and are not changed.

`imtbeast::CBeastServerComp` (package `ImtBeastPck`, component `BeastServer`) serves HTTP and WebSocket on one port. It takes the
place of both servers of `imthttp` and works with the same protocol engines, servlets and worker managers.

## Rules

- A connection belongs to one strand of the network. The other code knows only its `ConnectionId`, never a pointer to it.
- `CNetworkServer::Send()` can be called from any thread: it puts the message in the queue of the connection. A message for a
  client that is gone is dropped.
- A thread of the network never waits. Servlets, disks and other servers are waited for by thread pools: one for the requests
  (`HttpThreads`), one for the bodies of the responses (`BodyThreads`) and one for the WebSocket messages (`MessageThreads`).
- Each connection uses a fixed Qt worker for receiving requests and another for streaming responses. Both worker groups have event
  loops. A request body sink sees all writes and completion or cancellation on its receiving thread. A response source can use Qt
  timers or network signals to resume after `RR_WAIT`. It is created, read, aborted and destroyed on its body thread.
- The handler of an HTTP request is called in the thread of the component, as in `imthttp`, and must not wait there: a worker manager passes
  the request on. The first requests create the servlets with their components, in another thread that can block for ever together with
  the main thread. For the same reason the connections are accepted only after the application is created.
- A timeout before the HTTP handler starts cancels the queued dispatch. Once the handler starts, a timeout only drops the late reply.
  A synchronous servlet leaves ownership with the caller. An asynchronous servlet takes the request by returning an empty response.
  If it takes ownership earlier, it must emit `CHttpRequest::OwnershipTaken()` synchronously at that point, as the worker manager does.
- The messages of one WebSocket client are processed one at a time and in their order. The release of its subscriptions is the last step.
- The logins and logouts of the clients are notified by one thread in their order: a model joins changes that overlap to one, and the
  observers would miss a client. Only named clients produce `CF_CONNECTED` and `CF_DISCONNECTED` changes. A login has the ID
  `CS_CONNECTED` of `imthttp`, too: Agentino looks for it. An anonymous
  `connection_init` still receives its acknowledgement. A slow observer delays notifications while other clients continue.
- A client that has left is noticed also while its request is processed or its response has no data: the server reads from it after one
  second. If 64 KiB of pipelined data fills the buffer, the server waits at most `RequestInactivityTimeoutMs` more for progress
  (5 seconds when the inactivity timeout is disabled), then closes the connection. As in `imthttp`, a client that closes its side of the connection has left and gets no answer.
- A connection is closed in two steps, also after `KeepAliveTimeoutMs`: the server ends its sending first and closes the socket afterwards.
  The system can hold megabytes of a response for a slow client or a proxy, and they are lost if the socket is closed at once.
- The types of Boost stay in the library: `NetworkTypes.h` and the headers that include it are for its `.cpp` files only.
- Only `CBeastServerComp` is a component: it reads the attributes and gives the interfaces to `CConnectionManager`. The other classes never know a component.

## How to use it in a composition

The package `ImtHttpServerVoce` has two compositions with the server:

| Composition | Takes the place of |
|---|---|
| `BeastServerFramework` | `HttpServerFramework` and `WebSocketServerFramework` |
| `AuthorizableBeastServerFramework` | `AuthorizableServerFramework` |

**`AuthorizableServerFramework`** (ProLife, AuthServerSdk): change the `ComponentId` of the element to `AuthorizableBeastServerFramework`.
Both exported names (`HttpServerFramework` and `WebSocketServerFramework`) refer to one server. Its `IProtocolEngine` is the WebSocket
engine. Update references that require the HTTP engine to `HttpServerFramework/HttpProtocolEngine`.

**`HttpServerFramework` and `WebSocketServerFramework`** (Puma, Agentino):

1. Put one element `BeastServerFramework` in their place, with the attributes of both. Leave `WebServerConnectionInterface` out, and set
   `StartServerOnCreate` instead of `StartWebSocketServerOnCreate`. If the two values of an attribute differ, take the stricter one.
2. Let all references to the two elements refer to it, also in the exported components.
3. Remove the optional `SubscriberEngine` reference. Beast has no Qt socket for `UnRegisterSubscriber(QObject*)`. If your extension
   uses that callback, move cleanup to the subscription request's `IRequestEventHandler::OnRequestDestroyed` before switching.
4. A reference to the protocol engine of HTTP is `BeastServerFramework/HttpProtocolEngine`, the interface `imthttp::IProtocolEngine` of the
   composition is the engine of WebSocket.

In both cases add `ImtCore::imtbeast` to `target_link_libraries` of each program with the composition: the other libraries of ImtCore do
not depend on it.

The server starts with the application only if it is in its `ComponentsToInitialize`, as `HttpServerFramework` has to be.

**Rename the switch of the unencrypted connections.** `AllowUnencryptedHttpRemoteConnections` and
`AllowUnencryptedWebSocketRemoteConnections` of `AuthorizableServerFramework` are one attribute here, `AllowUnencryptedRemoteConnections`.
A value under an old name is not read and the default is `true`: a product that has set `false` would accept unencrypted connections from
the network again. Puma, ProLife and Agentino do not set them.

The settings stay as they are: the server listens on the HTTP port and also on the WebSocket port. For a product with one port set
`IsSinglePort` of its `ServerConnectionInterfaceParam` (exported by `ServerConnectionParams` and other compositions with it): the setting of
the WebSocket port disappears from the pages, one of an older settings file is ignored, and the clients get the HTTP port.

Both bindings must succeed before the server accepts connections. A failed port change keeps both old bindings when the
listen address stays the same. Switching between loopback and all interfaces requires closing the previous bindings first.

New attributes of the compositions are `WebSocketCompression`, `AllowedOrigins`, the limits `ConnectionsLimit`, `MaxMessageSize`
and `SendQueueLimit`, the threads `NetworkThreads`, `HttpThreads`, `BodyThreads` and `MessageThreads`, and the times
`KeepAliveTimeoutMs`, `RequestInactivityTimeoutMs` and `RequestProcessingTimeoutMs`. A limit or a number of threads below 1 and a negative
time are not taken: the default is used and the log has an error.

## Memory of one client

A client can send messages before it has signed in, so the server limits what they take:

- A message is not bigger than `MaxMessageSize` (16 MB).
- The server stops reading from a client whose messages take `MaxMessageSize` together (at least 1 MB), or when 64 of them wait. A query
  counts until it is answered: it waits for a worker, not in the session. Reading goes on when half of it is processed.
- A client is disconnected when more than `SendQueueLimit` (16 MB) waits for it behind the message that is being sent. One waiting message
  can be bigger. Publishers reserve space before scheduling a write on the strand. A burst schedules only one writer.
  An empty message counts as one byte.

`CBeastServerFrameworkTest` starts the real composition and compares the parts that are copies of the old compositions: a change of one
of them has to be made in both.

## Compression

**Off by default. Do not switch it on before Boost is updated:** `3rdParty/boost` has 1.75, and Beast has the correction of CVE-2018-25032
(damaged memory in deflate, caused by the data that are compressed) only since Boost 1.81. The answers have texts of the users in them.

With `WebSocketCompression` the messages to a client that offers `permessage-deflate` (RFC 7692), as the browsers do, are compressed.
`QWebSocket` does not offer it, its messages stay as they are.

- The window is 2 KB. On answers of Puma and ProLife from 1.5 to 20 KB 11-34 % of the size are left, nearly the same as with the biggest
  window, which takes 136 KB for each client instead of 16 KB.
- `MaxMessageSize` limits the unpacked message.
- Every message is compressed alone. A message that has a secret beside a text chosen by someone else can still tell the secret by its
  size (BREACH): do not send them together.
- A client with compression takes about 40 KB more memory (measured with 1000 clients: 54 KB instead of 16 KB after messages in both
  directions).
- Small messages are compressed, too: Beast of Boost 1.75 has no public switch for one message.
- A message for many clients is compressed for each of them, with the level 6. Measure a lower level before it is used with many clients.

## Differences from the servers of `imthttp`

| | `imthttp` | `imtbeast` |
|---|---|---|
| Ports | HTTP and WebSocket each have their own | both ports take both, or one port |
| Worker threads (`ThreadsLimit`) and request limits | counted for HTTP and for WebSocket apart | counted together |
| GraphQL queries over WebSocket | only with the attribute `HttpProtocolEngine` | always |
| Compression of WebSocket | no | can be switched on, see above |
| `IServer` of HTTP and of WebSocket | two servers | one: stopping it stops both |
| Threads | one for each connection | a fixed number for all |
| Client that does not read its data | the data stay in memory | disconnected at `SendQueueLimit` |
| Client that sends faster than it is served | the messages stay in memory | is not read until they are processed |
| Log of the WebSocket messages | the whole text | type, ID and size, without the text |
| Received WebSocket message | not limited | `MaxMessageSize`, close code 1009 |
| Sites that may open a WebSocket | all | `AllowedOrigins`, all if it is empty |
| Head of a request that is not finished in time | answered with 408 | the connection is closed |
| Thread of the login status notifications | that of the connection, or the main one | one for all of them |

## Open before it is used in a product

- Update Boost to 1.81 or later, then switch the compression on. A newer Beast can also leave the small messages uncompressed.
- The servlet checks a token synchronously: `MessageThreads` slow checks at the same time stop the messages of all clients, for example when
  all of them connect again. Raise the number, the solution is a servlet that does not wait.
- `SendQueueLimit` does not look at the progress of the client: one that reads slowly is disconnected like one that does not read.
- The number of the subscriptions of one client is not limited, as in `imthttp`.
- `CreateQueryDataMessage()` and the parsing of a WebSocket query are copies of private code of `imthttp`. Put them into common functions.
- Run Agentino with it, and everything on Linux and in the release build. The API suites of Puma and ProLife pass with it (Windows, debug build).
- `clientid` of `connection_init` is still trusted before the token is checked, as in `imthttp`.

## Build

`USE_BEAST` is on if the submodule `3rdParty/boost` is present. Set it to `OFF` to leave the library, the package and the tests out.
