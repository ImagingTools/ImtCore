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
- `CUserControllerComp::OnCreateSuperuser`, when the system administrator is first created
- `CUserDocumentValidatorComp`, run when the user document service saves a user
- `CLdapAuthorizationControllerComp`, a user created at the first LDAP sign-in, and an LDAP user whose login is
  updated at sign-in (found by its SID, signed in with another login format): if the new login belongs to another
  account in any case, or the users cannot be read, the sign-in is refused instead of renaming the user
- `CExternalLoginControllerComp`, a user created by an external identity provider
- `CLdapUserGroupSynchronizerComp` compared case-insensitively already

Role IDs are checked within their product and tenant by `CRoleDocumentValidatorComp::CheckRoleIdUnique`. The role
controllers, role document service and automatic creation of LDAP system roles all use this check.

How the check works: the database does not compare the case itself, because its rules differ from each other and
from the comparison here. SQLite `LIKE` ignores the case of ASCII letters only ("Админ" / "админ"), and PostgreSQL
`ILIKE` takes a backslash as an escape ("DOMAIN\Admin"). Instead every revision of a user stores the key of its login
in the column `LoginKey`, and every revision of a role the key of its role ID in `RoleIdKey`
(`imtauthdb::IdentifierKeyColumn`, written by `CUserDatabaseDelegateComp` and `CRoleDatabaseDelegateComp`). The key is
the identifier case folded by `imtauth::UserIdentifiers::CreateIdentifierKey` (case folding, not lower case: "ΣΊΣΥΦΟΣ"
and "σίσυφος" are one identifier). The check selects the rows with an equal key or an exactly matching identifier, then verifies every candidate. The exact spelling also covers
collections without the key column. If the users (roles) cannot be read, or a candidate cannot be loaded, the identifier is refused: an
unreadable user may be the one that holds it.

The owning database creates the key columns and backfills existing revisions when the delegates open their tables.
An unreadable document keeps a null key and is reported in the log. Startup also reports existing conflicts by count,
without logging the identifiers.

On PostgreSQL and SQLite, database triggers enforce uniqueness whenever a revision becomes active, including on
restore. SQLite serializes writers. The PostgreSQL trigger locks a database row in the same transaction before
checking for a conflict. An existing collision must be resolved by renaming or deleting an entry before another
active revision can reuse that identifier.

ProLife's PostgreSQL foreign tables refresh only their local column definitions. Deploy Puma first so the physical
tables already have the new columns and triggers when ProLife opens them.

Sign-in itself still compares the login exactly as stored.

## Not covered

- Accounts or roles made before this change may still differ only in case. Their number is logged at start; an
  administrator renames or removes them. Until then the check refuses both spellings for any other account.
- The database-level write guard is available on PostgreSQL and SQLite. Other collection backends use the application validators.
- `CreateIdentifierKey` defines the stored keys: changing it needs a migration of `LoginKey` and `RoleIdKey`.
- A login of a removed user can be given to a new user. Object IDs are never reused, and audit records name the
  object ID, so the two stay apart.
- Group names are labels and may repeat; groups are identified by their object IDs.
