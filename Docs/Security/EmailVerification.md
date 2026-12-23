# E-mail Verification, Recovery Codes and Sessions

An e-mail names one account: the user signs in with it, restores the password through it, and an external
sign-in (see [ExternalLogin.md](ExternalLogin.md)) links to the user with the same e-mail. So the server only
trusts an e-mail that its owner has proven, or that an administrator has set.

## Who sets an e-mail

| Path | Trusted without a code |
|---|---|
| Self-registration (`RegisterUser` without an administrator) | No: the account is created only after `ConfirmRegistration` |
| Profile of the user himself (`SetProfile`) | No: the new e-mail is set only after `ConfirmEmailChange` |
| Administrator: user editor, `UserAdd`/`UserUpdate`, `RegisterUser`, `SetProfile` of another user | Yes |
| External sign-in with `AllowRegistration` | Yes: the provider has verified the e-mail |

E-mails are unique without regard to case (`MailKey` column, see `imtauth::UserIdentifiers`).

## Self-registration

`CUserControllerComp::OnRegisterUser` checks the login, the password policy and the form, then keeps the account
in memory and answers with a `registrationId` instead of an `id`. The answer is the same whether or not the
e-mail is in use, so the sign-up does not tell which e-mails have accounts:

- a free e-mail gets a code (`RegistrationMail/RegistrationCodeSender`);
- an e-mail in use gets a notice that somebody tried to register with it (`RegistrationMail/RegistrationNoticeSender`),
  and no code; `ConfirmRegistration` for it always answers "The code is wrong or expired".

`ConfirmRegistration(registrationId, code)` consumes the code, checks the login and the e-mail again and stores the
account. A new registration with the same e-mail replaces the previous one. Waiting accounts are dropped after
30 minutes, and with a restart of the server.

| Attribute of `UserController` | Default | Description |
|---|---|---|
| `RequireRegistrationConfirmation` | `true` | Exported by `UsersPage` with the same ID. A product without e-mail can switch it off; then the account is created at once, as before |
| `RegistrationCodeSender`, `RegistrationNoticeSender` | `RegistrationMail` | The letters; `RegistrationMail` needs `SmtpClient` and `SmtpFromParam` |

## Change of the e-mail in the profile

`CProfileControllerComp::OnSetProfile` stores the name at once. A new e-mail of the user himself is not stored:
a code goes to the new address, and the answer has `emailConfirmationRequired`. `ConfirmEmailChange(id, code)` by
the same user sets it. An e-mail in use gets the same answer and no code. Attribute `RequireEmailChangeConfirmation`
(default `true`, exported by `ProfileController`); the composite has its own `UserVerificationController` (codes
valid for 10 minutes) and `EmailChangeCodeSender`, and needs `SmtpClient`, `SmtpFromParam` and
`UserVerificationCollection`.

## Codes

`CUserVerificationControllerComp` makes the codes of the password recovery, the registration and the e-mail change:

- six digits from `QRandomGenerator::system()`, the cryptographically secure source;
- five wrong codes end a code;
- per account (or e-mail of a registration) and `LimitWindow` (default 3600 s): at most `MaxCodesPerWindow` (5) codes and
  `MaxFailedAttemptsPerWindow` (10) wrong codes, whatever code they were entered for. A new code does not reset them;
- when a limit is reached no code is sent; the answer of `SendEmailCode` stays the same, the server logs it.

The letters carry only the code: nothing the user can write (such as his name) goes into a letter that the
server sends to an address somebody else may own.

The request rate limiter (`RequestRateLimiting.md`) counts `ConfirmRegistration` and `ConfirmEmailChange` as
sensitive operations. It is off by default; the limits above do not depend on it.

## Sessions after a new password

A new password closes the other sessions of the user (`imtauth::UserSessions::RemoveUserSessions`):

- `ChangePassword` by the user with his old password keeps the session it was sent in;
- the recovery with a code, and a reset by an administrator, close all sessions of the user;
- the user editor (`CUserCollectionDocumentServiceComp`) closes them when the document with the new password is saved.

The components need `SessionCollection`. A product server checks every session at the authorization server, so a
closed session ends there as well.

## SMTP

| Setting | Client attribute | Meaning |
| --- | --- | --- |
| `Encryption` | `EncryptionParam` | `Tls` (default): TLS from the start of the connection, usually port 465. `StartTls`: STARTTLS, usually port 587 or 25. If the server refuses STARTTLS, the sending fails; nothing is sent unencrypted. |
| `Sender` | `SenderParam` | Sender of a message that has none. If empty, the username is the sender. |

The client also takes the option IDs `ssl` (as `Tls`), `startTls` (as `StartTls`) and `none` (no encryption, only for
a relay without sign-in) of a product with its own selection. A message with any other ID is not sent.

The sign-in is left out when the username is empty, so a mail relay without sign-in needs the sender setting.
A product that sets the sender of its messages (`SmtpFromParam`) connects it to `SmtpSenderParam`; connected to the
username, the messages have a sender already and the setting has no effect on them.

`CSmtpClientComp` checks the certificate and the host name of the server (`VerifyServerCertificate`, default `true`).
The host must be the name in the certificate: with a shared mail host this is the name of the provider's server,
not an alias of the own domain. Switch the check off only for a test server with a self-signed certificate.
