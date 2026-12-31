# Request Rate Limiting

The HTTP and WebSocket servers limit how many requests one client may send per time
window. Together with the account lockout ([AccountLockout.md](AccountLockout.md)) this
slows down password and code guessing across many accounts, and floods from one address.

## Behaviour

- The limit is off unless a product switches it on (`RequestRateLimitEnabled` or the setting
  `RequestRateLimitEnabledParam`, which wins). A server that does not configure it behaves as
  before.
- Each client has two counters, each with a fixed window (`WindowSecs`, default 60 s):
  - **general**: every request (`GeneralLimit`, default 600);
  - **sensitive**: sign-in and similar requests (`SensitiveLimit`, default 10).
- A request over a limit gets HTTP `429 Too Many Requests` with `Retry-After` (seconds),
  and is not passed on. The body is a GraphQL error, so HTTP and WebSocket clients read it
  like other errors:
  `{"errors":[{"message":"Too many requests","extensions":{"type":"Error","code":"TOO_MANY_REQUESTS","status":429,"retryAfter":N}}]}`.
  A browser that opens an address or sends a form (`Accept` names `text/html`) gets a short page instead.
- A request is sensitive if its body names one of `SensitiveOperations` as a whole word.
  A JSON body is checked in its decoded string values (also JSON inside a string, as in
  WebSocket messages), so escapes such as `\u0041uthorization` do not hide an operation.
  Keys and everything under `headers` and `extensions` are not checked: a subscription of a
  server client carries `"Authorization"` there and is no sign-in. A body that is no JSON is
  checked as it is.
  The server frameworks list `Authorization`, `AccountSignIn` (the form of the sign-in page in the browser, see
  [ExternalLogin.md](ExternalLogin.md); HTTP only), `OAuthSignIn` and `OAuthExternalSignIn` (the forms of the OAuth pages,
  see [OAuth.md](OAuth.md); HTTP only), `UserToken`, the MFA operations,
  `ChangePassword`, `RegisterUser`, `ConfirmRegistration`, `ConfirmEmailChange`, `CreateSuperuser`, `SendEmailCode`, `CheckEmailCode`
  `CheckEmail` and `RequestServerEnrollment` (the registration of a server, see
  [ServerTokens.md](ServerTokens.md)).
- A limit of 0 switches that counter off.

## Client address

- The client is the peer address of the connection (set by `CSocket` for HTTP and by
  `CWebSocketThread` for WebSocket requests).
- For WebSocket requests `X-Forwarded-For` is taken from the upgrade request of the
  connection, where the proxy set it; the `headers` of a message are written by the client,
  so an `X-Forwarded-For` there is ignored.
- Behind a reverse proxy every request comes from the proxy. List the proxy addresses in
  `TrustedProxies`; then `X-Forwarded-For` is read from the right, over the trusted proxies,
  and the first address that is no trusted proxy is the client. The entries left of it are
  claims of the client and are ignored. From any other peer `X-Forwarded-For` is ignored, so
  clients cannot choose their own address.
- IPv4 mapped into IPv6 counts as the IPv4 address. An IPv6 client counts per `/64` network,
  so a host cannot escape its limit by changing the address inside its network.

## Lists in the settings

`TrustedProxies` and `RequestRateLimitExemptClients` are fixed attributes. To change them in
the settings, set the references `TrustedProxiesParam` and `RequestRateLimitExemptClientsParam`
to an `iprm::ITextParam`: the text takes precedence over the attribute, holds addresses
separated by line breaks, spaces, commas or semicolons, and is read again when it changes,
without a restart. Entries that are no address are ignored.

## Product servers

A product server (for example ProLife) forwards the sign-ins and other requests of all its
users to the authorization server (Puma) from one address. Counted there, all its users
would share one limit. Therefore:

- Switch the limit on at the server the users connect to (the product server), so the users
  are counted by their own addresses.
- List the addresses of the product servers in `RequestRateLimitExemptClients` of the
  authorization server: their requests are not counted there. The account lockout still
  counts every wrong password and code of a user.

## Memory

At most `MaxClients` (default 100000) counters are kept; ended windows are dropped when
the table is full. If it is still full, new clients may send ordinary requests but their
sensitive requests are refused (fail closed), and a warning is logged once per window.
The limiter remembers when the earliest window ends and scans the full table again only
from then on, so a flood of new addresses does not scan it for each request.

## Components

| Component | Package | Role |
| --- | --- | --- |
| `imtrest::CRequestRateLimiterComp` | `ImtRestPck/RequestRateLimiter` | counters, shared by all workers |
| `imtrest::CRateLimitedServletComp` | `ImtRestPck/RateLimitedServlet` | wraps the request handler, answers 429 |

In `ImtHttpServerVoce/HttpServerFramework` and `WebSocketServerFramework` the worker
handler is wrapped by `RateLimitedHandler`. Exported settings:
`RequestRateLimitEnabled`, `RequestRateLimitEnabledParam`, `RequestRateLimitGeneral`,
`RequestRateLimitSensitive`, `RequestRateLimitExemptClients`,
`RequestRateLimitExemptClientsParam`, `TrustedProxies`, `TrustedProxiesParam`.
`ImtHttpServerVoce/AuthorizableServerFramework` exports `RequestRateLimitEnabled`,
`RequestRateLimitEnabledParam`, `RequestRateLimitExemptClients`,
`RequestRateLimitExemptClientsParam`, `TrustedProxies` and `TrustedProxiesParam` for both
of its servers.

Tests: `Tests/RateLimitTest`.
