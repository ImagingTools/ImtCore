# Multi-Factor Authentication (TOTP)

Sign-in with a password can require a second factor: a time-based one-time password
(TOTP, RFC 6238) from an authenticator app such as Microsoft Authenticator, Google
Authenticator or FreeOTP. Recovery codes replace the app when the phone is lost.

The server needs no internet access: codes are computed and checked locally, and every
text the user sees is compiled into the application.

## How a sign-in works

1. The client sends `Authorization` (or `UserToken`) with login and password, as before.
2. The server checks the password, the lockout and whether the account is enabled. Then:
   - The user has no second factor and none is required: the sign-in succeeds as before.
   - The user has no second factor but one is required: the payload has
     `mfaSetupRequired = true` and no token. The client opens the setup (see below).
   - The user has a second factor and the request has no `mfaCode`: the payload has
     `mfaRequired = true` and no token. The client asks for the code.
3. The client sends the same request again with `mfaCode`: a code from the app or one
   recovery code. A right code gives the token. A wrong code counts as a failed sign-in
   attempt of the account lockout (see [AccountLockout.md](AccountLockout.md)), so codes
   cannot be guessed faster than passwords.

The second step is stateless: the server keeps nothing between the two requests, and the
client resends login and password. The QML client (`AuthorizationPage.qml`) keeps the
entered password while it asks for the code.

The same check runs for LDAP accounts (`CLdapAuthorizationControllerComp`).

Clients that ask for the code:

| Client | How |
| --- | --- |
| QML sign-in page (`AuthorizationPage.qml`) | code step after the password; setup dialog when required |
| OAuth sign-in page (`COAuthAuthorizationServer`) | optional code field; a right password without the code shows the page again and is no failed attempt |
| Desktop login (`CRemoteStandardLoginGuiComp`) | code field after the password, through `imtauth::ISecondFactorLogin` of `CSimpleLoginWrapComp` |
| Product servers (`CRemoteAuthorizationControllerComp`) | forward the sign-in and all second factor operations to the authorization server |

A client that only knows `iauth::ILogin::Login(user, password)` gets no token for an
account with a second factor.

### Password change

`ChangePassword` with the old password asks for the second factor too (`mfaCode`, a code of the app or a recovery code):

| Answer (`violatedRules`) | Meaning |
| --- | --- |
| `SecondFactorRequired` | the user has a second factor and no code was given; the client asks for it and repeats the request |
| `SecondFactorInvalid` | wrong or used code; counts as a failed attempt of the account lockout |
| `SecondFactorUnavailable` | the second factor cannot be read, nothing is changed |

The code is checked last, so a refused new password uses up none. No code is needed in a session of the user (a personal
access token is no session), for a reset by an administrator and for the recovery with an e-mail code; the next sign-in asks
for the second factor anyway.

A password that has expired or must be changed gives no session, so the sign-in reports `passwordExpired` before it asks for a
code: the code is entered once, at the password change. The new sign-in then needs the next code of the app.

`UserController` needs the same `MfaManager` as `AuthorizationController` (`UsersPage` exports the reference). Without it no
code is asked for. Clients in C++ that change a password with the old one outside of a session (`IUserManager`) cannot give a
code; the change is refused for a user with a second factor.

## Setup

The setup needs login and password, so an administrator who must use a second factor can
set it up before the first sign-in. A user for whom the second factor is optional must be
signed in: `BeginMfaEnrollment` then also needs a session of the same user, so a stolen
password alone cannot bind the account to the app of an attacker.

| Operation | Input | Result |
| --- | --- | --- |
| `BeginMfaEnrollment` | login, password (and a session of the user if the second factor is optional) | secret (Base32) and `otpauth://` link |
| `CompleteMfaEnrollment` | login, password, code from the app | 10 recovery codes, shown once |
| `RegenerateMfaRecoveryCodes` | login, password, current code | 10 new recovery codes; the old ones stop working |
| `DisableMfa` | login, password, current code | second factor removed; refused if the account must have one |
| `GetMfaStatus` | session | enrolled, required, recovery codes left, setup time |
| `ResetUserMfa` | user object ID, session with the permission of the command | second factor of another user removed |

- A started setup is kept in memory for 10 minutes. A user who already has a second factor
  cannot start a new setup; the old one must be removed first.
- Completing a setup only inserts a new row; it never replaces a second factor. A setup
  started before another one was completed (another tab, another server) fails and is
  dropped, and so does a completion while the table cannot be read.
- Login and password of these operations go through the same lockout as the sign-in. A
  wrong code in `CompleteMfaEnrollment` counts as a failed attempt too; a setup that is
  missing, expired or cannot be stored does not.
- `ResetUserMfa` needs a sign-in session; a personal access token is not enough. The
  permission is the one the product configures for the command in the `CommandPermissions`
  of the `AuthorizationController` (Puma: `/Administration/Users/Edit/Change`). Without such a
  configuration only an administrator may reset: `IUserInfo::IsAdmin()` of the user record
  stored for the session's user, not of the context. The user administration shows it as
  "Two-factor authentication: Reset" (`UserGeneralEditor.qml`).

The QML client shows the secret and the `otpauth://` link as text in
`MfaEnrollmentDialog.qml`, to be typed or pasted into the app. There is no QR code yet. The
dialog uses the contract `imtauthgui/MfaApiClient.qml`; `imtguigql/GqlBasedMfaApiClient.qml`
implements it and `ThumbnailDecorator.qml` gives it to the sign-in page.

The operations are written to the security audit trail ([SecurityAudit.md](SecurityAudit.md)):
`SecondFactorVerification` (wrong code, used recovery code), `SecondFactorEnrolled`, `SecondFactorRemoved` and
`RecoveryCodesRenewed`. A wrong code at the sign-in is `SecondFactorVerification`, not `PasswordVerification`.

## Who must use a second factor

`CMfaManagerComp` attributes:

| Attribute | Default | Meaning |
| --- | --- | --- |
| `RequiredForAdministrators` / `RequiredForAdministratorsParam` | true | administrators and the superuser |
| `RequiredForAll` / `RequiredForAllParam` | false | every user |
| `SuperuserId` | `su` | login that counts as administrator |
| `TimeWindow` | 1 | accepted 30 s steps before and after the current one (0–2) |
| `Issuer` | `ImtCore` | name shown in the app |

The `...Param` references are settings of the server (`iprm::IEnableableParam`) and win over
the attributes.

## Storage

- Table `MfaCredentials` (`CMfaCredentialDbDelegateComp`, scripts in
  `Include/imtauthdb/Resources/SQL/*/CreateMfaCredentialsTable.sql`), one row per user,
  keyed by the object ID of the user.
- The TOTP secret is encrypted with AES-256-GCM. The object ID of the user is the
  associated data, so a secret copied to another row does not decrypt.
- The key is 32 random bytes kept as the secret `mfa/key` (`KeyName`) of the secret store
  ([SecretStore.md](SecretStore.md)), so it is protected by the master key of the operating
  system. It is created at the first enrollment with `ISecretStore::AddSecret`, which never
  replaces an existing secret: servers sharing the store all read the same key. A sign-in
  check never creates a key; a missing or damaged key refuses the sign-in.
  **Back up the secret store and its master key with the database** (see the recovery file
  in [SecretStore.md](SecretStore.md)): without the key no stored second factor works, and
  every user must be reset by an administrator. Servers that share the database must share
  the key too.
- Recovery codes are stored as PBKDF2-SHA256 hashes (20000 iterations, own salt each).
  A used code is removed.
- The last accepted time step is stored, so a code cannot be used twice.
- The row has a `Revision`. A used code or recovery code is written with
  `UPDATE ... WHERE "Revision" = <read revision>` (`imtauth::IMfaCredentialPersistence`), so
  of two requests with the same code only one succeeds; the other is rejected.

## Failure behaviour

- No secret store, no key, or the second factor cannot be read or saved while a code is
  checked: the sign-in is refused (`VR_UNAVAILABLE`), never let through.
- Requests of several servers on the same second factor are kept apart by the conditional
  update of the `Revision`, not by a lock in memory, so checks of different users never wait
  for each other.
- A failed read of the `MfaCredentials` table is not taken for "no second factor": after
  `GetObjectData` finds nothing, the IDs of the table are selected with an error log; an
  error, or a row under the user's ID that cannot be read, refuses the sign-in. An entry stored under the ID that belongs to another user
  counts as a failed read too; the administrator reset removes it.

## External sign-in

A sign-in through an external identity provider (see [ExternalLogin.md](ExternalLogin.md#second-factor)) asks for
the code like the password sign-in (`CompleteExternalLogin` with `mfaCode`, at most five tries per login), unless
`TrustExternalMultiFactor` is on and the provider reports a sign-in with several factors (`amr`, `acr`).
A user who must still set up a second factor does that with the password sign-in.

## Out of scope

- Personal access tokens and server tokens ([ServerTokens.md](ServerTokens.md)) are not
  asked for a code; they are created by a signed-in user.

## Components

| Component | Package | Role |
| --- | --- | --- |
| `imtcrypt::CTotp` | – | RFC 6238/4226 codes, Base32, `otpauth://` links |
| `imtcrypt::CAuthenticatedEncryption` | – | AES-256-GCM |
| `imtcrypt::CRecoveryCodes` | – | generation and hashing of recovery codes |
| `imtcrypt::ISecretStore` | `ImtCoreVoce/SecretStore` | keeps the key |
| `imtauth::CMfaManagerComp` | `ImtAuthPck/MfaManager` | setup and checks |
| `imtauth::ISecondFactorLogin` | – | sign-in with a code for C++ clients (`CSimpleLoginWrapComp`) |
| `imtauthdb::CMfaCredentialDbDelegateComp` | `ImtAuthDbPck/MfaCredentialDatabaseDelegate` | table |
| `ImtAuthVoce/MfaManager` | composite | all of the above with a SQL collection |

Wiring: set the `MfaManager` reference of the `AuthorizationController`, set the exported
`SecretStore` of `ImtAuthVoce/MfaManager`, and add the operations above to the
`CommandIds` of the controller. For `ResetUserMfa` give the controller `CommandPermissions`
with a permission of the product. Without `MfaManager` nothing changes.

Tests: `Tests/MfaTest` (RFC test vectors, replay, encryption, key in the secret store,
recovery codes, setup and sign-in through the manager), `Tests/SecretStoreTest`
(`AddSecret`), `Tests/OAuthTest` (code step of the OAuth page).
