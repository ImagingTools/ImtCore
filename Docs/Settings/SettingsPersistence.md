# Persistence of parameter sets in a SQLite file

`imtdb::CSqliteParamsSetPersistenceComp` (`ImtDatabasePck/SqliteParamsSetPersistence`) loads and saves an
`iprm::IParamsSet` as a SQLite file: every parameter in a row of its own, as a JSON value with the version of its JSON schema.
It is an `ifile::IFilePersistence` as the XML serializers of ACF and takes their place.

An XML file has no version of the data model. The parameters are read in the order of the set, and the first one that does
not fit ends the reading, so a changed parameter class makes the rest of the file unreadable. In the SQLite file each
parameter is read for itself and an old value is converted step by step.

| Class | Purpose |
|---|---|
| `imtdb::CSqliteParamsSetPersistenceComp` | `LoadFromFile()` and `SaveToFile()`. It has no state |
| `imtdb::CParamsSetHierarchy` | Composition and aggregation of the parameters of a set |
| `imtdb::CStoredParamsSet`, `CStoredParamValue` | The set as it is stored: values and links, conversion of a value |
| `imtdb::CParamsSetSqliteFile` | Reads and writes the tables |
| `imtdb::IStoredParamType`, `TStoredParamType` | A type of parameters: value, version, schemas, conversion steps |
| `imtdb::CStoredParamTypes`, `CStandardParamTypes` | The known types, the ones of the parameters of ACF and ImtCore |
| `imtbase::CJsonSchema` | Checks a value against a JSON schema |

## Use

The persistence only loads and saves. When this is done is decided by its user, usually `FilePck/AutoPersistence`: at the
start, on changes, at the shutdown and when the file is changed by another program.

`ImtCoreVoce/SqliteAutoPersistence` is `ImtCoreVoce/FileAutoPersistence` with this persistence. It exports the same
attributes, and these ones:

| Attribute | Meaning |
|---|---|
| `MovedFrom`, `MovedTo` | Parameters with a new ID or in another set, see below |
| `ParameterTypes` | Additional types (`IStoredParamType`), used before the standard ones |

One file has one parameter set. If sets share parameters, they are put into one set (`BasePck/ComposedParamsSet`), so the
shared parameters are stored once.

## Tables

`Parameters`: one row for each parameter.

| Column | Contents |
|---|---|
| `Id` | Path of the parameter in the set that owns it, e.g. `/Mail/Port`. The stored set itself is `/` |
| `TypeId`, `TypeVersion` | Schema of the value: `Text`, 1. A set is `ParamsSet` |
| `Value` | JSON object, `NULL` for a set |

`ParameterLinks`: the hierarchy, one row for each parameter of a set.

| Column | Contents |
|---|---|
| `ParentId`, `ParameterId` | The set and the ID of the parameter in it |
| `ChildId` | Row of the parameter |
| `Kind` | `Composition` or `Aggregation` |

`PRAGMA user_version` is the version of the tables. A file with another one is not loaded.

`SaveToFile()` writes the whole set in one transaction. The file has nothing else then: values of parameters that the program
does not have are not kept.

## Composition and aggregation

The kind follows from the objects, nothing is configured. If a parameter object is found at several places, it has one row:

- The first set that has it **owns** it (`Composition`). The parameters of a set are searched in the order of their IDs.
- Every other set **uses** it (`Aggregation`).

Example: the sets `Admin` and `Settings` contain the same mail settings.

```
/          --Composition-->  /Admin       --Composition-->  /Admin/Mail  --Composition-->  /Admin/Mail/Host
/          --Composition-->  /Settings    --Aggregation-->  /Admin/Mail
```

A parameter is found by the links, not by its path. So these changes of a program keep the values:

| Change of the program | Result |
|---|---|
| The owner does not have the parameter any more | The next set that has it takes the value and owns it |
| A shared parameter becomes two | Both take the shared value |
| Two parameters become one | It takes the value of the first one |

## Values and versions

The schemas are the files `Include/imtdb/Resources/ParamSchemas/<type ID>.<version>.json`. A value is checked against the
schema of its version when it is loaded, after every conversion step and before it is saved. A changed value without a new
version is not saved and reported in the log.

`CJsonSchema` knows a subset of JSON Schema (draft 2020-12): `type`, `enum`, `const`, `properties`, `required`,
`additionalProperties` (`true`/`false`), `items`, `minItems`, `maxItems`, `minimum`, `maximum`, `minLength`, `maxLength`,
`pattern`. A schema with another keyword is refused, it would look like a check that does not happen.

### Change of a type

1. Add `<type ID>.<new version>.json` and its entry in `imtdb.qrc`. The schemas of the old versions stay.
2. Increase the version of the type.
3. Add the step from the previous version to `MigrateValue()`. A step converts by one version, it is called until the present
   version is reached.
4. Add a test of the step.

A step can also start with another type, e.g. `Number` takes over a value of `Text` 1. So a parameter can get another class.

### New type

Derive from `TStoredParamType<Interface>`, add the schema of version 1 and add the type in the
constructor of `CStandardParamTypes`, or implement it as a component and set it as `ParameterTypes`.

### Change of a set

| Change | What to do |
|---|---|
| New parameter | Nothing: it keeps its default |
| Removed parameter | Nothing: its value is ignored and not in the file any more after the next saving |
| New ID or another set | `MovedFrom` = `/SmtpPort`, `MovedTo` = `/Mail/Port`. If a set is moved, its parameters move with it |

### Values that cannot be used

A value can be damaged, saved by a newer program or select an option that does not exist any more. This concerns only its
parameter: it keeps its default, the log gets the path of the parameter and the reason, without the value. The file is not
changed by this. The next saving replaces the value.

If the file itself cannot be read, `LoadFromFile()` fails and no parameter is changed.

## Secrets

Secrets are not a part of the file, they belong to the secret store (see [SecretStore](../Security/SecretStore.md)).

- A parameter with `imtcrypt::ISecretParam` or `imtcrypt::ISecretTextParam` is never written. If its value is not in a secret
  store (`SecretParam` without `SecretStore`, `ProtectedTextParam`), this is reported in the log.
- The password of the database access settings is not a property of its schema. If the settings have no `PasswordParam`, this
  is reported in the log.
- The password in a URL is removed.

A secret in an ordinary text or name parameter cannot be recognized. It has to be a `SecretParam`.

## Limits

- Lists whose elements can be changed (`IParamsManager`, `IOptionsManager`, object collections) have no type yet. They are not
  stored and reported in the log.
- A selection is stored by the ID of the option. Its options must exist when the settings are loaded.
- The settings of an XML file are not taken over. A product that changes from `FileAutoPersistence` has to load its XML file
  once.
- Programs that read or write the XML file themselves, e.g. the generated `SettingsConfigurator.qml`, have to be changed before a
  product uses the SQLite file.
