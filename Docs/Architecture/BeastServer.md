# Server on Boost.Beast (`imtbeast`)

Status: prototype. The servers of `imthttp` (`CTcpServerComp`, `CWebSocketServerComp`) stay the default and are not changed.

`imtbeast::CBeastServerComp` (package `ImtBeastPck`, component `BeastServer`) serves HTTP and WebSocket on one port. It takes the
place of both servers of `imthttp` and works with the same protocol engines, servlets and worker managers.

## Rules

- A connection belongs to one strand of the network. The other code knows only its `ConnectionId`, never a pointer to it.
- `CNetworkServer::Send()` can be called from any thread: it puts the message in the queue of the connection. A message for a
  client that is gone is dropped.
- A thread of the network never waits. Servlets, disks and other servers are waited for by two thread pools.
- The handler of an HTTP request is called in the thread of the component, as in `imthttp`, and must not wait there: a worker manager passes
  the request on. The first requests create the servlets with their components, in another thread that can block for ever together with
  the main thread. For the same reason the connections are accepted only after the application is created.
- The messages of one WebSocket client are processed one at a time and in their order. The release of its subscriptions is the last step.
- The types of Boost stay in the library: `NetworkTypes.h` and the headers that include it are for its `.cpp` files only.
- Only `CBeastServerComp` is a component: it reads the attributes and gives the interfaces to `CConnectionManager`. The other classes never know a component.

## How to use it in a composition

The package `ImtHttpServerVoce` has two compositions with the server:

| Composition | Takes the place of |
|---|---|
| `BeastServerFramework` | `HttpServerFramework` and `WebSocketServerFramework` |
| `AuthorizableBeastServerFramework` | `AuthorizableServerFramework` |

**`AuthorizableServerFramework`** (ProLife, AuthServerSdk): change the `ComponentId` of the element to `AuthorizableBeastServerFramework`.
Its components are exported under the same names, `HttpServerFramework` and `WebSocketServerFramework` are the same server.

**`HttpServerFramework` and `WebSocketServerFramework`** (Puma, Agentino):

1. Put one element `BeastServerFramework` in their place, with the attributes of both. Leave `WebServerConnectionInterface` out, and set
   `StartServerOnCreate` instead of `StartWebSocketServerOnCreate`.
2. Let all references to the two elements refer to it, also in the exported components.
3. A reference to the protocol engine of HTTP is `BeastServerFramework/HttpProtocolEngine`, the interface `imthttp::IProtocolEngine` of the
   composition is the engine of WebSocket.

In both cases add `ImtCore::imtbeast` to `target_link_libraries` of each program with the composition: the other libraries of ImtCore do
not depend on it.

The server starts with the application only if it is in its `ComponentsToInitialize`, as `HttpServerFramework` has to be. The attributes
`AllowUnencryptedHttpRemoteConnections` and `AllowUnencryptedWebSocketRemoteConnections` are one, `AllowUnencryptedRemoteConnections`.

The settings stay as they are: the server listens on the HTTP port and also on the WebSocket port. Set both to the same number to have
one port. New attributes of the compositions are `WebSocketCompression`, `AllowedOrigins` and `ConnectionsLimit`.

`CBeastServerFrameworkTest` starts the real composition and compares the parts that are copies of the old compositions: a change of one
of them has to be made in both.

## Compression

The messages to a client that offers `permessage-deflate` (RFC 7692), as the browsers do, are compressed. `QWebSocket` does not offer it,
its messages stay as they are. `WebSocketCompression` switches it off.

- The window is 2 KB. On answers of Puma and ProLife from 1.5 to 20 KB 11-34 % of the size are left, nearly the same as with the biggest
  window, which takes 136 KB for each client instead of 16 KB.
- `MaxMessageSize` limits the unpacked message.
- Every message is compressed alone. A message that has a secret beside a text chosen by someone else can still tell the secret by its
  size (BREACH): do not send them together.
- A client with compression takes about 40 KB more memory (measured with 1000 clients: 54 KB instead of 16 KB after messages in both
  directions).
- Small messages are compressed, too: Beast of Boost 1.75 has no public switch for one message.

## Differences from the servers of `imthttp`

| | `imthttp` | `imtbeast` |
|---|---|---|
| Ports | HTTP and WebSocket each have their own | both ports take both, or one port |
| Worker threads (`ThreadsLimit`) and request limits | counted for HTTP and for WebSocket apart | counted together |
| GraphQL queries over WebSocket | only with the attribute `HttpProtocolEngine` | always |
| Compression of WebSocket | no | yes |
| `IServer` of HTTP and of WebSocket | two servers | one: stopping it stops both |
| Threads | one for each connection | a fixed number for all |
| Client that does not read its data | the data stay in memory | disconnected at `SendQueueLimit` |
| Received WebSocket message | not limited | `MaxMessageSize`, close code 1009 |
| Sites that may open a WebSocket | all | `AllowedOrigins`, all if it is empty |
| Head of a request that is not finished in time | answered with 408 | the connection is closed |
| Thread of the login status notifications | that of the connection, or the main one | that of a pool |
| `GetUrl()` of a request over TLS | `https` | `http` (open) |

## Open before it is used in a product

- Update Boost: `3rdParty/boost` has 1.75. A newer Beast can leave the small messages uncompressed.
- Run Agentino with it, and everything on Linux and in the release build. The API suites of Puma and ProLife pass with it (Windows, debug build).
- `clientid` of `connection_init` is still trusted before the token is checked, as in `imthttp`.

## Build

`USE_BEAST` is on if the submodule `3rdParty/boost` is present. Set it to `OFF` to leave the library, the package and the tests out.
