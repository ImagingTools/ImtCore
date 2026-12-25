# Test infrastructure shared by the products

What ImtCore gives the tests of a product (IotPlatform, Puma, ProLife, ...), so that a product does not write it again.

## Registration with CTest

`Config/CMake/ImtCoreTestRegistration.cmake` registers the tests by name, so that `ctest -L <label>` runs the same set on every platform and never starts a server program by accident. A product includes it from its test CMake file:

```cmake
include("${IMTCOREDIR}/Config/CMake/ImtCoreTestRegistration.cmake")
```

| Function | Registers |
|---|---|
| `add_tests(LABEL <label> TARGETS <target>... [TIMEOUT <seconds>] [WORKING_DIRECTORY <dir>])` | Test programs, one test per program, under the name of its target. It is defined by ACF (`Config/CMake/AcfTestRegistration.cmake`), which this file includes, so ACF and ImtCore use the same function. |
| `add_qml_tests(<name> DIRECTORY <dir> [IMPORT_DIRS <dir>...] [LABEL <label>] [TIMEOUT <seconds>])` | The Qt Quick Tests (`tst_*.qml`) of a folder, run by `ImtCoreQmlTest`. Not registered when that program is not built. |
| `add_node_test_suite(<name> DIRECTORY <dir> LABEL <label> [SERVER <target>] [TIMEOUT <seconds>])` | A Node.js suite: `npm ci` as a fixture, then `node run-tests.mjs`. Not registered without Node.js and npm. |
| `set_tests_environment()` | Nothing: it prepares the tests registered before it in the same directory for a parallel run. Each one gets its own temp folder and opens no window, and on Windows its log reaches the output of CTest instead of the debugger. |

Every test has a timeout (300 s for programs and QML tests, 1800 s for a Node.js suite unless given), so a test that hangs fails instead of blocking the run.

### Labels

| Label | Meaning |
|---|---|
| `unit` | In process, no services. |
| `database` | Needs PostgreSQL (`TEST_PG_*`, see below). |
| `api` | Test suites against a running server; they need PostgreSQL and Node.js. |
| `qml` | Qt Quick Tests of the QML screens; they need the built `ImtCoreQmlTest`. |

```bash
ctest --test-dir build -L unit
ctest --test-dir build -L "database|api"
ctest --test-dir build -L unit --output-junit unit.xml
```

### Tests of ImtCore

ImtCore registers its own tests the same way, in `Config/CMake/ImtCoreTests.cmake`: `add_tests` stands next to the `add_subdirectory` of the test. A test without this line is built but never run. The pull request build (`.github/workflows/github-build.yml`) runs `ctest -L "unit|qml"` on Windows and Linux.

When the build or a test fails, `Build/CI/describe_failure.py` finds the errors in the build log and in the JUnit report. The workflow puts them into the summary of the run and posts them as a comment of the pull request. The next build collapses the older comments.

## Doubles for the unit tests

`imttest` also holds components that stand in for a database or a collection, so a unit test needs neither a server nor a store. They are `CSim*`, wired as simulated components (`icomp::TSimComponentWrap`).

- **`imttest::CSimDatabaseEngineComp`** is an `imtdb::IDatabaseEngine` without a server. It records every query and answers the ones that contain the text of a rule (`AddRule`) with the rows of that rule from an in-memory SQLite connection.
- **`imttest::CSimTransactionManagerComp`** is an `imtbase::ITransactionManager` that counts the started, cancelled and ended transactions.
- **`imttest::CSimObjectCollectionComp`** is an in-memory object collection that applies the complex filter of a selection like the database delegates do (equality, AND and OR), counts the saves and can fail its iterator. A product derives from it and overrides `GetFieldValue` for the fields of its objects, as `iottest::CSimDocumentCollectionComp` does.

## Node.js test kit

`Tests/NodeTestKit` (package `imtcore-node-testkit`) starts a product's server for the Node.js tests and runs them against it. A product loads it from the ImtCore checkout named by the environment variable `IMTCOREDIR` (`import(<IMTCOREDIR>/Tests/NodeTestKit/index.mjs)` in its `run-tests.mjs`), so it holds no path to the kit and no copy of it. The kit has no packages of its own: it uses the `pg` and `newman` that the product installed. The CTest registration sets `IMTCOREDIR` for the suite.

- **`TestServer`** drops the test database (only a name ending with `_test`), removes the files a previous run left, starts the simulated services (`sims`), the `services` of the suite and the server, waits until it answers on the test database, and stops them again, the server first. `Log`, `IsPortOpen` and `FindProgram` serve the runners that start more programs.
- **`RunApiSuite(import.meta.url)`** runs a whole API suite: `TestServer`, then a newman collection and Node scripts, with JUnit reports in `results`. The `run-tests.mjs` of a suite is these two lines.

Everything product-specific is in the `suite.json` of the suite: the server program and its bin search folders, ports, the settings folder (company and product), the readiness request, the sims (a sim with more ports lists them under `otherPorts` and gets each as `--<name>-port`), the database (name, environment prefix, defaults) and the newman collection. `IotPlatform/Tests/ServerApiPostman` is the reference; a suite with more steps than the API run (a GUI suite, for example) uses `TestServer` directly and adds its own around it. A service the server depends on, such as the authorization server of the product, is an entry under `services` with the same fields as `server` (`name` is the executable, `binSearchFolders` may use `${ENV}` variables, and a folder with an unset variable is skipped), an optional `database.name` (it has to end with `_test`, and the service has its own database on the PostgreSQL server of the suite) and a `readiness` whose `path` may be left out: the service is then ready when it accepts connections. Services start in their order before the server; the executable is found like the server's, or given with `--service-bin <name>=<path>`; their output goes to `results/<name>-stdout.log` and `-stderr.log`. A service may have a `setup` step, or a list of steps run in order (`name`, and `file` of the suite or `kit` of `Tests/NodeTestKit/setup`; `arguments` are passed as `--<name> <value>`), a Node script run once the service is ready and its database migrated; it gets `--http` of the service, `--env` with the newman environment and `--out`, and writes there `{ "environment": { <name>: <value> } }`, the environment variables of the servers started after it. The kit has the setup step `puma-server-token.mjs` for the authorization server Puma: it creates the superuser of the collection environment, a role that may only view users, groups and roles, a user `--user` with it and a token of that user, passed as the environment variable `--env-name`, which the test composition reads with `ImtTestPck/EnvironmentIdParam`. Puma serves the server of a product only with a server token, which a server gets after it has registered itself and been authorized. The step `authorize-server.mjs` does that as an administrator would: it creates the superuser if no step did, authorizes the servers of the product (`--client`, by default `productId` of the collection environment) with every permission the receiver offers and waits until they have their token. `--receiver <product>` (default `Puma`) points it at another product server that takes server tokens, such as Geodex, and `--http` at its URL when the step is not listed under the receiver. The server to authorize has to run already, so the step is listed under the `setup` of that program: `server` may have `setup` steps too, run once it is ready. A step with `"for": "<program>"` passes its variables to that server or service only (the name is that of its `name` in `suite.json`), not to all the programs started after it. The test composition of a product server gives it a secret store (`ImtCoreVoce/ServerSecretStore`) and a short poll interval; the secrets file belongs to the `runFiles` of the program. A sim of the suite is a script listed under `file`; a sim of the kit is listed under `kit` and found in `Tests/NodeTestKit/sims`:

A suite keeps no passwords. A variable of its collection environment with `"type": "secret"` and an empty value gets a random value for each run: the runner writes the environment of the run to `results/environment.run.json`, and the setup steps and newman read that file, so `{{suPassword}}` and the like are new on every run and never in the sources. The password of the test database is not in `suite.json` either: it comes from `TEST_PG_PASSWORD`, or from the persisted settings of the server.

- **`sim-smtp.mjs`** is an SMTP server over implicit TLS (a self-signed test certificate made at every start, so the repository holds no key, and the `SmtpClient` of a test server sets `VerifyServerCertificate` to false; any login) that keeps the messages it receives. The HTTP port lists them decoded (`GET /sim/messages?to=<address>`) and forgets them (`DELETE /sim/messages`); the SMTP port is given as `otherPorts.smtp`.

`add_node_test_suite` registers a suite with CTest.

## Permission consistency test

`imtpermtest::CPermissionConsistencyTestBase` (library `imtpermtest`, built with `BUILD_TESTING`) checks that the permissions of a product agree with everything that names them, following `Docs/Permissions-Rules.en.md`. The feature tree is filled by the product (`FillProduct`); the compositions, SQL migrations, QML and C++ sources and translation files are read from the source tree at run time, so the test follows every change without being edited. Nine checks run:

- composition permission values are full paths, name nodes of the tree, and header permissions name leaves;
- every permission a migration stores, after the later migrations converted it, is a leaf;
- every permission literal of the sources names a node of the tree;
- requirements name nodes, a view right never requires an edit right, and an Edit group requires the View of its area;
- every area with an Edit group has a `ViewPage`;
- the commands declared with an empty permission list are exactly the allowlisted ones;
- every request handler gets a permission provider and a permission checker;
- every feature name and description has a finished translation.

A product derives from the class, adds `Q_OBJECT` and `I_ADD_TEST`, and implements `CreateConfiguration`: the root of its source tree, its `FillProduct`, the folders to read, and the allowlists with a reason for each entry. An allowlist entry that no longer applies fails the test, so the lists cannot go stale. `IotPlatform/Tests/PermissionConsistencyTest` is the reference.

## Test databases

`imttest` (library) and `ImtTestPck` (package) hold the parts that every test with a PostgreSQL database needs. Both need ImtCore configured with `BUILD_TESTING=ON`.

- **`ImtTestPck/EnvironmentDatabaseSettings`** (`imttest::CEnvironmentDatabaseSettingsComp`) takes the values of another settings component (attribute `DefaultSettings`) and overrides them field by field with `<prefix>_HOST`, `<prefix>_PORT`, `<prefix>_USER` and `<prefix>_PASSWORD` (attribute `EnvironmentPrefix`, default `TEST_PG`). The settings are not registered as serializable, so a value of the environment is never persisted. A database whose name does not end with `_test` stops the program before a connection is opened.
- **`imttest::CTestDatabaseTools::DropDatabase`** drops a test database through the maintenance database `postgres` and closes the connections left to it. It refuses a name that does not end with `_test`.

A test that recreates its database on every run drops it first, lets the production migration logic create and migrate it, and drops it again at the end.

The database tests of ImtCore itself (`Tests/ObjectCollectionTest`) still hold their database and credentials in their compositions; they are not switched to these components yet.
