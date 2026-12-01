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

## Setup

The setup needs login and password, not a session, so an administrator who must use a
second factor can set it up before the first sign-in.

| Operation | Input | Result |
| --- | --- | --- |
| `BeginMfaEnrollment` | login, password | secret (Base32) and `otpauth://` link |
| `CompleteMfaEnrollment` | login, password, code from the app | 10 recovery codes, shown once |
| `RegenerateMfaRecoveryCodes` | login, password, current code | 10 new recovery codes; the old ones stop working |
| `DisableMfa` | login, password, current code | second factor removed; refused if the account must have one |
| `GetMfaStatus` | session | enrolled, required, recovery codes left, setup time |
| `ResetUserMfa` | user object ID, administrator session | second factor of another user removed |

- A started setup is kept in memory for 10 minutes. A user who already has a second factor
  cannot start a new setup; the old one must be removed first.
- Completing a setup only inserts a new row; it never replaces a second factor. A setup
  started before another one was completed (another tab, another server) fails and is
  dropped, and so does a completion while the table cannot be read.
- Login and password of these operations go through the same lockout as the sign-in. A
  wrong code in `CompleteMfaEnrollment` counts as a failed attempt too; a setup that is
  missing, expired or cannot be stored does not.
- `ResetUserMfa` needs a sign-in session of an administrator: `IUserInfo::IsAdmin()` of the
  user record stored for the session's user, not of the context; a personal access token is
  not enough. The user administration shows it as
  "Two-factor authentication: Reset" (`UserGeneralEditor.qml`).

The QML client shows the secret and the `otpauth://` link as text in
`MfaEnrollmentDialog.qml`, to be typed or pasted into the app. There is no QR code yet.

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
- The key is 32 random bytes in a key file (`imtcrypt::CSecretKeyFileComp`), created on
  first use with owner-only permissions. The creation holds a lock file (`<key file>.lock`)
  and checks again under it, so servers starting together use one key. A damaged key file
  is reported and never replaced.
  **Back up the key file with the database**: without it no stored second factor works,
  and every user must be reset by an administrator.
- Recovery codes are stored as PBKDF2-SHA256 hashes (20000 iterations, own salt each).
  A used code is removed.
- The last accepted time step is stored, so a code cannot be used twice.
- The row has a `Revision`. A used code or recovery code is written with
  `UPDATE ... WHERE "Revision" = <read revision>` (`imtauth::IMfaCredentialPersistence`), so
  of two requests with the same code only one succeeds; the other is rejected.

## Failure behaviour

- No key, or the second factor cannot be read or saved while a code is checked: the
  sign-in is refused (`VR_UNAVAILABLE`), never let through.
- A failed read of the `MfaCredentials` table is not taken for "no second factor": after
  `GetObjectData` finds nothing, the IDs of the table are selected with an error log; an
  error, or a row under the user's ID that cannot be read, refuses the sign-in. An entry stored under the ID that belongs to another user
  counts as a failed read too; the administrator reset removes it.

## Out of scope

- Sign-in through an external identity provider (OIDC, see [ExternalLogin.md](ExternalLogin.md))
  relies on the provider's own second factor.
- Personal access tokens and server tokens ([ServerTokens.md](ServerTokens.md)) are not
  asked for a code; they are created by a signed-in user.

## Components

| Component | Package | Role |
| --- | --- | --- |
| `imtcrypt::CTotp` | – | RFC 6238/4226 codes, Base32, `otpauth://` links |
| `imtcrypt::CAuthenticatedEncryption` | – | AES-256-GCM |
| `imtcrypt::CRecoveryCodes` | – | generation and hashing of recovery codes |
| `imtcrypt::CSecretKeyFileComp` | `ImtCryptPck/SecretKeyFile` | key file |
| `imtauth::CMfaManagerComp` | `ImtAuthPck/MfaManager` | setup and checks |
| `imtauthdb::CMfaCredentialDbDelegateComp` | `ImtAuthDbPck/MfaCredentialDatabaseDelegate` | table |
| `ImtAuthVoce/MfaManager` | composite | all of the above with a SQL collection |

Wiring: set the `MfaManager` reference of the `AuthorizationController` and add the
operations above to its `CommandIds`. Without `MfaManager` nothing changes.

Tests: `Tests/MfaTest` (RFC test vectors, replay, encryption, key file, recovery codes,
setup and sign-in through the manager).
