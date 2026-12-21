# Audit log of the organizations

The audit log keeps what happened in an organization in the database, so that its administrators can see it on the
"Audit" page of the organization editor. It has several log types; the server writes two:

| Log type | Content |
| --- | --- |
| `Application` | changes made through the organization management: the organization, its members, invitations and connections |
| `Security` | the events of the [security audit trail](../Security/SecurityAudit.md), written in addition to its JSON file |

Further log types can be written by any component: the log type is a free ID.

## Messages are never deleted

The audit log in the database is append-only: a message is inserted and is never changed or deleted, neither
automatically nor through the collection. The delegate `imtauthdb::CAuditMessageDbDelegateComp` makes no query for an
update, a removal, a reset, a rename or a change of the description; the collection refuses these operations
(`SetObjectData`, `RemoveElements`, `ResetData` and the others answer `false`). There is no retention for the table.

Other stores of the same events are not bound by this rule: the JSON file of the
[security audit trail](../Security/SecurityAudit.md) is rotated, and its oldest files are deleted (`MaxFileCount`).

## Messages

A message is an `ilog::CMessage` with the fields of the audit (`imtauth::CAuditMessage`, interface
`imtauth::IAuditMessage`):

| Field | Meaning |
| --- | --- |
| category | severity: info, warning, error, critical (`istd::IInformationProvider::InformationCategory`) |
| text, source, time | of `ilog::CMessage`; the time is stored in UTC |
| `LogType` | `Application`, `Security`, ... |
| `TenantId` | the organization; empty for a message of the server, which no organization sees |
| `EventId` | what happened, e.g. `MemberAdded`, `SignOut` |
| `ActorId` | who acted: the user object ID of the caller |
| `SubjectId` | what the event is about: the user, invitation, connection or organization |
| `ProductId` | the product of the request |
| `IsFailure` | the action failed (events of the security trail) |

Before a message is stored, the text and the fields are masked like the lines of the security trail (tokens, JWTs,
hashes) and cut: the text to 2048 characters, the other fields to 256.

### Events of the log type `Application`

Written after the action succeeded, by `TenantManagerController` and `TenantMembershipManagerController`
(`imtauth/AuditLog.h`):

| Event | When |
| --- | --- |
| `OrganizationChanged` | name, description or settings of the organization changed |
| `OrganizationActivated`, `OrganizationDeactivated` | the organization was switched on or off |
| `MemberAdded`, `MemberRemoved` | a member was added or removed |
| `MemberPermissionsChanged` | the permissions of a member changed (the new permissions are the text) |
| `OwnershipTransferred` | the owner changed (the new owner is the subject) |
| `InvitationCreated`, `InvitationResent`, `InvitationRevoked` | an invitation was sent, sent again or revoked |
| `InvitationAccepted`, `InvitationRejected` | the invited user answered |
| `ConnectionRequested`, `ConnectionApproved`, `ConnectionRejected`, `ConnectionRequestCancelled`, `ConnectionRemoved` | connections to other organizations |
| `ConnectionCodeRenewed`, `ConnectionsByCodeChanged` | the connection code |

An event is written as soon as its change is made: when a request changes several things and fails on a later step, the
changes already made are in the log. `UpdateTenant`, for example, writes `OrganizationChanged` and `OwnershipTransferred`
before it syncs the members, and each `MemberRemoved` and `MemberAdded` as the member is removed or added.

### Events of the log type `Security`

Every event of the security trail that has an organization is written, with its severity (info, warning, critical). An
event has an organization when the reporter knows it: user rights changed in an organization, sign-out, ended and
removed sessions, a reset second factor. Sign-in events have none: `SecurityAuditLog` does not write them to the
database, they are seen in the file of the trail only. An event that `SecurityAuditLog` also sends to the application
log (`ForwardToLog`) is a message without an organization there, so it is not stored a second time unless
`StoreServerMessages` is on.

## Components

| Component | Package | Description |
| --- | --- | --- |
| `AuditMessage` | `ImtAuthPck` | the message (`CAuditMessage`) |
| `AuditLog` | `ImtAuthPck` | `imtauth::IAuditLog`, which is an `ilog::IMessageConsumer`; writes the messages into a collection and reads them filtered |
| `AuditMessageDatabaseDelegate` | `ImtAuthDbPck` | the table `AuditMessages` (PostgreSQL and SQLite) |
| `AuditLog` | `ImtUserAdministrationVoce` | composition: the log with its SQL collection; set `DatabaseEngine` |

Attributes of `AuditLog` (`ImtAuthPck`):

| Attribute | Default | Description |
| --- | --- | --- |
| `AuditMessageCollection` | (required) | collection the messages are stored in |
| `EnabledParam` | on | switches the log on or off |
| `DefaultLogType` | `Application` | log type of a message given without one |
| `MinConsumedCategory` | 1 (info) | messages of a logger (as `ilog::IMessageConsumer`) below this category are not stored |
| `StoreServerMessages` | off | also store the messages without an organization |

A message without an organization (a message of the server) is not stored by default: no organization reads it, and as
no message is ever deleted, such messages would only fill the table. With `StoreServerMessages` they are stored; a
message that a logger gives to the log as `ilog::IMessageConsumer` is then stored with the default log type and without
an organization.

A message logged while the log writes, on the same thread, is not written. A failed write is reported to the log of the
component once, until a write succeeds again. So a log whose messages also go to the audit log, at once or on another
thread, does not make a loop of failed writes and their reports.

The references `AuditLog` of `TenantManagerController`, `TenantMembershipManagerController`,
`TenantCollectionDocumentService` (the organization editor: name, description, state, scope, excluded members and
invitations) and `SecurityAuditLog` are optional: without a log nothing is written, and `GetAuditMessages` answers with an error. The composition
`TenantController` exports the reference as `AuditLog`. In Puma, `PumaDatabasePostgres` and `PumaDatabaseSQLite` hold the
log, and the servers set it in `PumaServerBase` (`AuditLog`).

The table is created on the first start (`AutoCreateTable`); there is no migration of older data.

## Reading

Query `GetAuditMessages` of `Tenants.sdl`:

| Input | Description |
| --- | --- |
| `tenantId` | the organization; required |
| `logType` | required; one log type per request |
| `minCategory` | 0 all, 1 info, 2 warning, 3 error, 4 critical |
| `text` | looked for in the text, event, actor and subject, case-insensitive (ASCII letters) |
| `period` | empty for all, `Hour`, `Day`, `Week`, `Month`, `Year`: back from now |
| `offset`, `count` | paging; at most 500 per request |

The answer has the messages, the newest first, the count of all matching messages and the names of the actor and subject
when they are users. The server checks the permission of the caller in the organization:

| Permission | Log type |
| --- | --- |
| `/OrganizationManagement/Audit/View` | `Application` and every other log type except `Security` |
| `/OrganizationManagement/Audit/ViewSecurity` | `Security` |

The owner, the creator and the superuser may read both. A caller sees only the messages of the organization asked for:
the collection is filtered by the organization, and each loaded message is checked again. A failed read gives an error,
not an empty list.

## User interface

`TenantEditor` has the group "Audit" with the pages "Application log" and "Security log" (`TenantAuditLogPage`), each
shown with its permission. A page has filters for the severity, the period and a search text, and shows the messages
page by page in a table: time, severity, event, user, subject, details.

## Limitations

- The search ignores the case of ASCII letters only (`LOWER` in SQLite).
- The `id` of a message in the answer is its position, not the ID of the row.

## Tests

`Tests/SecurityAuditTest`: the message serialization, the events of the security trail in the audit log, masking and
default log type, the separation of organizations and log types on reading, a failed read, the switch, the messages of
a logger, the messages of the server left out by default, and a failed write reported once.

`Include/imtauthdb/Test` (`CAuditMessageDbDelegateTest`): the delegate inserts a message and makes no query that changes,
removes or resets messages; a `;` in the search text is kept.
