# PostgreSQL credentials and connection security

This page describes how `imtdb::CDatabaseEngineComp` and `imtdb::CDatabaseAccessSettingsComp` handle the database
password and TLS, and how to deploy a server securely. Where the password is kept is described in
[SecretStore.md](SecretStore.md).

## Password

- **No default password.** The `Password` attribute of `CDatabaseAccessSettingsComp`, `CDatabaseEngineComp` and
  `CMongoDatabaseEngineComp` is empty by default, and so are the exported `Password` (`DatabaseEngine.acc`) and
  `DefaultDatabasePassword` (`ServerSettings.acc`). Before, the defaults were `12345` and `root`.
  With an empty password the QPSQL driver passes none to `libpq`, so `libpq` uses `peer` authentication over the Unix
  socket or a password from `PGPASSFILE` / `~/.pgpass`.
- **Kept in the secret store.** With `PasswordParam` wired to a `SecretParam`, the password is the secret
  `database/password`; set it with `SecretStoreTool set database/password`. The `Password` attribute is then only read
  once to fill an empty secret.
- **Write-only in the settings page.** `CDatabaseAccessSettingsRepresentationControllerComp` does not send the password
  to the client. An empty password from the client means "unchanged"; a non-empty one replaces the stored password.
  To remove a stored password, use `SecretStoreTool` or edit the settings file.
- **Not logged.** Connection details are not written to the log when the database is created; SQL text and bind values
  are redacted (see `imtdb::RedactSqlForLog`).

The "Test" and backup buttons of the Configurator start `psql` / `pg_dump` on the local machine. They use the password
typed into the editor; if the field is empty, `libpq` falls back to `peer` authentication or `~/.pgpass`.

### Attribute renamed from `Pasword` to `Password`

The attribute of the three components was spelled `Pasword`. It is now `Password`, and so is the export of
`PreferencesDatabase.acc`. Compositions of products that set `Pasword` must be changed: an attribute that the component
does not declare is not applied, so the password would be empty.

## TLS to PostgreSQL

- If the `COF_SSL` connection flag is set (`UseSSL` attribute of `CDatabaseAccessSettingsComp`), the QPSQL connection
  uses `sslmode=require`: the channel is encrypted, but the server certificate is **not** verified.
  Before, the flag had no effect: the driver was compared with `PSQL` instead of `QPSQL`.
- To verify the server certificate, set the `ConnectOptions` attribute of `CDatabaseEngineComp`. Options are separated
  by `;` and passed to the driver as they are, after the options from the flags, so they take precedence:

```
sslmode=verify-full;sslrootcert=/etc/<PRODUCT-NAME>/db-ca.crt
```

## Recommended deployment

PostgreSQL on the same host:

- connect over the Unix socket (`HostName` = `/var/run/postgresql`) with `peer` authentication and an empty password;
- use a dedicated role (`NOSUPERUSER NOCREATEDB NOCREATEROLE`) that owns only the application database;
- create the database in advance and set `AutoCreateDatabase` to `0`;
- set `listen_addresses = ''` or `'localhost'` and `password_encryption = scram-sha-256`.

PostgreSQL on another host:

- keep the password in the secret store (`database/password`), not in the composition or the settings file;
- do not pass the password in `PGPASSWORD`, on the command line or in version control;
- set `ConnectOptions` = `sslmode=verify-full;sslrootcert=<CA file>`, use `hostssl ... scram-sha-256` in
  `pg_hba.conf`, and allow port 5432 only from the application host.

In both cases run the server under a dedicated system user and keep the settings file readable only by that user.
