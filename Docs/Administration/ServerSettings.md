# Settings of a server in the Settings window

The superuser of a server changes the settings that apply to all users of the server in the Settings window of the
client, page `Server`. Each server changes only its own settings. The other settings of the server
(database, ports, SSL, log, password policy, the folder of the backups) are left to the configurator of the server.

## What a product offers

A product lists in its composition the groups of its settings (sections) that may be changed this way:

| Product | Sections |
| --- | --- |
| Puma | LDAP, SMTP, Backup (schedule only), Sessions, Server Tokens |
| ProLife | Backup (schedule only) |

ProLife sends mails only to send a license transfer request to the support address; its SMTP server and the support
address are set in the configurator together.

The sections are a parameter set `AdminSettings` of the settings of the product (`PumaSettings.acc`,
`ProLifeServerSettings.acc`). It holds the same parameter objects as the settings, so a change is stored in the settings
file and is seen by the components that read the settings, without a restart.

## API

`Sdl/imtbase/1.0/ServerSettings.sdl`:

| Request | Description |
| --- | --- |
| `GetServerSettings: ParamsSet!` | The sections; each parameter is a section, its `data` the section as `ParamsSet` JSON. |
| `SetServerSettings(input: { sectionId, data })` | Changes one section; `data` is the section as given by `GetServerSettings`. |
| `SendTestMail(input: { recipient })` | Hands a test mail with the saved SMTP settings to the mail client. `ok` means it was taken, not delivered: the delivery is written to the log. |

Only the superuser (`IUserInfo::IsAdmin`) may use them; any other caller, also an administrator of an organization or a
request without a user, is refused.

A refused change answers with the reason and the path of the parameter, in the language of the caller, for example
`Sessions / Session lifetime (s): 0 is out of the allowed limits 1...31536000`. Nothing of the section is changed then.

## Composition

`ServerSettingsAdministration` (`ImtGraphQlVoce`) holds the GraphQL controller (`ServerSettingsController`,
`ImtServerGqlPck`), the representation of the sections and the audit of the settings file (`SettingsAudit`). A product
adds it to the request handlers of its server:

| Attribute | Description |
| --- | --- |
| `AdminSettings` | The sections that may be changed. |
| `AuditedSettings` | The whole settings of the server, for the audit of changes of the settings file. |
| `SecurityAuditLog` | Security audit trail. |
| `SmtpClient` | Client for `SendTestMail`; without it the request is refused. |
| `TranslationManager` | Translations of the names of the parameters. |

`ServerSettingsController` waits `ApplyTimeout` milliseconds (10 s) for the main thread; then it answers that the server
is busy and does not change anything.

## How a change is made

1. The whole section is checked (`imtserverapp::IJsonRepresentationValidator`): every parameter must be known, readable
   and in its limits. A parameter that the section does not allow to edit is left as it is.
2. The section is changed in the main thread of the server, where its components observe the settings, in one change
   group: its observers, such as the store of the settings file, get one notification.
3. If a parameter still cannot be changed (for example a secret store refuses the password), the parameters changed
   before it are restored.

The representation of a parameter set (`ParamSetRepresentationController`) refuses unknown parameters when
`RefuseUnknownParams` is set. The server settings and the settings of a user (`UserSettingsRepresentation`) use it; other
uses, such as the filters of collections, keep ignoring them.

## Secrets

A password of the server settings, such as the SMTP password, is a `SecretParam` for the client: the server only tells
whether it is set (`isSet`) and never gives its value. An empty text keeps the password, another text replaces it.
`SecretParamRepresentationController` gives this representation; `PasswordParamRepresentationController`, which gives
the value, stays for local tools like the configurator. `TextParamRepresentationController` never takes a secret, so the
order of the controllers in a composition cannot give a password as plain text.

## Threads

The request threads read some settings while the main thread changes them (SMTP when a mail is sent, the session
lifetimes on each sign-in). The text parameters of these sections are `ThreadSafeTextParam` (`ImtCorePck`, stored like
`TextParam`), the numbers `TextStoredNumericParam`, which locks its value, the switches `ThreadSafeEnableableParam`
(`ImtCorePck`, stored like `EnableableParam`), the selections `ThreadSafeSelectionParam` (`ImtCorePck`, stored like
`SelectionParam`). The schedule of the backup is read by the timer of the main thread.

## Audit

A change is reported as `ConfigurationChanged` with the superuser as actor, the section as subject and the IDs of the
changed parameters, never their values (see [SecurityAudit.md](../Security/SecurityAudit.md)). `SettingsAudit` reports
changes of the settings file, e.g. by the configurator while the server runs, and leaves out the changes the controller
reports, so one change is one event.

`SettingsAudit` observes the settings only while it exists, and it is created with `ServerSettingsAdministration`. A
product creates the composite at the start of the server (flag "auto instance", `Flags="1"` in the ACC): otherwise the
composite and its audit are created at the first request of the settings, and the changes before it are not reported.
The audit compares the settings with their state when the event loop starts, since the settings described by a schema
are read only then.

With `SettingsFilePath` (relative to `DataLocation`) the audit keeps the state of the settings next to the settings file,
in `<name>.audit.json`: a SHA-256 digest of each group, never a value (a secret of a secret store is serialized empty).
At the start it compares the settings with this state and reports the groups changed while the server did not run, e.g.
by the configurator or by Agentino, as `Changed while the application did not run: ...` without an actor. A state file
that cannot be read is reported with the outcome failure and written again; a missing one (the first run, or a deleted
file) is no event. The state follows every change, also one reported by the controller.

| Attribute | Description |
| --- | --- |
| `SettingsFilePath` | The settings file of the server, e.g. `Puma/Puma Server/PumaServerSettings.xml`. Empty: the changes while the server does not run are not reported. |
| `DataLocation` | Folder a relative `SettingsFilePath` is relative to, e.g. the company data folder. |

The settings file is reloaded when it is changed while the server runs (`AutoReload` of the file persistence).

## Client

- `GqlBasedServerSettingsController` (`imtguigql`) reads the sections after the sign-in of the superuser and sends only
  the changed sections. Before it turns `Server Tokens` on, it asks for a confirmation.
- `ApplicationMain` shows the page `Server` only when the server answered `GetServerSettings`, and removes
  it after the sign-out. The page `General` is removed while the server is not connected.
- `SecretParamEditor` edits a `SecretParam`; `TestMailPanel` adds the sending of a test mail as the last rows of the SMTP group (`registerPageExtension("Server/SmtpServer", ...)`).
- A page controller may implement `saveParamData(json, changedIds, callback)`: it changes its model only after the
  server accepted the change, and calls `callback(ok, errorMessage)`. The Settings window keeps a refused page changed,
  shows the reason and keeps `Apply` enabled. Controllers with only `saveParam()` work as before.
- The client takes the superuser flag from the server (`AuthorizationPayload.isSuperuser`, `UserSession.isSuperuser`
  on a restored session), not from the login name.

## Known limitations

- `AutoReload` needs the fix of `ifile::CAutoPersistenceComp` in ACF: without it the settings file is not watched any
  more once the server has saved it.
- A file saved by a process that read a settings file of ACF before version 6447 cannot be read again
  (`ilog::CTracingConfigurationComp`, fixed in the same ACF change).
- Other open Settings windows are not told about a change; the Settings window reads the settings each time it is
  opened, and again when the language changes while it is open (pages with unsaved changes keep them).
- The administration widget of `AuthClientSdk` gets no superuser flag (its login data are binary-stable), so
  `AdministrationUi` still takes the login `su` as the superuser.

## Tests

`Tests/ServerSettingsTest`: the check before a change and the path in the refusal, the restore after a failed change,
unknown parameters and sections, secrets, the access of the superuser only, one notification and one audit event, the
change in the main thread and the refusal when the main thread is busy.
