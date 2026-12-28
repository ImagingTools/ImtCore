# Persistence of parameter sets in a SQLite database

An `iprm::IParamsSet` can be kept in a SQLite database: every parameter in a row of its own, as a JSON value with the
version of its JSON schema. It replaces the serialization to one XML file (`ImtCoreVoce/FileAutoPersistence`).

The serialized file has no version of the data model. The parameters are read in the order of the set, and the first
one that does not fit ends the reading, so a changed parameter class makes the whole file unreadable. In the database
each parameter is read for itself and an old value is converted step by step.

| Class | Purpose |
|---|---|
| `imtdb::CParamsSetDatabasePersistenceComp` | Component: reads the sets at the start, writes changes, reads changes of other programs |
| `imtdb::CParamsSetStore` | Tables, hierarchy, migration |
| `imtdb::IStoredParamType`, `TStoredParamType` | A type of parameters: value, version, schemas, migration steps |
| `imtdb::CreateStandardParamTypes()` | Types of the parameters of ACF and ImtCore |
| `imtbase::CJsonSchema` | Checks a value against a JSON schema |

## Use

`ImtCoreVoce/SettingsDatabasePersistence` is the composition for a product:

| Attribute | Meaning |
|---|---|
| `ParamsSets`, `SetIds` | The sets and their IDs in the database. All sets that share parameters belong to one component |
| `DefaultPath`, `LocationType`, `ApplicationInfo` | Place of the database file, as in `FileAutoPersistence` |
| `ImportPath` | XML file of the previous persistence. It is read to the first set if none of the sets is in the database. It is not changed |
| `MovedFrom`, `MovedTo` | Parameters with a new ID or in another set, see below |
| `ParameterTypes` | Additional types (`IStoredParamType`), used before the standard ones |
| `ReloadInterval` | Seconds between two checks for changes of other programs, 0: no checks |

Changes are written in the next turn of the event loop, several changes in a row in one transaction. The last ones are
written at the shutdown.

As long as the database cannot be read, nothing is written: the defaults would replace the stored values.

## Tables

`Parameters`: one row for each parameter.

| Column | Contents |
|---|---|
| `Id` | ID of the set (`SetIds`) for a set of the component, a UUID for each other row |
| `TypeId`, `TypeVersion` | Schema of the value: `Text`, 1. A set is `ParamsSet` |
| `Value` | JSON object, `NULL` for a set |
| `LastModified` | UTC |

`ParameterLinks`: the hierarchy, one row for each parameter of a set.

| Column | Contents |
|---|---|
| `ParentId`, `ParameterId` | The set and the ID of the parameter in it |
| `ChildId` | Row of the parameter |
| `Kind` | `Composition` or `Aggregation` |

## Composition and aggregation

The kind follows from the objects, nothing is configured. If a parameter object is found in several sets, it has one row:

- The first set that has it **owns** it (`Composition`). The sets are searched in the order of `ParamsSets`, the
  parameters of a set in the order of their IDs.
- Every other set **uses** it (`Aggregation`).
- A set of the component itself (`SetIds`) has no owner, other sets use it.

Example: `AdminSettings` contains the mail settings of `Settings`, the same object.

```
Settings       --Composition-->  Mail  --Composition-->  Host, Port
AdminSettings  --Aggregation-->  Mail
```

| Change of the program | Result |
|---|---|
| The owner does not have the parameter any more | The next set that has it owns it |
| A shared parameter becomes two | Both start with the shared value, the second one gets its own row |
| Two parameters become one | The value of the first one is used, the row of the second one is removed with what it owns |
| A set becomes a simple parameter | Its parameters are removed, except the ones that another set uses |

## Values and versions

The schemas are the files `Include/imtdb/Resources/ParamSchemas/<type ID>.<version>.json`. A value is checked against the
schema of its version when it is read, after every migration step and before it is written. A changed value without a new
version is not written and reported in the log.

`CJsonSchema` knows a subset of JSON Schema (draft 2020-12): `type`, `enum`, `const`, `properties`, `required`,
`additionalProperties` (`true`/`false`), `items`, `minItems`, `maxItems`, `minimum`, `maximum`, `minLength`, `maxLength`,
`pattern`. A schema with another keyword is refused, it would look like a check that does not happen.

### Change of a type

1. Add `<type ID>.<new version>.json` and its entry in `imtdb.qrc`. The schemas of the old versions stay.
2. Increase the version of the type.
3. Add the step from the previous version to `MigrateValue()`. A step converts by one version, the store calls it until the
   present version is reached.
4. Add a test of the step.

A step can also start with another type, e.g. `Number` takes over a value of `Text` 1. So a parameter can get another class.

### New type

Derive from `TStoredParamType<Interface>`, add the schema of version 1 and register the type in
`CreateStandardParamTypes()`, or implement it as a component and set it as `ParameterTypes`.

### Change of a set

| Change | What to do |
|---|---|
| New parameter | Nothing: it keeps its default and is written with it |
| Removed parameter | Nothing: its row stays, an older version of the program finds it |
| New ID or another set | `MovedFrom` = `Settings/SmtpPort`, `MovedTo` = `Settings/Mail/Port`. If a set is moved, its parameters move with it |

### Values that cannot be used

A value can be damaged, written by a newer program or select an option that does not exist any more. This concerns only its
parameter: it keeps its default, the log gets the path of the parameter and the reason, without the value. The row stays as it
is until the parameter is changed.

## Several programs

Only parameters that were changed in the program are written. Two programs with the same database keep the changes of each
other, unless they change the same parameter: then the last one wins. Changes of other programs are found with
`PRAGMA data_version` and read again.

## Secrets

Secrets are not a part of the database, they belong to the secret store (see [SecretStore](../Security/SecretStore.md)).

- A parameter with `imtcrypt::ISecretParam` or `imtcrypt::ISecretTextParam` is never written. If its value is not in a secret
  store (`SecretParam` without `SecretStore`, `ProtectedTextParam`), this is reported in the log.
- The password of the database access settings is not a property of its schema. If the settings have no `PasswordParam`, this
  is reported in the log.
- The password in a URL is removed.

A secret in an ordinary text or name parameter cannot be recognized. It has to be a `SecretParam`.

## Limits

- Lists whose elements can be changed (`IParamsManager`, `IOptionsManager`, object collections) have no type yet. They are not
  stored and reported in the log.
- A selection is stored by the ID of the option. Its options must exist when the settings are read.
- Programs that read or write the XML file themselves, e.g. the generated `SettingsConfigurator.qml`, have to be changed before a
  product uses the database.
