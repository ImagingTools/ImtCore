# JQML versions in the web build

`Tools/JQML` holds the web compilers. Products that build their web client with `jq_compile_web`
(`Config/CMake/WebCompiler.cmake`) use one of two versions:

| Version | Folder | Notes |
|---|---|---|
| v4 | `Tools/JQML/v4` | default |
| v5 | `Tools/JQML/v5` | developed here |

## Choosing the version

The version that the product serves at `<ProductName>/Views/html/index.html` is the first of:

1. the CMake cache variable `JQML_VERSION` (`v4`, `v5`; empty by default);
2. the environment variable `JQML_VERSION`;
3. the product's own default, `jqmlversion`, set before `jq_compile_web`;
4. `v4`.

```
cmake -DJQML_VERSION=v5 <build dir>    # this build only
cmake -DJQML_VERSION= <build dir>      # back to the product's default
```

A product picks its default in the CMake file that calls `jq_compile_web`, for example ProLife:

```
set(jqmlversion "v5")
```

The configure log names the result: `JQML v5 for prolifeqml`.

## Building all versions

When all versions are on, the other version is built too and put in the same resource. The switch is
the first of: the CMake cache variable `JQML_WEB_ALL_VERSIONS` (`ON`, `OFF`; empty by default), the
environment variable `JQML_WEB_ALL_VERSIONS`, the product's `jqmlallversions`, `OFF`. ProLife sets
`jqmlallversions` to `ON`.

| Address | Version |
|---|---|
| `<ProductName>/Views/html/index.html` | the selected version |
| `<ProductName>/Views/htmlN/index.html` | the other version N, `html4` or `html5` |

```
cmake -DJQML_WEB_ALL_VERSIONS=ON <build dir>
```

Switching between the versions in the browser means changing `html` in the address. The versions share the
origin, so they share the session, cookies and local storage. Fonts, icons and translations are shared.

The web build takes about twice as long and the executable grows by the extra bundle, so it is
off unless the product or the build turns it on.

Each extra version is compiled into `<buildwebdir>/Resources/vN` with its own compiler. Its resource file
is the version's `dist/qmlJsWeb.qrc` with the prefix `/html` replaced by `/htmlN`.

## Translations of v5

The v5 compiler embeds the translations into `index.js`, as v4 does. It reads `translation_dir` of the config
(`-c`) and of every config in its `includes`: `${ENV}` is substituted, a relative path is taken from the folder
of its own config, the folders of the includes come first. Every `.ts` file there is parsed by the runtime's
`Runtime/Core/Translations.js` (contexts, disambiguation, numerus forms, ids; untranslated, obsolete and
vanished messages are left out, as lrelease does) and embedded by the name of the file without `.ts`
(`ImtCore_ru_RU`). A folder that is not there is a warning of the build.

The folders of `--translations <dir>` are embedded after those of the config: `jq_compile_web` gives it the folders of
`jqmltranslationdirs`, for a product whose config has no `translation_dir`.

`Qt.uiLanguage` chooses the language, as in Qt: its texts are those of every embedded catalog `<name>_<language>`, merged
in the order of the folders, in the same update and with nothing loaded. `context.language` of an application of ImtCore
(`Qml/imtqml/ClientUserContext.qml`) sets it.

All languages of all folders are in the bundle: the catalogs of ImtCore (12 languages) add about 320 KB
compressed (gzip) to it.

## The types of ImtCore in v5

The runtime of v5 has no code of ImtCore: it runs the same QML as Qt.

- `BaseClass` and `BaseModel` are the files of `Qml/imtcontrols/Base`, on the desktop and in the browser.
- The types that C++ registers on the desktop as `com.imtcore.imtqml` (`TreeItemModel`, `GqlModel`, `GqlRequest`,
  `RemoteFileController`, `FileIO`, `Process`, the singleton `KeyboardFocus`) are the QML module `Qml/imtqml` in the browser. `typeDirs` of
  `Qml/web/imtcore.json` names it; v4 does not read `typeDirs` and keeps its own classes. The desktop never loads it.
- The object `context` (`CClientUserContextComp`) is `Qml/imtqml/ClientUserContext.qml`: `contextProperties` of
  `Qml/web/imtcore.json` names the objects of the root context, as `QQmlContext::setContextProperty` does in C++.

QML is not written for the browser. When a document behaves otherwise in v5 than in Qt, v5 is corrected. A change of one
of these types needs a case in `Tests/QmlTest` (`imtqml/tst_TreeItemModel.qml`, `imtcontrols/tst_BaseClass.qml`): the same
file runs with the types of C++ (`ImtCoreQmlTest`) and in v5 (`Tools/JQML/v5/tests/unit/ImtQml.test.js`).

## Changing v5

v5 is developed in `Tools/JQML/v5` (it was a copy of JQMLNext; that repository is no longer its source):

- `compiler/` is the QML compiler, `Runtime/` the runtime;
- `dist/core.js` is the runtime built from `Runtime/`: after a change of `Runtime/`, run `npm run build` in
  `Tools/JQML/v5` (`compiler/buildcore.js`: the modules bundled by `compiler/runtimeBundle.js`, minified by
  uglify-js; the same sources give the same file) and commit `dist/core.js` with the change;
- `npm test` runs the unit tests on the sources of `Runtime/` and on `dist/core.js`, `npm run stress` the stress
  tests, `node --expose-gc tests/bench/run.js` the benchmarks, `node tests/diff/run.js` the comparison with Qt 6
  (`Docs/JQML/V5Optimization.md`).

The build of a product does not depend on `dist/core.js` or `compiler/`: after a change of either, delete the
product's `AuxInclude/Web/Resources/index.js` (or build clean) so the web client is compiled again.

`node_modules` holds only `uglify-js`. `.gitignore` excludes `node_modules`,
`Bin/` and `Lib/` everywhere except under `Tools/JQML/v5/node_modules`, so a plain `git add` takes it whole.

## What v5 needs to build

Nothing is installed during the build; everything v5 needs is in the repository:

- Node.js 12 or newer. On Windows it is `3rdParty/nodejs/node.exe` (a submodule, the executable is in Git LFS);
  elsewhere `node` from the `PATH`, or `NODE_EXE`. When v5 is built, the configure step stops with a message
  if Node.js does not run or is too old; v4 builds configure as before.
- Python 3.8 or newer for `preparesources.py`, as for v4.
- `dist/core.js` is committed (built by `npm run build`); webpack is not needed.

## Where the QML and the translations come from

`jq_compile_web` takes the QML from the config `inputjs`: its `dirs` and the configs of `includes`; products include
`Qml/web/imtcore.json` for the modules of ImtCore. The translations:

- v4 embeds the `.ts` files of the `translation_dir` of the config and of its includes into `index.js`;
- v5 embeds them too, and besides `Impl/ImtCoreLoc/Translations` and the folders a product lists in `jqmltranslationdirs`
  (`jq_compile_web` also serves the files of these folders at `Translations/`, from `qmlTranslationsWeb.qrc`):

```
set(jqmltranslationdirs "${PROLIFEDIR}/Impl/ProLifeLoc/Translations")
```

`translation_dir` in the config of a product is enough for both versions.

The `webdirs` pairs and the macros `getImtCoreQmlWebDirs`, `getImtBaseQmlWebDirs` and the like are removed: they
listed the folders that the copying compilers v1 and v2 copied, and `jq_compile_web` only looked for `.ts` files in
them.

## Removed versions

v1, v2 and v3 were removed together with `jqml_compile_web`, `jqml_compile_web2` (CMake), `compyleWeb` and
`prepareWebQml` (QMake). A product that still calls them has to move to
`jq_compile_web`. `JQML_VERSION=v3` is refused at configure time. The QMake build was removed altogether.
