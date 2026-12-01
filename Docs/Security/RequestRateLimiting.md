# Request Rate Limiting

The HTTP and WebSocket servers limit how many requests one client may send per time
window. Together with the account lockout ([AccountLockout.md](AccountLockout.md)) this
slows down password and code guessing across many accounts, and floods from one address.

## Behaviour

- Each client has two counters, each with a fixed window (`WindowSecs`, default 60 s):
  - **general**: every request (`GeneralLimit`, default 600);
  - **sensitive**: sign-in and similar requests (`SensitiveLimit`, default 10).
- A request over a limit gets HTTP `429 Too Many Requests` with `Retry-After` (seconds),
  and is not passed on. The body is a GraphQL error, so HTTP and WebSocket clients read it
  like other errors:
  `{"errors":[{"message":"Too many requests","extensions":{"type":"Error","code":"TOO_MANY_REQUESTS","status":429,"retryAfter":N}}]}`.
- A request is sensitive if its body names one of `SensitiveOperations` as a whole word.
  The body is checked as sent and with its JSON decoded (also JSON inside a string, as in
  WebSocket messages), so escapes such as `\u0041uthorization` do not hide an operation.
  The server frameworks list `Authorization`, `UserToken`, the MFA operations,
  `ChangePassword`, `RegisterUser`, `CreateSuperuser`, `SendEmailCode`, `CheckEmailCode`
  and `CheckEmail`.
- A limit of 0 switches that counter off.

## Client address

- The client is the peer address of the connection (set by `CSocket` for HTTP and by
  `CWebSocketThread` for WebSocket requests).
- For WebSocket requests `X-Forwarded-For` is taken from the upgrade request of the
  connection, where the proxy set it; the `headers` of a message are written by the client,
  so an `X-Forwarded-For` there is ignored.
- Behind a reverse proxy every request comes from the proxy. List the proxy addresses in
  `TrustedProxies`; then the last address of `X-Forwarded-For` that is not a trusted proxy
  is the client. From any other peer `X-Forwarded-For` is ignored, so clients cannot choose
  their own address.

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
`RequestRateLimitEnabledParam`, `RequestRateLimitGeneral`, `RequestRateLimitSensitive`,
`TrustedProxies`.

Tests: `Tests/RateLimitTest`.
