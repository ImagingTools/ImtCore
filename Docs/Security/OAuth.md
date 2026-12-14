# OAuth authorization server

An application server can issue tokens to the clients of its users with OAuth 2.1, e.g. to Claude (claude.ai
connectors, Claude Desktop, Claude Code) for the MCP endpoint of the AI assistant (ImtCore#1208). The user signs in
on a page of the server and allows the access; the client gets a token without the user copying it anywhere.

Code: `imtauth::COAuthAuthorizationServer` (logic, HTTP as data), `imtauthgql::COAuthServletComp` (endpoints, sign-in),
`imtauthdb::COAuthRecordDbDelegateComp` (tables), composite `ImtAuthVoce/OAuthServer`. Tests: `Tests/OAuthTest`.

## Flow

```
Client                         Resource (e.g. /ProLife/mcp)          Authorization server (e.g. Puma)
  | POST /mcp (no token)  ---->  401  WWW-Authenticate: Bearer resource_metadata="…"
  | GET /.well-known/oauth-protected-resource/ProLife/mcp  ---->  {resource, authorization_servers}
  | GET /.well-known/oauth-authorization-server  ------------------------------------>  metadata
  | POST /<App>/oauth/register  (RFC 7591)  ------------------------------------------>  client_id
  | browser: GET /<App>/oauth/authorize?…&code_challenge=…&resource=…  --------------->  sign-in page
  |          user signs in and allows  ---------------------------------------------->  302 redirect_uri?code&state&iss
  | POST /<App>/oauth/token (code, code_verifier)  ----------------------------------->  access + refresh token
  | POST /mcp  Authorization: Bearer <access token>  ---->  200
```

## Endpoints

| Path | Method | |
|---|---|---|
| `/.well-known/oauth-authorization-server` (also with a path suffix), `/.well-known/openid-configuration` | GET | Metadata (RFC 8414) |
| `/<App>/oauth/register` | POST | Client registration (RFC 7591) |
| `/<App>/oauth/authorize` | GET, POST | Sign-in and consent page; the form posts back to it |
| `/<App>/oauth/token` | POST | Codes and refresh tokens |
| `/<App>/oauth/revoke` | POST | Revocation (RFC 7009) |
| `/.well-known/oauth-protected-resource/<App>/mcp` | GET | Metadata of the protected resource (RFC 9728), served by the resource itself, e.g. the MCP servlet of ImtCore#1208 |

`<App>` is the application ID (`ApplicationInfo`). The issuer is the public URL of the server (setting
`IssuerUrlParam`, else attribute `IssuerUrl`); while both are empty, the endpoints answer 404.

## Tokens

- **Access token** = a personal access token (`imt_pat_…`, `Include/imtauth/PersonalAccessTokens.md`) of the user,
  named "OAuth: <client>" (in an organization "OAuth: <client> (<organization>)"), valid for 1 hour
  (`AccessTokenLifetime`). Every server that checks personal access tokens accepts it, including the product servers
  that check them at Puma. The token is bound to the product of the requested resource and to the organization the
  user chose at the sign-in, or to none, and limited to the permissions the user could give a personal access token of
  that product there at the sign-in (`GetUserPermissions`); at each request the permissions are again limited to those
  the user has.
- **Organization**: the token keeps its organization (`IPersonalAccessToken::GetTenantId`, column `TenantId`), and its
  requests run in it like those of a session that selected it. A request is refused while the organization is missing,
  inactive or no longer open to the user (owner, creator or active member), and when that cannot be read. Without an
  organization the requests run outside of any. The organization of a grant never changes: a refresh issues the
  token for the same one.
- **No sessions from tokens**: a personal access token, an OAuth access token or the token of a server cannot open
  a session or select an organization (`CreateNewSession`, `SelectTenant` need the token of a session:
  `imtauthgql::IsSessionTokenRequest`). A session has no permission boundary, so the token would leave its own.
- **Refresh token** (`imt_ort_<grant>.<secret>`) rotates at every use. The previous access token is deleted in one
  step with the check that the user did not revoke it (`IPersonalAccessTokenManager::DeleteActiveToken`): a token
  revoked meanwhile ends the grant instead, and a deletion that fails issues nothing. Any earlier refresh token of the
  grant used again ends the grant (stolen token, RFC 9700): the grant keeps the hashes of all its rotated tokens.
  A grant allows at most 5,000 rotations; it ends at that limit so the replay history remains bounded.
  The grant lasts 30 days without use (`RefreshTokenIdleLifetime`) and 180 days at most (`RefreshTokenMaxLifetime`);
  then the user signs in again.
- **Authorization code**: 43 random characters, 2 minutes, once. A code used twice, also at the same time, ends the
  grant issued with it; an ending that fails is repeated at the next use of the code until it expires.
- Only hashes (SHA-256) of client secrets and refresh tokens are stored; codes and pending sign-ins stay in memory.
  Tokens, codes, secrets and passwords are never logged; the log names clients and grants by their IDs.

**Ending a connection:** the user revokes the token "OAuth: <client>" in his profile (Access tokens). The next
refresh finds it revoked and ends the grant. The client can revoke its tokens itself (`/revoke`); the access token is
revoked before the grant is marked as ended, and if it cannot be, `/revoke` answers 500 and can be repeated. A token removed
from the list (not revoked) is not refreshed, but the grant is not marked as ended, since a missing token can also
be a failed read.

## Clients

- **Self-registration** (`DynamicRegistrationEnabled`, setting `DynamicRegistrationParam`): HTTPS redirect URIs only
  on the allowed hosts (`AllowedRedirectHosts`, default `claude.ai`, `claude.com`) and loopback addresses
  (`localhost`, `127.0.0.1`, `::1`, any port: RFC 8252). Public clients (PKCE, `none`) and confidential ones
  (`client_secret_post`, `client_secret_basic`). At most `MaxRegistrationsPerHour` per hour.
- **By the administrator**: `POST /<App>/oauth/register` with `Authorization: Bearer <token of an administrator or
  of a user with ClientManagementPermission>`; any redirect URI except plain HTTP outside the loopback address.
  Default method `client_secret_basic`; the secret (`imt_ocs_…`) is shown once. Works also when self-registration is
  off — e.g. for the "OAuth Client ID / Secret" fields of a claude.ai connector.

The sign-in page shows the name of the client (as it registered itself, so not trusted) and the host of its redirect
URI, which the user should recognize. Its CSP `form-action` policy allows the registered callback origin so the browser
can follow the authorization form's cross-origin redirect.

## Sign-in

The form posts login and password to the server, which runs the GraphQL query `Authorization` of the application:
lockout (`Docs/Security/AccountLockout.md`), disabled accounts, expired passwords and LDAP apply as in the client.
An account with a second factor (`Docs/Security/MultiFactorAuthentication.md`) enters the code of its authenticator app
or a recovery code in the optional code field; a right password without it shows the page again and is no failed
attempt. An account that must still set up a second factor is asked to do that in the application first.
The page shows the system use notification (`Docs/Security/SystemUseNotification.md`) and, when its acknowledgment
is required, a required check box whose value goes to `Authorization` as `systemUseNotificationAccepted`.
The requests run in the context of the application itself; the product of the resource is named only in the input of
`GetUserPermissions`, so a product signing in through this server needs no server token. The permissions are read
outside of any organization and, after `SelectTenant`, in each organization the user is an active member of
(`GetMembershipsByUser`, `GetMembership`), each on its own, with the name of the organization (`GetTenant`; its ID
when the name cannot be read); a read of the permissions that fails refuses the sign-in. The last session of the
sign-in is closed right away (`Logout`). Five wrong attempts end the pending sign-in.

Where the user holds permissions in the product in more than one place, a second page lets the user choose one:
outside of any organization or one of the organizations, none preselected. The pending sign-in keeps the signed-in
user and the offered places until the choice; a choice that was not offered shows the page again. With one place only
the code is issued right away.

Protection of the page: the pending sign-in has a random ID bound to client, redirect URI, PKCE challenge, state and
resource; forms with a foreign `Origin` header are refused; `X-Frame-Options: DENY`, CSP `frame-ancestors 'none'`,
`Cache-Control: no-store`, `Referrer-Policy: no-referrer`.

## Resources and products

The resource of a token (RFC 8707 `resource`) decides its product. Without one, or with `DefaultResourceUrl`
(default `<issuer>/<App>/mcp`), it is the application itself; a grant without one records `DefaultResourceUrl`, so
the client may name it at the token endpoint. Products that sign in through this server are listed in
`ResourceUrls` / `ResourceProductIds`, e.g. `https://prolife.example.com/ProLife/mcp` → `ProLife`; their MCP endpoint
names this server in `AuthorizationServers`. Unknown resources are refused (`invalid_target`).

## Configuration (composite `ImtAuthVoce/OAuthServer`)

| Attribute | Meaning |
|---|---|
| `IssuerUrlParam` / `IssuerUrl` | Public URL of the server, e.g. `https://puma.example.com`; OAuth is off while empty |
| `PersonalAccessTokenManager` | Local manager of the personal access tokens (not the client of another server) |
| `GqlContextCreator`, `RequestHandlers` | Authentication manager and GraphQL handlers of `Authorization`, `GetUserPermissions`, `GetMembershipsByUser`, `GetMembership`, `SelectTenant`, `GetTenant`, `Logout` |
| `DatabaseEngine` | Database of the tables `OAuthClients` and `OAuthGrants` (created automatically) |
| `ResourceUrls`, `ResourceProductIds` | Further resources and their products |
| `DynamicRegistrationParam` / `DynamicRegistrationEnabled`, `AllowedRedirectHosts` | Self-registration |
| `AccessTokenLifetime`, `RefreshTokenIdleLifetime`, `RefreshTokenMaxLifetime` | Lifetimes (seconds, days, days) |

The servlet is added to `ExternalHttpRequestHandlers` of the HTTP handlers. A resource that accepts the tokens
answers 401 with `WWW-Authenticate: Bearer resource_metadata="…"` and serves its metadata (RFC 9728) naming this
server as issuer; the MCP servlet of the assistant does so (ImtCore#1208).

## Limitations

- Sign-in with password and, if the account has one, a code of the second factor; external providers are not offered
  on the page, and a second factor cannot be set up there.
- A token works in one organization; a client that needs several connects once per organization.
- Organizations given to the user by contracts only (delegated access) are not offered on the page.
- A product server trusts the organization of the token as Puma names it, as it does for sessions: whether the
  user is still a member is checked by Puma when the product reads the user with the token. A product server older
  than this change ignores the organization and runs the requests outside of any.
- A rotation whose grant cannot be stored after the previous access token was deleted leaves the grant without a
  token: it is not refreshed any more (fails closed) and the user connects again.
- A grant keeps one hash per rotation (with the default lifetimes and hourly refreshes, about 4300 at most).
- Clients and grants are not removed: unused self-registered clients and ended grants stay in the tables. There is
  no page that lists the clients or the grants; connections are ended through the access tokens.
- The pending sign-ins and codes are in memory: they do not survive a restart and are not shared between instances.
- The authorization server needs the personal access tokens in its own database: on a product server that signs in
  through Puma it runs in Puma.
- No OpenID Connect (ID tokens, userinfo): the OpenID discovery path only returns the OAuth metadata.
