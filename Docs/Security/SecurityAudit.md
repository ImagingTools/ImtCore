# Security Audit Trail

Security relevant events are written to a trail of their own, separate from the application log (CRA Annex I Part I
(2)(l)). The trail is the source for incident analysis. It names accounts, tokens and settings by their IDs. It never holds a
password, a token or a hash.

## Events

| Event | Outcome | Reported by | When |
| --- | --- | --- | --- |
| `PasswordVerification` | failure | `AuthorizationController`, `UserController` | wrong login or password at sign-in; wrong old password at a password change, or an account locked there |
| `SignInDenied` | failure | `AuthorizationController` | account locked, account disabled, password expired or to be changed, temporary password expired |
| `SignIn` | success / failure | `AuthorizationController` | session started (password, external system, external identity provider); failure if no session could be created |
| `SignOut` | success | `AuthorizationController` | session ended by the user |
| `AccountLocked` | success | `AccountLockoutController` | too many invalid attempts |
| `AccountUnlocked` | success | `AccountLockoutController` | unlocked by an administrator |
| `TokenIssued` | success / failure | `PersonalAccessTokenManager` | personal access token created (ID, name, scopes), including access tokens issued by the OAuth server |
| `TokenRevoked` | success / failure | `PersonalAccessTokenManager` | token revoked or deleted (also an access token the OAuth server replaces on refresh); a token that is already revoked or missing gives no event |
| `PasswordChanged` | success | `UserController` | the user changed his password with the old one |
| `PasswordReset` | success | `UserController`, `UserCollectionDocumentService` | password set by an administrator, by account recovery or in the user editor |
| `UserCreated` | success | `UserController`, `UserCollectionDocumentService` | self-registration, created by a signed-in user or an administrator (the caller is the actor), superuser at setup, user editor |
| `UserRightsChanged` | success | `UserCollectionDocumentService` | administrator flag, account state, groups, roles or permissions changed (added and removed IDs) |
| `ConfigurationChanged` | success | `SettingsAudit`, `ServerSettingsController` | groups of the settings changed (only the group names, never the values); a change in the Settings window names the superuser and the changed parameters, see [ServerSettings.md](../Administration/ServerSettings.md) |
| `SecondFactorVerification` | failure / success | `AuthorizationController` | wrong or used code of the second factor (sign-in and second factor operations); success when a recovery code was used |
| `SecondFactorEnrolled` | success | `AuthorizationController` | a second factor was set up |
| `SecondFactorRemoved` | success | `AuthorizationController` | removed by its user, or reset by an administrator (the administrator is the actor, the user object ID the subject) |
| `RecoveryCodesRenewed` | success | `AuthorizationController` | new recovery codes replaced the old ones |
| `SessionEnded` | success / failure | `JwtSessionController`, `GqlJwtSessionController` | a session ended otherwise than by the sign-out of its user; the reason is the `details`, see below. Failure: the session of another user was to be removed, or the removal failed |
| `SetupRequired` | success | `UserController` | the server has no superuser yet, so whoever reaches it first can create one; reported once, at the first check, until a superuser is found |
| `SuperuserSetup` | failure | `UserController` | a refused creation of the superuser at setup: the setup token is missing or wrong, the superuser exists already, the input is empty or does not fulfill the password policy, the e-mail is taken; the success is `UserCreated` |
| `SetupTokenIssued` | success | `SetupToken` | a setup token was written; the `details` name the file, never the token, see [SetupToken.md](SetupToken.md) |

Reasons of `SessionEnded`:

| Reason | Actor | When |
| --- | --- | --- |
| `Expired` | (none) | a refresh came after the end of the session (`RefreshTokenLifetime`) |
| `PasswordExpired` | (none) | a refresh was refused because the password has expired or must be changed |
| `Removed` | the caller | the session was removed with `RemoveSession`, by its user from another client or by the superuser |
| `RefreshTokenReuse` | (none) | a replaced refresh token was used again after its successor had been replaced too: a copy of it is held by somebody else, the session is closed for all its holders |

The subject of `SessionEnded` is the user object ID of the session, as in the session itself.

In the user editor, events are reported once the document is saved: the saved user is compared with the user as last
saved (or as opened), so a change that is discarded or undone is no event. The state is dropped when the last user holding
the document closes it. The first local password of an existing account is reported as `PasswordReset`. A hash renewed at
sign-in (see PasswordHashing.md) keeps the password change time, so it is not reported as a password change.

## Format

One JSON object per line (UTF-8), in UTC. Empty fields are left out:

```
{"time":"2026-12-01T10:20:30.400Z","event":"SignIn","outcome":"success","severity":"info","actor":"alice","subject":"alice","product":"Puma","details":"Password"}
```

| Field | Meaning |
| --- | --- |
| `severity` | `info`, `warning` or `critical`, see below |
| `actor` | who acted: the login of the signed-in user or of the account that signs in; empty for events of the system (lockout) and of the token store |
| `subject` | what the event is about (affected account, token ID, settings) |
| `tenant` | the organization the event happened in (user rights changed in an organization, sign-out, ended and removed sessions, reset second factor); empty for events of a user or of the server |
| `details` | short text; at most 1024 characters, other fields at most 256 |

### Severity

Each line has a severity, for filters and alerts. A reporter may give it; otherwise it follows from the event:

| Severity | Events |
| --- | --- |
| `info` | a successful event, unless listed below |
| `warning` | every failure; `AccountLocked` and `SecondFactorRemoved`, which succeed but are a protective reaction or weaken an account; `SetupRequired` |
| `critical` | `SessionEnded` with `RefreshTokenReuse`: a sign of a stolen token |

The severity also sets the level of the event in the application log (information, warning, critical) and the syslog priority
(`LOG_NOTICE`, `LOG_WARNING`, `LOG_CRIT`).

Before a text is written, these are masked:
- `imt_pat_…`, `imt_ort_…`, `imt_srv_…` and `imt_stp_…` (setup) tokens;
- JWTs;
- `Bearer …` values;
- PBKDF2 strings;
- hex strings of 32 or more characters, such as MD5 hashes.

Control characters are replaced.

## `SecurityAuditLog` component (`ImtAuthPck`)

| Attribute | Default | Description |
| --- | --- | --- |
| `FilePath` / `FileNameParam` | (empty) | Audit file. The parameter takes precedence. Without a path, no file is written. |
| `MaxFileSize` | 10 MiB | Rotation size (at least 64 KiB). The file becomes `<name>.1` and older files move one number up. |
| `MaxFileCount` | 10 | Rotated files kept (retention). The oldest beyond this is deleted. Only files are deleted: the events in the audit log of the database are kept. |
| `EnabledParam` | on | Switch for the trail (opt-out). |
| `ForwardToLog` | true | Also send each event to the application log (`Log`), source `SecurityAudit`. |
| `UseSyslog` | false | Also send each event to syslog, facility `authpriv` (Unix only). |
| `AuditLog` | (none) | Audit log of the database (`imtauth::IAuditLog`). Each event of an organization is also written there as log type `Security`; an event without one stays in the file. See [Organizations/AuditLog.md](../Organizations/AuditLog.md). |

A new file is created readable and writable by its owner only, on Unix in one step with mode 0600; an existing file with a
wider mode is restricted, and the line is not written if this fails. On Windows, the ACL of the folder applies, so the
folder must be protected. If the rotation fails, the line is not written, so the file does not grow without limit. A write
or rotation error is reported once to the application log until a write succeeds again.

Components that report events have an optional reference `SecurityAuditLog`:
- `AuthorizationController`;
- `AccountLockoutController`;
- `PersonalAccessTokenManager`;
- `UserController`;
- `UserCollectionDocumentService`;
- `JwtSessionController`;
- `GqlJwtSessionController`.

The composites `AuthorizationController`, `AuthorizationConcept`, `JwtSessionController`, `PersonalAccessTokenStore`,
`PersonalAccessTokenController`, `UsersPage` and `UserCollectionDocumentService` export it under that name. A product that
builds its session controllers in a composition of its own sets the reference there.

## Security alerts

`SecurityAlertNotifier` (`ImtAuthPck`, with its mail in the composite `ImtAuthVoce/SecurityAlertNotifier`) tells the security
officer by e-mail about signs of an attack. `SecurityAuditLog` gives it every event through its reference
`SecurityAlertNotifier`, also with the trail switched off. It picks:

| Alert | Event |
| --- | --- |
| locked account | `AccountLocked`: too many wrong passwords or codes |
| unusually frequent sign-ins | `MaxSignIns` successful `SignIn` of one account within `SignInPeriod` |
| critical event | every event of the severity `critical`, such as a reused refresh token |

| Attribute | Default | Description |
| --- | --- | --- |
| `RecipientsParam` | (required) | Addresses separated by commas, semicolons or spaces, a setting of the server. Empty: no alerts, and nothing is collected |
| `MaxSignIns` / `MaxSignInsParam` | 10 | Sign-ins that are reported, 0 = off. The parameter takes precedence |
| `SignInPeriod` | 600 s | Period the sign-ins are counted in |
| `MailInterval` | 600 s | Shortest time between two letters |
| `CheckInterval` | 5 s | Time between two looks for alerts to send |
| `Subject`, `Introduction` | English texts | Subject and first paragraph of the letter |

The first alert is sent at once. Further ones are collected and sent in one letter after `MailInterval`, equal ones as one line
with their number, at most 100 lines: an attack on many accounts does not flood the mailbox. The entered name of an account
is cut to 64 characters, because whoever fails to sign in chooses it.

The letters are sent by a timer in the thread the component is created in. List it in `ComponentsToInitialize` of the server.

Limitations: the client address is not known (see below); alerts not sent yet are lost at a restart, the trail has them; the
letters are in one language.

`SettingsAudit` observes a parameter set that is a model (for example the settings of a server). It compares each group
by its serialized state and reports the changed group IDs. It has no actor: it sees changes of the settings file too,
e.g. by the configurator (with `AutoReload` of the file persistence). A change that a component reports itself with its actor
(`ServerSettingsController`) is marked through `imtauth::ISettingsChangeAudit` and left out, so one change is one event.

## Limitations

- The client address is not recorded: the GraphQL context does not carry it.
- Windows Event Log export is not implemented. A forwarder can read the JSON lines file.
- A session that is never refreshed again after its end gives no `SessionEnded`: the session store deletes such sessions
  without a report. `Expired` is reported when a client still tries to refresh it.
- Sessions closed as a consequence of another event (a new password, a disabled or removed account) give no
  `SessionEnded` of their own; the event that caused it (`PasswordChanged`, `PasswordReset`, `UserRightsChanged`) is in the trail.
- Without a `SetupToken` component the setup of the superuser stays open to anybody who reaches the server:
  `SetupRequired` and `SuperuserSetup` make an attempt visible, they do not prevent it. See [SetupToken.md](SetupToken.md).
- `SetupRequired` is reported by `CheckSuperuserExists`. Clients that read the state through `GetApplicationInfo` do not
  report it; with a setup token, `SetupTokenIssued` is in the trail instead.
- Rights changes made through other paths than the user editor (collection controller `UserAdd`/`UserUpdate`, role
  editor) are not yet reported. Those paths are recorded in the document history.

## Tests

`Tests/SecurityAuditTest`:
- the event line and the masking;
- the severity of the events;
- file permissions, rotation and retention;
- the opt-out;
- the events of a user change, and a renewed hash that is not a password change;
- settings changes;
- the events written to the audit log of the database (log type, organization, severity, masking);
- a log without a file (`FilePath` not set);
- the alerts: locked account, frequent sign-ins, critical event, collected letters, no recipient.

`Include/imtservergql/Test/CSessionTokenExpiryTest`: `SessionEnded` for an expired session and for a reused refresh token
(critical, nothing reported when the session could not be removed).

`Tests/UserControllerTest`: `SetupRequired` once until the superuser exists, and `SuperuserSetup` for refused creations.

`Tests/ServerSettingsTest`: one event for one change in the Settings window, and the change of the settings file still reported.
