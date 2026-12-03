# Transport Security (TLS)

The HTTP and WebSocket servers of ImtCore and the clients that use `SslConfigurationManager`
use TLS 1.2 or later, and a product can keep unencrypted connections off the network.
This supports CRA Annex I Part I (2)(e) (confidentiality of data in transit) and the
"secure by default" requirement (2)(b).

## Minimum protocol version

`imtcom::CSslConfigurationManagerComp` builds the `QSslConfiguration` of every server and
client. A protocol setting that is no longer secure is raised before it is used:

| Setting | Used |
| --- | --- |
| TLSv1.0, TLSv1.0 and later, TLSv1.1, TLSv1.1 and later, Any, Unknown, Secure Protocols | TLSv1.2 and later |
| DTLSv1.0, DTLSv1.0 and later | DTLSv1.2 and later |
| TLSv1.2, TLSv1.2 and later, TLSv1.3, TLSv1.3 and later, DTLSv1.2 (and later) | as set |

The server writes a warning to the log when it raises a setting. The settings page marks the
raised options as "(insecure, raised to TLSv1.2)". The options stay in the list, so stored
settings and `CSslConfigurationAdapterComp` keep their indices. The default of a new setting
is "TLSv1.2 and later versions", as before.

An installation that must still talk to a peer that knows only TLS 1.0 or 1.1 sets the
attribute `AllowInsecureProtocols` of `SslConfigurationManager` in its composition. The
server then logs a warning on every start. Do not set it in a product.

## Unencrypted connections

`imtrest::CTcpServerComp` and `imtrest::CWebSocketServerComp` have the attribute
`AllowUnencryptedRemoteConnections` (exported by `HttpServerFramework` and
`WebSocketServerFramework` under the same name):

| Value | Without SSL | With SSL |
| --- | --- | --- |
| on (default) | listens on all interfaces, as before | listens on all interfaces |
| off | listens on `127.0.0.1` only and logs a warning | listens on all interfaces |

With the value off, an installation either enables SSL or puts a reverse proxy on the same
host that terminates TLS and forwards to `127.0.0.1`. The default keeps the behaviour of
existing products; a product switches it off in its composition.

A server that is asked for SSL and cannot set it up (missing certificate or key) does not
listen at all, as before.

## Tests

`imtrestTest`: `CSslProtocolPolicyTest` (which settings are raised, the configuration that a
server gets, the default of a new setting).
