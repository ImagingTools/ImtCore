# Request Rate Limiting

The HTTP and WebSocket servers limit how many requests one client may send per time
window. Together with the account lockout ([AccountLockout.md](AccountLockout.md)) this
slows down password and code guessing across many accounts, and floods from one address.

## Behaviour

- Each client has two counters, each with a fixed window (`WindowSecs`, default 60 s):
  - **general**: every request (`GeneralLimit`, default 600);
  - **sensitive**: sign-in and similar requests (`SensitiveLimit`, default 10).
- A request over a limit gets HTTP `429 Too Many Requests` with `Retry-After` (seconds),
  and is not passed on.
- A request is sensitive if its body names one of `SensitiveOperations` as a whole word.
  The server frameworks list `Authorization`, `UserToken`, the MFA operations,
  `ChangePassword`, `RegisterUser`, `CreateSuperuser`, `SendEmailCode`, `CheckEmailCode`
  and `CheckEmail`.
- A limit of 0 switches that counter off.

## Client address

- The client is the peer address of the connection (set by `CSocket` for HTTP and by
  `CWebSocketThread` for WebSocket requests).
- Behind a reverse proxy every request comes from the proxy. List the proxy addresses in
  `TrustedProxies`; then the last address of `X-Forwarded-For` that is not a trusted proxy
  is the client. From any other peer `X-Forwarded-For` is ignored, so clients cannot choose
  their own address.

## Memory

At most `MaxClients` (default 100000) counters are kept; ended windows are dropped when
the table is full. If it is still full, new clients may send ordinary requests but their
sensitive requests are refused (fail closed), and a warning is logged once per window.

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
