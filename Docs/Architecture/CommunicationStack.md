# Communication stack

The libraries `imtcom`, `imthttp`, `imtrest` and `imtgql` form a stack without cycles. A library uses only the
libraries below it.

```
  imtclientgql, imtservergql, imtserverapp, ...
        |                  |
     imtrest            imtgql
        |                  |  (+ imtauth, imtlic)
        +----> imthttp <---+
                  |
               imtcom
                  |
          imtbase, imtcrypt
```

## What belongs where

| Library | Contents | Direct dependencies |
|---|---|---|
| `imtcom` | Connection parameters, SSL configuration, connection status, `IServer` and the server dispatcher, `CRequestSender` | `imtbase`, `imtcrypt` |
| `imthttp` | Interfaces of the network protocols (`IRequest`, `IResponse`, `IProtocolEngine`, `IRequestServlet`, `ITransport`), HTTP, TCP, UDP and WebSocket servers, workers, parsing and streaming of HTTP, HTTP clients | `imtcom` |
| `imtrest` | REST API: servlets, routing, request limits, file upload and download, binary data for the servlets, SDL JSON | `imthttp` |
| `imtgql` | GraphQL requests, responses and contexts | `imthttp`, `imtauth` |

## Rules

- `imtcom`, `imthttp` and `imtrest` never include a GraphQL library.
- `imtrest` and `imtgql` do not know each other. What both need belongs to `imthttp` or below.
- A class that implements `imthttp::IRequestServlet` for a purpose of the application belongs to `imtrest` or above.
  `imthttp` contains only what is needed to receive a request, to pass it to a servlet and to send the response.
- An interface belongs to the lowest library that uses it, the implementation can be above. Example: the servlet
  `imtrest::CHttpFileUploadServletComp` uses `imtrest::IFileUploadHandler`, `imtservergql` implements it.
- An interface without a relation to the network does not belong to the stack: `IBinaryDataProvider` and
  `IBinaryDataController` are in `imtbase`, so `imtlic` does not depend on the network libraries.

The dependencies are declared in `Config/CMake/ImtCoreLibraryDependencies.cmake`.

## Protocol patterns

`imthttp::IProtocolEngine::GetProtocolPattern()` tells how the messages of a protocol are exchanged. The code that
processes the requests asks for the pattern instead of the type of the protocol.

| Pattern | Meaning | Engines |
|---|---|---|
| `PP_REQUEST_RESPONSE` | Each request has exactly one response | HTTP |
| `PP_STREAMING` | A channel open in both directions, a message can have no response or many | TCP, WebSocket |
| `PP_PUBLISH_SUBSCRIBE` | Messages go to the subscribers of a topic | none yet, for example MQTT |
| `PP_DATAGRAM` | Independent messages without a connection | none yet |

## Client ID of a WebSocket connection

A client names its ID in the `clientid` field of `connection_init`. `IResponseDispatcher::SendRequest` sends the requests of the server to the connection that has the ID; the responses are sent by the request (see below). The two kinds of IDs are kept apart.

- A connection has one client ID.
- The ID of a connected client stays with its connection. Another connection that names it goes on without it, a warning is logged and the first one is pinged.
- A connection that does not answer the ping within 30 seconds is aborted.
- When the ID becomes free, the connections that were refused it are closed: their clients connect again and name it again.

## Responses to WebSocket clients

The client chooses the ID of a request, so two connections can use the same one.

- `IResponseDispatcher::SendResponseToRequest` sends the response to the connection of the request. Use it whenever the request is known.
- `IResponseDispatcher::SendResponse` knows only the ID of the request. If several connections use the ID, the response goes to the one that used it first; that one is pinged when another connection names the ID, so a lost connection is aborted within 30 seconds.
- A connection has its own ID, a new one for each socket. A late response to a closed connection is dropped.

## Migration of dependent projects

There are no aliases for the old names. The IDs of the interfaces in the `.acc` files are the C++ names, so they
change together with the namespaces.

| Before | After |
|---|---|
| `imtrest::` for requests, responses, protocol engines, servers, workers, WebSocket, HTTP tools and clients | `imthttp::` |
| `imtrest::IServer` | `imtcom::IServer` |
| `imtrest::IBinaryDataProvider`, `imtrest::IBinaryDataController` | `imtbase::` |
| `imtservergql::IFileUploadHandler` | `imtrest::IFileUploadHandler` |
| `imtcom::CSimpleConnectionCheckerComp`, `imtcom::CAsyncConnectionCheckerComp` | `imtclientgql::` |

The headers move with the classes, for example `<imtrest/IRequest.h>` is `<imthttp/IRequest.h>` now.

| Components | Package before | Package after |
|---|---|---|
| `TcpServer`, `WebSocketServer`, `UdpServer`, `HttpProtocolEngine`, `TcpProtocolEngine`, `WebSocketProtocolEngine`, `HttpBodyPolicyRouter`, `HttpDynamicBodyPolicy`, `WorkerManager` | `ImtRestPck` | `ImtHttpPck` |
| `SimpleConnectionChecker`, `AsyncConnectionChecker` | `ImtComPck` | `ImtClientGqlPck` |

All other components of `ImtRestPck` stay there. A protocol engine outside of ImtCore has to implement
`GetProtocolPattern()`.
