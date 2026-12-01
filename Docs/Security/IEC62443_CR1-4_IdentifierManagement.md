# IEC 62443-4-2 CR 1.4 — Identifier Management

## Requirement

> Components shall provide the capability to integrate into a system that supports the management of identifiers
> and/or directly support the management of identifiers according to IEC 62443-3-3 SR 1.4.

SR 1.4 asks for the management of identifiers by user, group, role or control system interface. An identifier names
exactly one entity, so that authentication, authorization and audit records are unambiguous.

## Identifiers in ImtCore

| Entity | Identifier | Unique | Managed by |
| --- | --- | --- | --- |
| User | Object ID (UUID, never reused) and login | Login unique **without regard to case** (this change) | User administration (`Users.sdl`, `UserCollectionDocumentService.sdl`), self-registration, LDAP, external identity providers |
| User group | Object ID (UUID) | yes; the name is a label | Group administration (`Groups.sdl`), LDAP group synchronization |
| Role | Object ID (UUID) and role ID within its product | Role ID unique in its product **without regard to case** (this change) | Role administration (`Roles.sdl`, `RoleCollectionDocumentService.sdl`) |
| Control system interface | Personal access tokens (per user, own ID, revocable), server tokens of connected products, connected products (product ID) | yes | `PersonalAccessTokens.sdl`, `docs/Security/ServerTokens.md` |
| Session | Session ID (UUID) | yes | `Sessions.sdl` |

Integration with systems that manage identifiers: LDAP / Active Directory (users are created on their first sign-in
and kept by their SID; groups mirrored, `LdapGroupSynchronization.md`) and OpenID Connect providers
(`ExternalLogin.md`). Creation, change, disabling and removal of accounts: `IEC62443_SR1-3_AccountManagement.md`.

## Case of logins and role IDs

Before this change the user administration (`UserAdd` / `UserUpdate`) compared logins exactly, so "Admin" and
"admin" could be two accounts: one could impersonate the other in lists, logs and audit records. Now every path that
gives a user its login checks it without regard to case, through `imtauth::UserIdentifiers`:

- `CUserCollectionControllerComp::FillObjectFromRepresentation` (`UserAdd`, `UserUpdate`)
- `CUserRepresentationController::FillUserInfoFromRepresentation` (`RegisterUser`)
- `CUserDocumentValidatorComp`, run when the user document service saves a user
- `CLdapAuthorizationControllerComp`, a user created at the first LDAP sign-in
- `CExternalLoginControllerComp`, a user created by an external identity provider
- `CLdapUserGroupSynchronizerComp` compared case-insensitively already

Role IDs are checked the same way within their product by `CRoleDocumentValidatorComp::CheckRoleIdUnique`, which
the role document service runs on save.

How the check works: the collection is asked for the logins equal to or beginning with the given one (`ILIKE` on
PostgreSQL, `LIKE` on SQLite, both ignore the case), and every candidate is loaded and compared, so a collection that
ignores the filter or a `_` / `%` in a login gives no wrong answer and no full scan. If the users (roles) cannot be read, or a
candidate cannot be loaded, the identifier is refused: an unreadable user may be the one that holds it.

Sign-in itself still compares the login exactly as stored.

## Not covered

- Accounts made before this change may still differ only in case. They are not found automatically (that would read
  every user); an administrator renames or removes them.
- A login of a removed user can be given to a new user. Object IDs are never reused, and audit records name the
  object ID, so the two stay apart.
- Group names are labels and may repeat; groups are identified by their object IDs.
