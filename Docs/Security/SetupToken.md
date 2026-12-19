# Setup Token for the First Superuser

Until a superuser exists, the server accepts `CreateSuperuser` without a sign-in. Whoever reaches a new server first could
take it over. The setup token closes this gap: the superuser is created only with a token that the server writes to a file
on its own machine. Whoever creates the account must be able to read that file, or the log of the server that names it.

## Flow

1. The server has no superuser. The `SetupToken` component writes a token to its file:
   - at the start, if `SuperuserProvider` is set and reports that no superuser exists;
   - otherwise at the first `GetApplicationInfo` or `CheckSuperuserExists` that finds no superuser, or at the first
     `CreateSuperuser`.

   The log says where the file is (`No administrator account exists. The setup token to create it was written to …`). The
   security audit trail has `SetupTokenIssued` with the file. Neither names the token.
2. `GetApplicationInfo` (`superuser.setupTokenRequired`) and `CheckSuperuserExists` (`setupTokenRequired`) tell the client
   to ask for the token. The page *Create the administrator account* (`SuperuserPasswordPage.qml`) then shows the field
   *Setup token*, and so does the login window of the Qt widget applications (`StandardLoginGui`), unless it can read the
   token from the file of a server on the same machine.
3. `CreateSuperuser` with `setupToken`: the token is checked before anything else of the input. A missing or wrong token
   is refused and recorded as `SuperuserSetup` (failure, `Missing setup token` / `Wrong setup token`).
4. Once the superuser is created, the file is removed. If the superuser is removed later, the next setup gets a new token.

## Token and file

- `imt_stp_` followed by 32 characters (base64url of 192 random bits from the system generator).
- One line in the file. The file is created readable and writable by the owner only, on Unix in one step with mode 0600.
  On Windows the ACL of the folder applies, so the folder must be protected.
- An existing token is kept over restarts, so a token that the administrator has copied stays valid.
- A file that is not a well-formed token, or (on Unix) that the group or others can read, is not trusted: it gets a new token.
- The comparison takes the same time wherever two tokens differ (it compares SHA-256 hashes).
- The security audit trail masks `imt_stp_…` like the other tokens.

## Components

`SetupToken` (`ImtAuthPck`, `imtauth::CSetupTokenComp`, interface `imtauth::ISetupTokenController`):

| Attribute | Default | Description |
| --- | --- | --- |
| `FilePath` / `FileNameParam` | (empty) | Token file. The parameter takes precedence. Without a path no token can be issued, and the setup is refused. |
| `SuperuserProvider` | (none) | Checked at the start; without a superuser the token is issued at once. An unknown state (database not reachable) waits for the first request. |
| `SecurityAuditLog` | (none) | Reports `SetupTokenIssued`. |

Components with an optional reference `SetupToken`:

| Component | Effect |
| --- | --- |
| `UserController` | `CreateSuperuser` requires the token; `CheckSuperuserExists` reports `setupTokenRequired` and issues the token. |
| `ApplicationInfoController` | `GetApplicationInfo` reports `superuser.setupTokenRequired` and issues the token. |
| `RemoteSuperuserController` | Reads the token from the file and sends it with `CreateSuperuser`. For a desktop application whose server runs on the same machine (or in the same process): the access to the file is the proof. |

`RemoteSuperuserController` also implements `imtauth::ISuperuserSetupController`, which the login windows
`StandardLoginGui` and `RemoteStandardLoginGui` (`ImtAuthGuiPck`) use through their reference `SuperuserController`:

- `IsSetupTokenInputRequired()` asks the server with `CheckSuperuserExists`. It is `true` if the server requires a token and
  `RemoteSuperuserController` cannot read it, because it has no `SetupToken` or the file is not there (server on another
  machine). The login window then shows the field *Setup token*.
- `CreateSuperuser(password, setupToken, errorMessage)` sends the entered token, or the token read from the file if none was
  entered. A refusal returns the message of the server, which the login window shows.

A `SuperuserController` without this interface works as before: the login window shows no field.

The composites `UsersPage`, `ApplicationInfoController`, `RootDataController` and `RemoteAuthorizableClient` export the
reference as `SetupToken`.

## Enabling

The setup token is off until a product sets the reference: without it, the setup behaves as before. To enable it:

1. Add a `SetupToken` component with a `FilePath` in a folder that only the account of the server can read, for example
   the settings folder of the server.
2. Set it as `SetupToken` of `UserController` and of `ApplicationInfoController`, and optionally its `SuperuserProvider`
   and `SecurityAuditLog`.
3. Desktop applications with a local server: set the same component as `SetupToken` of `RemoteSuperuserController`.

All three must be set together. If only `UserController` has it, a web client does not show the field and every setup is
refused.

## Limitations

- Clients other than `SuperuserPasswordPage.qml` and the login windows (product-specific setup pages, scripts) must send
  `setupToken` once a product enables it.
