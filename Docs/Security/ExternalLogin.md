# Sign-in with external accounts (Google, Apple, Facebook, Microsoft Entra ID, OpenID Connect)

Users sign in with an account of an external identity provider instead of (or in addition to) their
password, and link or unlink such accounts in their profile.

## Flow

```
UI client                    App server (Lisa, ProLife)        Puma (auth server)              Provider
   | BeginExternalLogin  ---------> RemoteAuthorizationController -> ExternalLoginController
   | <-- loginId, authorizationUrl (state, nonce, PKCE S256 challenge)
   | opens authorizationUrl in the browser --------------------------------------------------> sign-in
   |                         <------------------------- redirect to CallbackUrl ?code&state ---|
   |                    ExternalLogin/Callback servlet (on Puma, or on the app server, which
   |                    forwards HandleExternalLoginCallback to Puma)
   |                                                  code exchange (client secret + PKCE verifier),
   |                                                  ID token checks, user resolution
   | CompleteExternalLogin(loginId) polled every 2 s -> SignedIn + AuthorizationPayload | Linked | Failed
```

- The server is a confidential client: the code, the provider tokens and the client secret never reach the UI.
- `state` is single-use; the `loginId` the client polls with is a separate secret that never goes to the provider.
- The ID token is verified completely (OpenID Connect Core 3.1.3.7): signature with the keys of the provider
  (`jwks_uri`, `imtcrypt::CJsonWebSignature`: RS256/384/512, PS256/384/512, ES256/384/512, EdDSA; `none`, HMAC and
  RSA keys under 2048 bits are refused), `iss`, `aud`, `azp` (with several audiences), `exp` and `nonce`. A token naming a key ID that
  is not in the cached key set reloads the keys once (key rotation, at most once a minute); any other failure does
  not. `VerifyIdTokenSignature` (default on) is only for tests against providers without keys.
- An OpenID Connect provider needs an issuer: without one neither `iss` nor the keys can be checked and the
  provider is not offered.
- The browser window shows a short result page; the session reaches the application only through the poll.
- A browser opens a window only within a click, so the QML client prepares the logins in advance
  (`AuthorizationController.prepareExternalLogins`) and the click opens a ready URL.

## Which user signs in

1. The user the external account (provider + `sub`) is linked to.
2. Otherwise, with `LinkByVerifiedEmail` (default on), the only user whose e-mail equals the account's
   **verified** e-mail; the account is linked to that user.
   The e-mail of that user is trusted as well: a user proves his own e-mail with a code, only an
   administrator sets one without (see [EmailVerification.md](EmailVerification.md)).
3. Otherwise, with `AllowRegistration` (default off), a new user without password, login = e-mail,
   with the product's default role.
4. Otherwise the sign-in fails: "No user is linked to this ... account".

The e-mail links or registers a user (2. and 3.) only where the provider may vouch for its domain: a provider with
`emailDomains` for these domains only; a built-in provider without domains (Google, Apple, Microsoft with `xms_edov`)
for any domain; an entry of the run-time list `OidcProviders` without domains for none, since the organization
running it can put any e-mail into its tokens. The superuser (`SuperuserId`) is never linked by e-mail, only in the
profile.

Disabled users cannot sign in. A user has at most one linked account per provider; an account linked to
another user cannot be linked. The last linked account of a user without password cannot be unlinked.

## Discovery, several providers, home realm discovery

- Endpoints, keys (`jwks_uri`) and the sign-out endpoint a provider does not name are read from
  `<issuer>/.well-known/openid-configuration` (OpenID Connect Discovery 1.0; the document must name exactly that
  issuer, endpoints need HTTPS except on the loopback address). Documents and keys are cached for
  `MetadataCacheTime` seconds (default 3600); a document that cannot be read is not asked for again for 60 seconds. `DiscoveryEnabled` of `GenericOidcProvider` (default on) switches it off.
  For a generic provider the issuer and the client registration are enough.
- Besides the built-in providers, the setting `OidcProviders` holds a JSON array of further OpenID Connect providers,
  e.g. one per customer organization (`JsonOidcProviderList`). Keys per entry: `id`, `name`, `issuer`, `clientId`
  (required), `clientSecret`, `scopes`, `authorizationEndpoint`, `tokenEndpoint`, `userInfoEndpoint`, `jwksUri`,
  `endSessionEndpoint`, `discovery`, `pkce`, `subjectClaim`, `emailVerifiedByProvider`, `emailDomains`,
  `passwordSignInDisabled`, `groupsClaim`, `groupMappings` (`{"external group": "internal group ID"}`),
  `multiFactorMethods`, `multiFactorContexts`, `tenantIds` (accepted `tid` values), `clientCertificate` and
  `clientPrivateKey` (PEM, see "Microsoft Entra ID"). With `"type": "microsoft"` the entry is a Microsoft Entra ID
  tenant: `tenantId` (required), `allowedTenantIds`, `authority` replace `issuer` and the endpoints.
  An invalid or duplicate entry is left out and logged.
  ```json
  [{"id": "contoso", "name": "Contoso", "type": "microsoft", "tenantId": "<directory (tenant) ID>",
    "clientId": "...", "clientSecret": "...", "emailDomains": ["contoso.com"], "passwordSignInDisabled": true,
    "groupsClaim": "groups", "groupMappings": {"<Entra group object ID>": "Administrators"}}]
  ```
- **E-mail domains**: a provider with `emailDomains` (`EmailDomains` / setting `OidcEmailDomains` for the generic one)
  is the provider of the users of these domains. `FindExternalLoginProvider(email)` tells the client the provider and
  whether the password is allowed (home realm discovery).
- **SSO only**: with `passwordSignInDisabled` the password sign-in of a user of these domains is refused, also with
  the right password (`Authorization` answers `externalProviderRequired` with the provider, counts the attempt and
  writes an audit event). Superusers keep the password sign-in, so a broken provider cannot lock everybody out.
  Both the e-mail of the user and an entered login containing `@` are checked.
  Another external provider is refused as well, for the e-mail of the account and of the user, also for an account
  linked before: the organization's own provider (its conditional access, its second factor) cannot be bypassed.

## The server as its own provider (single sign-on)

`AccountLoginController` (part of the composite `ExternalLoginController.acc`) adds the server itself as the first
provider of the list, type `Account`. A desktop client then needs no password field: it opens the sign-in page of the
server in the browser, and an application started later asks for a confirmation only, since the browser is signed in.
The clients use the operations and the protocol of the external providers, nothing changes for them.

```
Application                    Server (Puma)                                 Browser
   | BeginExternalLogin("account") ---> pending login (10 min)
   | <-- loginId, page?state=...
   | opens the page --------------------------------------------------------> form: user name, password, code
   |                             Authorization, as from the client <--------- or "You are signed in as ...": Continue
   |                             session of the browser + cookie -----------> "You are signed in"
   | CompleteExternalLogin(loginId) -> own session of the application
```

- **Wiring**: the composite needs `AccountSignInUrlParam` (public URL of the page), `JwtSessionController`, and, where
  the server has them, `MfaManager` and `ApplicationInfo` (its name is the name of the provider). The page is
  `AccountSignInServlet` (ImtAuthGqlPck) with `CommandId`, `SignInController`, `GqlContextCreator` and the GraphQL
  handler of `Authorization` as `RequestHandlers`; list it in `ExternalHttpRequestHandlers`.
- **The provider is offered only with a safe URL**: HTTPS, or HTTP on the loopback address (development). Without the
  URL nothing changes. The URL must be the one the browser sees: forms are accepted from its origin only, so a reverse
  proxy has to be entered with its public address.
- **The page signs in with `Authorization`**: password policy, account lockout, LDAP, second factor, required provider
  of an organization, audit and system use notification (accepted at `BeginExternalLogin`) apply as in the client.
  The request limit counts the form as a sign-in by its action `AccountSignIn`, a form that hides the name is refused.
  An entered code counts for the sign-in of the application (`isSecondFactorChecked`), so it is asked for once.
- **Language**: the page and the refusals of `Authorization` are in the language of the application that started the
  sign-in: `BeginExternalLogin` keeps the one of its request (header `languageid`). Without one, or with one the server
  has no texts for, the language the browser prefers counts (`Accept-Language`). German, Russian and Swedish are
  translated when `TranslationManager` of the servlet is set, everything else is English. When the user changes the
  language, `AuthorizationController.qml` prepares its sign-ins anew.
- **Name of the application**: the page shows the name the product has in the catalog of connected products
  (`ClientProductCatalog` of the servlet, exported by `ConnectedProductCatalog.acc`), and the product ID without an
  entry. The entry gets its name when the administrator authorizes the server of the product (`ProductName` of
  `ServerEnrollment`, else the product name of its `ApplicationInfo`) and is changed there only. The application cannot
  send a name with the sign-in: the user decides by it whether to go on.
- **The browser stays signed in** for `BrowserSessionLifetime` (default 8 h, 0 = sign in each time), but never longer
  than its session on the server: a new password, a disabled account, an administrator ending the sessions, the idle
  time of the sessions and a sign-out end it too. It also ends when the organization gets a required provider.
- **Cookie** `__Host-ImtAccount` (`Secure; HttpOnly; SameSite=Lax`, deleted with the browser window; `ImtAccount` on the
  loopback address): a random key, the server stores only its hash, like the ones of `loginId` and `state`.
- **Sign-out** in an application that was signed in this way ends the sign-in of the browser. Other applications keep
  their sessions; they end at their own sign-out.
- **Opening the page signs nobody in**: a signed-in user has to confirm the account and the application.
  **Limit**: as with every sign-in that finishes on another channel, somebody who sends the user a link of a sign-in
  started by himself gets the session when the user confirms it. The page therefore names the application and says to
  go on only if the user started the sign-in; the link is valid for 10 minutes and once.
- The accounts cannot be linked (`link: true` is refused); the profile page "Linked Accounts" and the sign-in page of
  the OAuth server leave the provider out.
- An expired password is changed in the application, not on the page.

## Groups from the provider

With `GroupsClaim` (generic provider, `groupsClaim` in the JSON list) the groups of the account are read from the ID
token or the user info and mapped to internal groups (`ExternalGroups` -> `InternalGroupIds`, `groupMappings`).
At every sign-in the user is added to the mapped groups of the account and removed from the mapped groups the
account is no longer in; groups not named by a mapping are never touched, so groups given by hand stay. A group
that does not exist is skipped (logged). A membership that cannot be written refuses the sign-in. A missing claim
changes nothing. When the token says the account has more groups than it holds (`_claim_names` naming the groups
claim, or `hasgroups`; Entra ID above 200 groups), the groups are read from the directory of the provider
(`Directories`, e.g. `MicrosoftGraphDirectory`); if it cannot answer, the groups stay as they are (logged).
There is no SCIM provisioning: users are created or updated at their sign-in; the directory comparison (see
"Microsoft Entra ID") disables users whose account is gone.

## Second factor

Like the password sign-in, an external sign-in of a user with an enrolled second factor (`MfaManager`) needs the code:
`CompleteExternalLogin` answers `MfaRequired`, the client sends the same `loginId` again with `mfaCode`; after five
returns the login is refused. A user that must still set up a second factor gets `MfaSetupRequired` (set it up with the
password sign-in) or, without a password, `Failed`.
With `TrustExternalMultiFactor` (attribute of `AuthorizationController`, default on) the code is not asked for when
the provider proves a sign-in with several factors: `amr` with two methods of different kinds (RFC 8176) or one of
`MultiFactorMethods` (default `mfa`), or `acr` in `MultiFactorContexts`. Turn it off to always ask for the own code.

## Single logout

- **RP-initiated**: `Logout` returns `logoutUrl`, the end-session endpoint of the provider with `id_token_hint`,
  `client_id`, `state` and `post_logout_redirect_uri` (setting `PostLogoutRedirectUrl`, register it at the provider),
  when the session came from a provider that has one. The client opens it, so the provider ends its session too.
- **Back-channel** (OpenID Connect Back-Channel Logout 1.0): `ExternalBackchannelLogoutServlet` (ImtAuthGqlPck)
  takes the `logout_token` the provider posts, verifies it (signature, `iss`, `aud`, `iat`, the event, no `nonce`,
  `sub` and/or `sid`) and ends the sessions of that provider session (`RemoveSession`). Register its public URL as
  back-channel logout URI at the provider; add the servlet to the HTTP handlers next to the callback servlet, with
  `ExternalLoginController` and `JwtSessionController`. Answers 200, or 400 with a JSON error.
  Providers sharing an issuer (several app registrations of one tenant) are told apart by the signature and `aud`.
  A token is used once; when the sessions cannot be read it is not marked as used, so the provider can send it again.
- **Front-channel** (OpenID Connect Front-Channel Logout 1.0; Microsoft Entra ID signs out this way only):
  `ExternalFrontchannelLogoutServlet` (ImtAuthGqlPck) is the page the provider loads in a hidden frame when the user
  signs out there. It ends the sessions of the browser: the callback page leaves a random browser key in the cookie
  `__Host-ImtExternalLogin` (`Secure; HttpOnly; SameSite=None`, 30 days; the server keeps only its hash), and the
  sessions opened with that sign-in are found by it; a provider that sends `iss` and `sid` names its session instead.
  Answers 200 (`Cache-Control: no-store`) and clears the cookie. Register its public URL as front-channel logout URL;
  wire it like the back-channel servlet. **Limit**: the cookie reaches the frame only where the browser allows
  third-party cookies (Safari and Firefox block them by default, Chrome with tracking protection too). Where it is
  blocked the sessions stay open until they expire or the directory comparison ends them; offer the sign-out in the
  application (RP-initiated) as the reliable way.
- The links between provider sessions and sessions live as long as the session (`ExternalLoginRecord`).

## Several server instances

With `RecordCollection` (composite `ExternalLoginRecordRepository`, table `ExternalLoginRecords`) the pending logins,
the external sessions for the logout and the cleanup of expired records are shared by all instances behind a load
balancer: the callback may reach another instance than the one that began the login. Without it they are kept in
the memory of one process. `ExternalLoginController.acc` uses the table.

## GraphQL (Sdl/imtauth/1.0/Authorization.sdl)

| Operation | Access |
|-----------|--------|
| `GetExternalLoginProviders` | anonymous; providers without client ID are not listed |
| `BeginExternalLogin(providerId, productId, link)` | anonymous; `link: true` needs a session token |
| `CompleteExternalLogin(loginId, mfaCode)` | anonymous; a finished result is returned once |
| `FindExternalLoginProvider(email)` | anonymous; provider of the domain and whether the password is allowed |
| `HandleExternalLoginCallback(state, code, error)` | used by an app server forwarding the callback |
| `GetExternalIdentities`, `UnlinkExternalIdentity(providerId)` | session token (not a personal access token) |

## Components

| Component | Package | Role |
|-----------|---------|------|
| `ExternalLoginController` | ImtAuthPck | the flow, pending logins (10 min), external sessions, user resolution, groups |
| `AccountLoginController` | ImtAuthPck | the server as its own provider, in front of `ExternalLoginController` |
| `AccountSignInServlet` | ImtAuthGqlPck | sign-in page of the server in the browser |
| `JsonOidcProviderList` | ImtAuthPck | further providers from the setting `OidcProviders` |
| `ExternalLoginRecord`, `ExternalLoginRecordDatabaseDelegate` | ImtAuthPck, ImtAuthDbPck | table `ExternalLoginRecords` (pending logins, external sessions) shared by the instances; composite `ExternalLoginRecordRepository` |
| `ExternalBackchannelLogoutServlet` | ImtAuthGqlPck | back-channel logout URI of the providers |
| `ExternalFrontchannelLogoutServlet` | ImtAuthGqlPck | front-channel logout URL of the providers (Entra ID) |
| `GoogleOidcProvider`, `AppleOidcProvider`, `FacebookOidcProvider`, `MicrosoftOidcProvider`, `GenericOidcProvider` | ImtAuthPck | provider descriptions |
| `MicrosoftGraphDirectory` | ImtAuthPck | Microsoft Graph: groups beyond the token limit, disabled and deleted accounts |
| `ExternalAccountSync` | ImtAuthPck | compares the linked accounts with the directories every `SyncInterval` minutes (default 15) |
| `ExternalIdentityManager`, `ExternalIdentity` | ImtAuthPck | links between accounts and users |
| `ExternalIdentityDatabaseDelegate` | ImtAuthDbPck | table `ExternalIdentities`, unique (`ProviderId`, `Subject`) |
| `ExternalLoginCallbackServlet` | ImtAuthGqlPck | the redirect URI, GET and form POST (Apple) |
| `AuthorizationController.ExternalLoginController` | ImtAuthGqlPck | the GraphQL operations |
| `RemoteAuthorizationController` | ImtAuthGqlPck | forwards the operations and the callback to Puma |

Composites: `Partitura/ImtAuthVoce.arp/ExternalLoginController.acc` (repository, providers, controller) and
`ExternalLoginSettings.acc` (the settings below). Puma wires them in `PumaServerBase.acc` / `PumaSettings.acc`;
the callback servlet is `Puma/ExternalLogin/Callback` on Puma and `Lisa/ExternalLogin/Callback` on Lisa
(handler `AuthorizableServerFramework/ExternalLoginCallbackHandler`).

## Configuration (Puma server settings, "External Sign-in")

Secrets are runtime settings, never `.acc` attributes (the registry is compiled into the executable).

| Setting | Meaning |
|---------|---------|
| `CallbackUrl` | public URL of a callback servlet, registered at every provider as redirect URI |
| `GoogleClientId` / `GoogleClientSecret` | Google Cloud Console, OAuth client of type "Web application" |
| `AppleClientId` | Services ID |
| `AppleTeamId`, `AppleKeyId`, `ApplePrivateKey` | Team ID, Key ID and the content of the `.p8` file: the client secret is created from them and renewed a day before it expires (`ClientSecretLifetime`, default 150 days) |
| `AppleClientSecret` | a client secret made by hand instead, used while it is set |
| `FacebookClientId` / `FacebookClientSecret` | App ID / App Secret (Graph API, no ID token) |
| `OidcProviderName`, `OidcIssuer`, `OidcClientId`, `OidcClientSecret` | any OpenID Connect provider (Keycloak, Microsoft Entra ID, ...); the endpoints come from discovery |
| `OidcAuthorizationEndpoint`, `OidcTokenEndpoint`, `OidcUserInfoEndpoint` | only for a provider without discovery |
| `OidcEmailDomains` | e-mail domains of the generic provider, separated by commas |
| `OidcProviders` | JSON array of further providers (see above) |
| `PostLogoutRedirectUrl` | page the providers return to after the sign-out |

A provider is offered once its client ID is set. The settings are read at every sign-in: a change applies without a
restart (the cached discovery documents and keys of a provider are kept for `MetadataCacheTime`). The new settings
are exported by `ExternalLoginSettings.acc`; a server that wires the settings itself (e.g. Puma) has to add them. On a developer machine they are in `C:\Users\Public\ImagingTools\Puma\Puma Server\PumaServerSettings.xml`
(`PumaServerPgTestSettings.xml` for the test server).

## Obtaining the provider keys

Every provider needs the redirect URI, which is `CallbackUrl` and must match character by character:
`http://localhost:7788/Puma/ExternalLogin/Callback` on a developer machine, the public HTTPS address of Puma
(or of an application server hosting the callback servlet) in production. Google and Facebook accept
`http://localhost` for development; Apple accepts only HTTPS on a real domain.

### Google

1. https://console.cloud.google.com - create or select a project.
2. APIs & Services -> OAuth consent screen: type External, application name, support e-mail, scopes
   `openid`, `email`, `profile`. While the app is in "Testing", only the listed test users can sign in;
   publish it for everybody.
3. APIs & Services -> Credentials -> Create credentials -> OAuth client ID, type "Web application",
   Authorized redirect URIs: `CallbackUrl`.
4. Client ID -> `GoogleClientId`, Client secret -> `GoogleClientSecret`.

### Facebook

1. https://developers.facebook.com -> My Apps -> Create App, use case "Authenticate and request data from
   users with Facebook Login".
2. Add the product Facebook Login; Facebook Login -> Settings -> Valid OAuth Redirect URIs: `CallbackUrl`.
3. App settings -> Basic: App ID -> `FacebookClientId`, App Secret -> `FacebookClientSecret`.
4. In Development mode only the app's administrators and testers (App Roles) can sign in. Switching to Live
   needs a privacy policy URL and data deletion instructions. `email` and `public_profile` need no app review.

### Apple

Needs a paid Apple Developer Program membership and a domain with HTTPS.

1. https://developer.apple.com/account -> Certificates, Identifiers & Profiles.
2. Identifiers -> App IDs: an App ID with "Sign In with Apple" enabled.
3. Identifiers -> Services IDs: a Services ID, e.g. `com.imagingtools.prolife.signin` -> `AppleClientId`.
   Enable "Sign In with Apple" -> Configure: the App ID of step 2, Domains, Return URLs = `CallbackUrl`.
4. Keys -> +: a key with "Sign In with Apple"; download the `.p8` file (possible only once) and note the
   Key ID. The Team ID is shown at the top right of the account page.
5. Put the Team ID, the Key ID and the content of the `.p8` file into `AppleTeamId`, `AppleKeyId` and
   `ApplePrivateKey`. The server creates the client secret from them (header `alg: ES256`, `kid`; claims `iss`,
   `sub`, `aud: https://appleid.apple.com`, `iat`, `exp`) and renews it. A secret made by hand in
   `AppleClientSecret` is still accepted and takes precedence; it must be renewed within 6 months.

### Any OpenID Connect provider (Keycloak, Okta, ...)

For Microsoft Entra ID use `MicrosoftOidcProvider` or a `"type": "microsoft"` entry (next section).


Register a confidential (web) client with redirect URI `CallbackUrl` and scopes `openid email profile`.
Put the issuer into `OidcIssuer`, the client ID and secret into `OidcClientId` / `OidcClientSecret` and the button
text into `OidcProviderName`; endpoints and keys are read from the provider's `/.well-known/openid-configuration`.
For the back-channel logout register the URL of `ExternalBackchannelLogoutServlet`, for the sign-out
`PostLogoutRedirectUrl`.

Keep the secrets in the server settings only - never in `.acc` files, the repository or logs.

## Microsoft Entra ID

`MicrosoftOidcProvider` (or an `OidcProviders` entry with `"type": "microsoft"`) signs in work and school accounts
with the Microsoft identity platform v2.0. Endpoints, issuer and keys follow from the tenant, no discovery is needed.

**App registration** (Entra admin center, App registrations, New registration):
1. Supported account types: "this organizational directory only" for one tenant; "any organizational directory"
   for several. Redirect URI (Web): `CallbackUrl`.
2. `TenantId` = Directory (tenant) ID (a GUID), `ClientId` = Application (client) ID.
   Several tenants: `TenantId` = `organizations` (or `common` with personal accounts) and `AllowedTenantIds` = the
   tenant IDs that may sign in. Without the list no tenant is accepted: the provider is not offered. The `tid` of
   every token is checked against the list and the issuer `https://login.microsoftonline.com/<tid>/v2.0`.
   Other clouds: `Authority` = `https://login.microsoftonline.us` (US Government), `https://login.chinacloudapi.cn`.
3. Credentials: a client secret (`ClientSecret`/`ClientSecretParam`) or, better, a certificate: upload the public
   certificate (.cer/.pem) under "Certificates & secrets" and put the certificate and its RSA private key (PEM) into
   `ClientCertificateParam` and `ClientPrivateKeyParam`. The server then authenticates with a signed client
   assertion (`private_key_jwt`: PS256, `x5t#S256`, 5 minutes) instead of the secret, at the sign-in and at Graph.
4. Token configuration, optional claims of the ID token: `email`, `xms_edov`, `sid` (front-channel logout by
   session), `amr` (second factor, see below); add the groups claim ("Security groups", Group ID) when groups are
   mapped (`GroupsClaim` = `groups`, `ExternalGroups` = group object IDs).
5. Authentication: front-channel logout URL = the URL of `ExternalFrontchannelLogoutServlet`; add
   `PostLogoutRedirectUrl` as a further redirect URI, so the sign-out at Entra ID returns to the application.

**Accounts**: the account is identified by `tid` and `oid` (stored as `<tid>/<oid>`), immutable and the same in
every application of the tenant; `sub` differs per application and is not used. Entra ID lets an administrator set
any e-mail on an account, so an e-mail counts as verified only with `xms_edov: true` (the tenant verified its domain);
without it `LinkByVerifiedEmail` and `AllowRegistration` do not apply and the account is linked in the profile.
Without `email` the user name (`preferred_username`) is stored as e-mail, never as a verified one.

**Second factor**: Entra ID sends `amr` in v2.0 ID tokens only as an optional claim; with it `mfa` proves the second
factor (`TrustExternalMultiFactor`). Without it the own second factor is asked for. Conditional Access can require
MFA at Entra ID itself.

**Microsoft Graph** (`MicrosoftGraphDirectory`, `Directories` of `ExternalLoginController`): grant the application
the Microsoft Graph *application* permissions `User.Read.All` and `GroupMember.Read.All` with admin consent in every
allowed tenant. The server asks Graph with an application token of the tenant of the account (client credentials,
cached until shortly before it expires):
- groups of accounts with more groups than the token holds (`getMemberGroups`, security groups);
- **deprovisioning**: `ExternalAccountSync` asks for `accountEnabled` of every linked account. A user whose account
  is disabled, or which Graph answers does not exist (deleted), is disabled and signed out (`SessionCollection` of
  the controller; external sessions are forgotten). When the account is enabled again, the user is enabled, if the
  comparison had disabled it (not a user disabled by an administrator). Only explicit answers change a user; the
  superuser (`SuperuserId`) is never disabled; when more than 5 and more than half of the accounts of a provider
  are reported gone, nothing is changed and an error is logged (a misconfigured directory must not lock out an
  organization). Links and users are never deleted.

**On-premises Active Directory**: connect it through Entra ID (Entra Connect / Cloud Sync, password hash sync or
pass-through authentication; Seamless SSO or hybrid-joined devices give Windows sign-in without a password prompt)
or ADFS as OpenID Connect provider. ImtCore itself speaks no Kerberos/LDAP to the domain controllers (see below).

## Turning the mode on per application

The client offers external accounts only when the application server enables it: attribute
`ExternalLoginEnabled` of `ApplicationInfoController` (default `false`), exported through
`ApplicationHandlers.acc` / `ApplicationSettingsController.acc` / `RootDataController.acc` like
`TenantsEnabled`, and delivered with `GetApplicationInfo` (`externalLoginEnabled`). The client reads it as
`ApplicationInfoProvider.externalLoginEnabled` / `AuthorizationController.externalLoginEnabled`.
ProLife sets it in `ProLifeHandlers.acc` and `ProLifeApplicationSettings.acc`; Lisa and the other products keep it off.

## UI (Qml/imtauthgui)

- `AuthorizationPage.qml`: "or continue with" separator and one `ExternalLoginButton` per provider offered by
  the server (brand logo + "Continue with ..."), waiting state with Cancel. With the mode on, "Sign in" becomes
  the full-width primary button; with it off the page is unchanged.
- `ExternalLoginButton.qml`: icon by provider type - `Icons/Google`, `Icons/Apple`, `Icons/Facebook`
  (`Include/imtgui/Resources/Icons/Template`), `Icons/Key` for a generic OpenID Connect provider.
  The Google and Facebook logos keep their brand colors (only the template color `#D9D9D9` is themed);
  the Apple logo uses the template color and follows the theme.
- `ProfileLinkedAccountsPage.qml`: profile tab "Linked Accounts" (shown only when providers are configured),
  Link / Unlink per provider; transport through `ProfileApiClient` (`getLinkedAccounts`, `unlinkAccount`).
- `AuthorizationController.qml`: `loadExternalLoginProviders`, `loginWithExternalProvider`,
  `linkExternalAccount`, `cancelExternalLogin`, `prepareExternalLogins`, `completeExternalLoginWithCode`.
  `MfaRequired` stops the polling (each poll without a code would count as a try) and signals
  `externalLoginMfaRequired`; the page then shows the code field and "Verify" sends the code with the same login.
  `externalProviderRequired` (password refused for an SSO-only organization) names the provider to use.
  After `Logout` the client opens `logoutUrl` (only `http`/`https`), so the provider ends its session too; a browser
  may block that window, since it does not follow a click.

## Tests

- `Tests/ExternalLoginTest` (QtTest, 52 cases): the controller against an in-process mock provider that signs its
  ID tokens - PKCE, nonce/aud/iss/exp checks, single-use state, linking rules, registration, settings, foreign and
  unsigned tokens, key rotation, discovery, providers without issuer, the second factor of the provider, e-mail
  domains, groups, end-session URL, back-channel logout, a login continued on a second instance, the Apple client
  secret; Microsoft Entra ID: certificate client assertion (checked by the mock), `"type": "microsoft"` entries,
  allowed tenants and issuer of the tenant, `tid`/`oid` identifier, `xms_edov`, group overage from the mock Graph,
  front-channel logout by browser key and by `sid`, the directory comparison (disable, enable again, administrator
  decision kept, no answer, a 404 without `Request_ResourceNotFound`, deleted, superuser, guard against mass
  deactivation), the Graph directory itself (tenant of the subject, malformed subjects).
- `Tests/AccountSignInTest`: the server as its own provider over a real HTTP server on the loopback address - safe URLs,
  headers and escaping, foreign and missing `Origin`, single-use state, refusals of `Authorization`, second factor,
  confirmation instead of the password, another account, the language of the browser, everything that ends the sign-in
  of the browser. The cookie
  over HTTPS (`__Host-`, `Secure`) is not covered: the test server speaks HTTP.
- `Tests/JsonWebSignatureTest`: all algorithms, refused algorithms and keys, RFC 7638 thumbprint, tokens of PyJWT.
- `Tests/UserControllerTest` (`CAuthorizationControllerTest`): home realm discovery, the password refused where the
  organization requires its provider, the second factor after an external sign-in (asked, limited, trusted from the
  provider, checked on the own page, setup without password).
- `Tests/QmlTest/imtauthgui/tst_AuthorizationExternalLogin.qml`: second factor after the provider, wrong code, setup
  required, required provider, provider sign-out after the logout.
- `Puma/Tests/TenantApiPostman/ws/external-login.js` (19 cases, part of Run-CiTests.ps1): the whole flow
  against a running Puma with `ws/mock-idp.js`; `ws/external-login-settings.js` writes the server settings.
- `ProLife/Tests/ProLifeApiPostman` (GetApplicationInfo case): `externalLoginEnabled` is true for ProLife.
- The pages themselves have no GUI specs; the web client was checked by hand (ProLife: sign-in, profile link/unlink, failed
  sign-in, Cancel; Lisa: no provider buttons).

## SAML 2.0 and Kerberos

ImtCore speaks OpenID Connect only; SAML 2.0 and Kerberos/SPNEGO are not implemented natively (no XML signature
library, no GSSAPI dependency). Connect such identity sources through a broker that offers them as OpenID Connect:
- **SAML 2.0** (ADFS, Shibboleth, older IdPs): Keycloak (identity brokering), Microsoft Entra ID (federation),
  Okta or Auth0 accept the SAML IdP and are configured here as a generic provider or a `OidcProviders` entry.
- **Kerberos / Windows sign-in** in the domain: ADFS or Keycloak with Kerberos/SPNEGO authentication, again
  connected as an OpenID Connect provider; the browser signs in at the broker without a password prompt.
Groups, e-mail domains, the second factor and the logout then work as described above.

## Not covered

- Native SAML 2.0, Kerberos and LDAP (see above), SCIM provisioning (the directory comparison covers deprovisioning),
  Windows Web Account Manager (WAM) sign-in of desktop clients (the system browser is used).
- The provider list shows every configured provider, also the providers of organizations; the client can use
  `FindExternalLoginProvider` to offer only the provider of the entered e-mail.
