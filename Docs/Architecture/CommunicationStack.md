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
| `imtbeast` | Optional server for HTTP and WebSocket on one port, on Boost.Beast, see [BeastServer.md](BeastServer.md) | `imthttp` |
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
