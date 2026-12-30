# Password Policy (IEC 62443-4-2 CR 1.7)

ImtCore provides a configurable password policy that implements the capability requirements of
IEC 62443-4-2 CR 1.7 "Strength of password-based authentication" for security levels SL-C 1 to SL-C 4:

- **SL-C 1 / SL-C 2** — configurable password strength according to internationally recognized
  password guidelines (NIST SP 800-63B oriented: length first, optional character classes,
  rejection of the login as password, optional blocklist of common/compromised passwords).
- **SL-C 3** — protection against password reuse for a configurable number of generations,
  minimum and maximum password lifetime restrictions for human users, and prompting the user
  to change the password a configurable time before expiration.
- **SL-C 4** — minimum and maximum password lifetime restrictions for *all* password-based
  accounts, including the superuser.

## Components

| Component | Location | Purpose |
| --- | --- | --- |
| `imtauth::IPasswordPolicy` | `Include/imtauth/IPasswordPolicy.h` | Policy interface (strength, history, lifetime) |
| `imtauth::CPasswordPolicyControllerComp` | `Include/imtauth/CPasswordPolicyControllerComp.{h,cpp}` | Configurable policy implementation (`PasswordPolicy` component in `ImtAuthPck`) |
| `imtauthgql::CUserControllerComp` | `Include/imtauthgql/CUserControllerComp.{h,cpp}` | Enforces strength, reuse and minimum age on `ChangePassword`, `RegisterUser` and `CreateSuperuser` |
| `imtauthgql::CUserCollectionControllerComp`, `imtauthgql::CUserCollectionDocumentServiceComp` | `Include/imtauthgql/` | Enforce strength and reuse on a password an administrator sets for a new user (`UserAdd`, user editor); no minimum age |
| `imtauthgql::CGqlJwtSessionControllerComp` | `Include/imtauthgql/CGqlJwtSessionControllerComp.{h,cpp}` | Refuses `RefreshToken` once the password has expired |
| `imtauth::StoreNewPasswordHash` | `Include/imtauth/PasswordPolicyUtils.h` | Stores a new hash and records the change (history, change time) on every path that sets a password |
| `imtauthgql::CAuthorizationControllerComp` | `Include/imtauthgql/CAuthorizationControllerComp.{h,cpp}` | Evaluates password lifetime on `Authorization`/`UserToken` |

The `PasswordPolicy` reference on both controllers is **optional**. If it is not wired,
the behavior is identical to previous releases (no policy enforcement).

## Configuration attributes of `PasswordPolicy`

| Attribute | Type | Default | Description |
| --- | --- | --- | --- |
| `MinPasswordLength` | Integer | 8 | Minimum password length. NIST SP 800-63B requires at least 8; 12 or more is recommended. |
| `MaxPasswordLength` | Integer | 128 | Maximum password length (0 = unlimited). Keep large to support passphrases. |
| `RequireLowercase` | Boolean | false | Require at least one lowercase letter. |
| `RequireUppercase` | Boolean | false | Require at least one uppercase letter. |
| `RequireDigit` | Boolean | false | Require at least one ASCII digit (0-9); the client mirrors the check and has no Unicode digit table. |
| `RequireSpecialChar` | Boolean | false | Require at least one special character. |
| `RejectLoginAsPassword` | Boolean | true | Reject passwords equal to the login (case-insensitive). |
| `BlocklistFilePath` | Text | (empty) | Path to a text file with blocked passwords, one per line (e.g. a list of commonly used or compromised passwords). Comparison is case-insensitive. |
| `PasswordHistoryDepth` | Integer | 5 | Number of previous password generations that may not be reused (0 = disabled). |
| `MinPasswordAge` | Integer | 0 | Minimum password age in days before the password may be changed again (0 = disabled). Prevents rapid cycling to defeat the history check. Not applied to administrator-initiated changes or required changes. |
| `MaxPasswordAge` | Integer | 0 | Maximum password age in days before the password expires (0 = disabled). |
| `ExpirationWarningPeriod` | Integer | 14 | Number of days before expiration during which the user is prompted to change the password (0 = disabled). |
| `TemporaryAssignedPasswords` | Boolean | false | A password an administrator sets for another user must be changed at the first sign-in, see [Temporary passwords](#temporary-passwords). |
| `TemporaryPasswordLifetime` | Integer | 0 | Days a password that must be changed can still be used for this change (0 = unlimited). |
| `UseCommonPasswordList` | Boolean | true | Refuse the passwords of the compiled-in list of frequently used and easily guessed passwords (`BlocklistedPassword`), in addition to `BlocklistFilePath`. |

### Settings of the server

These values can also come from parameters, so an administrator can change them at run time (for example in a
configurator) without a new composite. They are read on every check and take precedence over the attributes:

| Reference | Overrides | Bounds |
| --- | --- | --- |
| `MinPasswordLengthParam` | `MinPasswordLength` | 8 to `MaxPasswordLength`; a lower value is raised to 8 (NIST SP 800-63B) |
| `PasswordHistoryDepthParam` | `PasswordHistoryDepth` | 0 to 24 (each remembered hash costs one verification of a salted hash) |
| `MinPasswordAgeParam` | `MinPasswordAge` | 0 to 3650 days |
| `MaxPasswordAgeParam` | `MaxPasswordAge` | 0 to 3650 days, 0 = no expiry |
| `RequireSpecialCharParam` | `RequireSpecialChar` | on or off |
| `TemporaryAssignedPasswordsParam` | `TemporaryAssignedPasswords` | on or off |
| `TemporaryPasswordLifetimeParam` | `TemporaryPasswordLifetime` | 0 to 365 days, 0 = unlimited |

An empty value or one that is not a whole number falls back to the attribute. A lower history depth trims the history
of a user at his next password change. `UsersPage` and `AuthorizationController` export the references under the same
names.

### Frequently used passwords

The list (`Include/imtauth/CommonPasswords.cpp`, about 16 700 entries of at least 8 characters) is compiled in, so a
server without network access has it. It holds:
- the most common passwords of published breach statistics;
- common German and Russian words and names, and the product names;
- each of these with the usual digit, year and symbol suffixes, and doubled;
- keyboard walks, digit and letter runs, repetitions.

The comparison ignores the case. NIST SP 800-63B 3.1.1.2 asks for such a check. A larger corpus can be added with
`BlocklistFilePath`.

These defaults live in `imtauth::PasswordPolicyDefaults` and are used both in `I_ASSIGN` and
wherever an unset attribute is read. ACF applies an `I_ASSIGN` default only to **obligatory**
attributes, so for these optional ones the component itself has to supply the value — a
fallback that disagrees with the declared default silently changes the policy.

Lifetime restrictions (`MinPasswordAge`, `MaxPasswordAge`) are disabled by default (value 0),
so no existing password expires because the policy component was added.

Strength and reuse checks, however, are **active as soon as the component is wired**, with their
defaults: a password shorter than 8 characters, a password equal to the login, and reuse of one of
the last 5 passwords are rejected. Existing accounts keep working and are never locked out by this,
but their owners may be unable to set a password that was acceptable before. Set
`MinPasswordLength` and `PasswordHistoryDepth` explicitly if a deployment needs the previous
behavior.

## Behavior

### Password change (`ChangePassword` mutation)

1. The new password is validated against the strength rules. On failure the mutation returns
   `success = false`, a human-readable `message` and the machine-readable `violatedRules` list
   (`MinLength`, `MaxLength`, `LowercaseRequired`, `UppercaseRequired`, `DigitRequired`,
   `SpecialCharRequired`, `LoginAsPassword`, `BlocklistedPassword`).
   Before that, the old password is checked like the password of a sign-in: a wrong one counts for the lockout, and a
   locked account is refused with `violatedRules = [AccountLocked]` (see [AccountLockout.md](AccountLockout.md)). A user with a
   second factor also gives its code (see [MultiFactorAuthentication.md](MultiFactorAuthentication.md#password-change)).
2. The minimum password age is enforced (`violatedRules = [MinPasswordAge]`), except for
   administrator-initiated changes and required changes (expired/reset passwords).
3. Reuse of any of the last `PasswordHistoryDepth` passwords (including the current one) is
   rejected (`violatedRules = [PasswordReused]`). The candidate is verified against each remembered
   hash, because salted hashes of the same password differ (see [PasswordHashing.md](PasswordHashing.md)).
4. On success the previous password hash is prepended to the password history, the history is
   trimmed to the configured depth, the password change timestamp is updated and the
   "must change password" flag is cleared.

### Temporary passwords

With `TemporaryAssignedPasswords`, every password an administrator sets for somebody else is temporary: a new user
(`UserAdd`, user editor) and a reset (`ChangePassword` of the superuser, also forwarded by a product server, user editor).
It opens only the password change at the first sign-in. Not temporary are:
- a password a user sets for himself, also the superuser without the old one;
- a password set with the code of the account recovery, a self-registration and the superuser created at setup.

`TemporaryPasswordLifetime` limits how long it opens that change, counted from the time it was set. Afterwards the sign-in
is refused with a message that names the reason, and `ChangePassword` with `violatedRules = [TemporaryPasswordExpired]`. An
administrator sets a new password, or the user recovers the account with a code sent to his e-mail.

A temporary password may not be kept as the new one, also with `PasswordHistoryDepth` = 0.

The lifetime also applies to users created with `mustChangePassword = true` before it was set. A user without a stored
change time is not limited.

A client that creates users and signs them in by itself (scripts, `IUserManager`) must change the password first, or the
server must switch the setting off.

### Administrative reset forwarded by a product server

A direct Puma superuser can reset a password without supplying the target's current
password. For a reset in ProLife, the Puma server-token permission `/ResetUserPassword`
must be selected explicitly for that ProLife server. General user editing does not
include that permission, and a server token on its own or a personal access token
cannot authorize a reset. The caller must be a verified superuser session in
personal space. This permission deliberately covers accounts shared across products:
a successful reset changes the one shared password. A signed-in ordinary user can
change only the password of the account that owns their session.

### Login (`Authorization` / `UserToken` queries)

- If the password exceeded `MaxPasswordAge`, or a password change is explicitly required for
  the user, the login is denied and the payload carries `passwordExpired = true`. The client
  should route the user to the change-password flow (the change is authorized with the old
  password via `ChangePassword`).
- If the password expires within `ExpirationWarningPeriod` days, the login succeeds and the
  payload carries `passwordExpiresInDays` so clients can prompt the user to change the
  password before it expires. The value is rounded up: a password that expires in a few hours
  reports 1 day.
- An administrator who creates a user can require the change: `UserAdd` with `mustChangePassword = true`. The password of
  the request then only opens the change-password flow. The field is ignored for an account of an external system, which
  has no password here, and by `UserUpdate`. Without a wired `PasswordPolicy` the flag is stored but not enforced.
- The collection representation (`UserItem`) does not return the password hash.
- `RefreshToken` is refused (`ok = false`) and the session removed once the password has expired
  or must be changed, so a remembered session does not outlive the password. The user signs in
  again and is sent to the change-password flow. This needs `PasswordPolicy` and `UserCollection`
  wired into `GqlJwtSessionController` (done in Puma). Users with an enabled external account (e.g.
  LDAP) are skipped, as the session does not tell which system signed them in. A user that cannot
  be read gets no new token.
- The QML client (`AuthorizationPage`) opens a change-password dialog on `passwordExpired`,
  changes the password with the one just entered and repeats the login; a pending expiration
  is shown as a warning after the login. The product registry must wire the same `PasswordPolicy`
  instance into the login controller and into `UsersPage` (exported as `UsersPage/PasswordPolicy`).

### Policy publication (`GetPasswordPolicy` query)

`GetPasswordPolicy` returns the configured strength rules (`minLength`, `maxLength`,
`requireLowercase`, `requireUppercase`, `requireDigit`, `requireSpecialChar`,
`rejectLoginAsPassword`, `blocklistUsed`), `historyDepth` and, for the hint shown to an administrator,
`assignedPasswordTemporary` and `temporaryPasswordLifetime`. It carries no secrets and is
reachable without authentication, because the superuser-creation and password-recovery flows
need it before a session exists.

Clients use it to check a password candidate **before** sending it, so a rejection does not
require a round trip, and to render the concrete requirements next to the input. The check is
a convenience only — the server-side check stays authoritative, and the blocklist is never
published (it is only evaluated on the server).

On the client the policy follows the same contract/transport split as `PermissionsProvider`:
`imtauthgui/PasswordPolicyController.qml` is the transport-free contract (rules, the mirrored
rule evaluation and the texts derived from a `violatedRules` list), and
`imtguigql/GqlBasedPasswordPolicyProvider.qml` derives from it and overrides `load()` with the
actual `GetPasswordPolicy` request, so `imtauthgui` stays free of GQL.

An instance is injected into the views: `GqlBasedProfileApiClient` and
`GqlBasedUserAdministrationApiClient` expose it as `passwordPolicy`, while the pre-login
screens create their own (`SuperuserPasswordPage`, `PasswordRecoveryDialog`) or get it from
`ThumbnailDecorator` (the sign-up form of `AuthorizationPage`, via its `passwordPolicy`
property). A view without an injected policy keeps working — only the extra checks are skipped.

The shared password checklist shows configured length limits and character classes up
front. As the user types, each requirement is marked independently. A password matching
the login is explained only if it occurs. The server still checks history and the
blocklist: the GUI explains the exact rule if the server rejects the password.

### User data model

`imtauth::CUserInfo` stores the password history, the UTC timestamp of the last password
change and the "must change password" flag. Serialization is guarded by the archive version,
so previously persisted user collections load unchanged (empty history, unknown change time).

The version gate in `CUserInfo::Serialize` (`imtCoreVersion >= 23244`) must be **at or above
the ImtCore version number the change is released with**. The number is
`git rev-list --count origin/main + 10000` (see `Build/Git/UpdateVersion.sh`). A gate below
the released version makes archives written by earlier builds — which do not contain the
fields — be read as if they did. Re-check the value before merging if `main` advanced in the
meantime.

Users without a stored password change timestamp (created before this feature) are **not**
locked out: expiration is enforced starting from their next password change.

## Externally managed users

Password quality and lifetime of externally managed accounts are governed by the external
system ("integrate into a system that provides the capability" clause of CR 1.7):

- **LDAP users** (`CLdapCredentialControllerComp`) — password policy of the directory applies;
  the lifetime check is skipped for accounts authenticated against a non-empty system ID, and
  password changes for external users are rejected by `ChangePassword` as before.
- **Personal access tokens** and **JWT sessions** have their own lifetime mechanisms
  (`ExpiresAt`, `JwtLifetime`/`RefreshTokenLifetime`).

## Wiring example

The `PasswordPolicy` element is wired in
`Partitura/ImtAuthVoce.arp/AuthorizationController.acc` (lifetime evaluation at login) and
`Partitura/ImtUserAdministrationVoce.arp/UsersPage.acc` (strength/history/minimum-age
enforcement on password changes). All policy limits are exported as configuration attributes
so integrators can tune them per deployment and per target security level.

## Tests

`Tests/PasswordPolicyTest` covers the strength acceptance/rejection matrix, history reuse
across generations, history trimming, minimum-age rejection, maximum-age expiry, temporary passwords, the warning
window, the extended `CUserInfo` data model (copy/clone/equality/reset) and the serialization
round trip for both a current archive and a pre-feature one.
