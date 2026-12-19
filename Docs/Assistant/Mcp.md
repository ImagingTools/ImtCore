# MCP endpoint

Status: **implemented** (stages 1 and 2 of the earlier decision). First user: the data import of ProLife, where a
customer lets his own Claude read the exports of his systems and import them through our tools.

## What MCP is

The Model Context Protocol (MCP) is an open protocol between an AI client and an external system. An MCP server
publishes **tools**: functions with a JSON schema for their parameters. The model runs on the client side (Claude
Desktop, Claude Code, an agent of the customer); it decides which tool to call and the server executes it.

The built-in assistant works the other way round: our server calls the model. Both use the same actions, so the
endpoint is an adapter over the action registry, not a second implementation.

## How it works

| Part | Content |
|---|---|
| `imtassist::CAssistantToolService` | The actions of the registry as tools: name = action ID with `.` replaced by `_` (agents accept only letters, digits, `_`, `-`), description, input schema (`CParameterSchema::ToJsonSchema`). A reading action is executed directly. A changing action is only **prepared**: the result is the preview with a `previewId`. The tool `assistant_applyChange` applies it, `assistant_discardChange` drops it. Previews are bound to user and tenant, expire (`PreviewTimeToLive`, default 600 s), are applied at most once, and the state token, the schema version and `CheckAccess` are checked again when applying, exactly as for the built-in assistant |
| `imtassist::CMcpProtocol` | JSON-RPC 2.0: `initialize` (versions `2025-11-25`, `2025-06-18`, `2025-03-26`; an unknown requested version gets the newest), `ping`, `tools/list`, `tools/call`; notifications get no answer; batches are refused. A tool that fails answers a result with `isError: true` and `structuredContent` `{status, message, result}`; an unknown tool or method is an error of the protocol |
| `imtassistgql::CMcpServletComp` (`ImtAssistGqlPck/McpServlet`) | Streamable HTTP without sessions: `POST <application ID>/mcp` with one message, answer `application/json`; a notification answers 202; `GET` and `DELETE` answer 405 |
| `TenantAssistant` | Element `McpServlet`, exported component `McpServlet`; exported attributes `McpContextCreator` (the authentication manager of the server), `ApplicationInfo`, `McpPermission`, `McpAllowedOrigins`, `McpRequestsPerMinute`, and `ProductActions` (actions of the product in the registry, e.g. an import) |

## Security

- **Authentication:** the personal access token (`imt_pat_...`) of the user in `Authorization: Bearer` or
  `x-authentication-token`. The context creator of the server checks it like for GraphQL; the calls act with the rights
  of the user in the organization of the token. No shared server credential. Without a valid token: 401, before the
  message is even read.
- **Switch per organization:** the user needs `/Administration/Assistant/UseMcp` (attribute `McpPermission`). It is not
  in the default permission scope of the organizations (`CTenantManagerComp`), so an organization uses MCP only after
  the system administrator added it to its scope and the organization gave it to a role.
- **Confirmation:** a change needs a second call. The server cannot see whether the client really asked the user; it
  still refuses stale, expired, foreign and repeated previews, and the handlers check every permission (also the
  permissions of single fields) as for the user interface. The tool descriptions and the instructions of the server tell
  the agent to ask the user first.
- **Browser requests:** a request with an `Origin` header is refused (403) unless the origin is in `McpAllowedOrigins`,
  against websites that use the browser of the user (DNS rebinding).
- **Limits:** `MaxRequestSize` (2 MiB), `RequestsPerMinute` per user (120); the actions limit their own batches.
- **Logging:** the audit log gets user, tenant, action, preview and outcome; never parameter values, results, texts or
  the token.
- **Prompt injection:** a foreign agent may carry instructions from outside our product. The permissions of the user limit
  the damage; the allow lists of the API catalog (`AllowedQueries`, `AllowedMutations`, `ForbiddenFields`) apply to the
  `api_*` tools exactly as for the built-in assistant.
- **Nested calls:** the actions call the handlers with their own request (`imtgql::CCurrentGqlRequest`), so the operation
  context of every write gets the user, the organization and the document action of the call, not the request of
  another servlet.

## Integration into a server

1. Add the permission `UseMcp` to the feature `Administration/Assistant` of the product.
2. Set `McpContextCreator` of the `TenantAssistant` element to the authentication manager of the server and
   `ApplicationInfo` to the application info.
3. Add `<Assistant>/McpServlet` to the external HTTP handlers of the application handlers
   (`ExternalHttpRequestHandlers` of `ApplicationHandlers`).
4. Optional: own actions in `ProductActions`.

Clients connect to `https://<server>/<application ID>/mcp`, e.g. Claude Code:

```
claude mcp add --transport http prolife https://server/ProLife/mcp --header "Authorization: Bearer <token>"
```

## OAuth

With the public URL of the endpoint (`PublicUrlParam` of the server or `ResourceUrl`) and an issuer
(`AuthorizationServerParam`, `AuthorizationServers`, or the server itself) known, the endpoint answers 401 with
`WWW-Authenticate: Bearer resource_metadata="…"` and serves the metadata of the protected resource (RFC 9728) at
`/.well-known/oauth-protected-resource/<App>/mcp`. Clients such as claude.ai connectors then get a token from the
authorization server (ImtCore#1218, `Docs/Security/OAuth.md`) without the user copying one. The token is a personal access token,
so the checks of this endpoint stay the same.

## Not included

- Resources and prompts of MCP; the knowledge is read with the tools `knowledge_search` and `knowledge_read`.
- A page that lists the connected clients per organization; the tokens are managed and revoked as personal access
  tokens.
