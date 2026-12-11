# JQML Guide — QML für das Web

JQML ist die QML-zu-JavaScript-Compiler-Toolchain von ImtCore. Sie ermöglicht es, denselben QML-Quellcode sowohl als native Qt-Desktop-Anwendung als auch als Web-Applikation im Browser auszuführen.

---

## Übersicht

```
┌──────────────────────┐
│    QML-Quellcode     │   ← Einmal schreiben
│  (imtcontrols, etc.) │
└──────┬───────────────┘
       │
       ├──→ Qt Desktop Build (native)
       │
       └──→ JQML Compiler ──→ JavaScript ──→ Browser
```

### JQML-Versionen

| Version | Verzeichnis | Status | Beschreibung |
|---------|------------|--------|-------------|
| **v4** | `Tools/JQML/v4/` | Standard | QmlWeb-basierte Engine (`src/`), Compiler in `compiler/compiler.js` |
| **v5** | `Tools/JQML/v5/` | Aktiv | Runtime in `Runtime/`, gebündelt in `dist/core.js` |

Die Versionen v1 (PureQML), v2 (JQML2) und v3 (JQ) wurden entfernt. Auswahl der Version, Standardwert und
paralleles Bauen aller Versionen: **[JQML Versions](../JQML/Versions.md)**.

---

## Kompilierung

### Konfiguration

Config-Datei (JSON):

```json
{
    "dirs": [
        "${IMTCOREDIR}/Qml/imtcontrols",
        "${IMTCOREDIR}/Qml/imtgui",
        "${IMTCOREDIR}/Qml/imtguigql"
    ],
    "includes": [
        "other-config.json"
    ]
}
```

Umgebungsvariablen (`${VAR}`) werden automatisch ersetzt.

### CMake-Integration

Produkte rufen `jq_compile_web` aus `Config/CMake/WebCompiler.cmake` auf. Die Funktion führt `preparesources.py`,
`generate_translations_qrc.py` und `compiler/compiler.js` der gewählten Version aus (`-m html` für die Seite,
`-m js` für das Bundle) und bettet das Ergebnis als Qt-Ressource ein.

### QMake-Integration

Der JQML-Compiler wird automatisch während des Qt-Builds über `Config/QMake/WebCompiler.pri` ausgeführt.
Dafür wird die Funktion `jqCompileWeb` verwendet (QMake-Pendant zu `jq_compile_web`, immer JQML v4):

```
jqCompileWeb(<buildwebdir>, <config.json>, <Start.qml>, <dataroot>, <appicon>, <Übersetzungsverzeichnisse>)
```

- QML-Quellen werden direkt aus den in der JSON-Konfiguration aufgeführten Verzeichnissen kompiliert (kein Kopieren nach `buildwebdir/src`)
- Erzeugt `<buildwebdir>/Resources/qrc_$${TARGET}Web.cpp` (Ressourcenname `$${TARGET}Web`)
- Die QML-SDL-Generierung (`Config/QMake/SdlConfiguration.pri`) erzeugt dafür `generation_info.json` neben den generierten QML-Modulen
- Der Generator ergänzt `generation_info.json` nur; beim CMake-Konfigurieren entfernt `ImtCorePruneRemovedSdlQml` (`Config/CMake/ImtCoreSdlCustomConfig.cmake`) die Module, Depfiles und Einträge gelöschter Schemas, damit inkrementelle Builds keine veralteten QML-Typen kompilieren
- Beispiel: `Impl/ImtControlsGallery/Qml/controlsgalleryqml/QMake/controlsgalleryqml.pro`


---

## Cross-Platform-Entwicklung

### Prinzipien

1. **Ein QML-Quellcode** für Desktop und Web
2. **Module über qmldir** — der Compiler findet Komponenten automatisch
3. **Keine plattformspezifischen Imports** im Geschäftslogik-Code

### Plattformspezifischer Code

Für Fälle, in denen Desktop und Web unterschiedliches Verhalten benötigen:

```
Qml/imtcontrols/Base/         ← Standard (Desktop)
Qml/imtcontrols/Base/web/     ← Web-Überschreibungen
```

Web-spezifische Dateien in `web/`-Unterordnern überschreiben ihre Desktop-Pendants:
- `ScrollBar.qml` → Web-kompatibler Scrollbalken
- `ToolTip.qml` → Web-kompatibler Tooltip
- `Switch.qml` → Web-kompatibler Schalter
- `Window.qml` → Web-kompatibler Fenster-Wrapper

### QML-Regeln für JQML-Kompatibilität

#### ✅ Machen

- Standard-QML-Properties und deklarative Bindings verwenden
- `ListModel` für statische Daten
- Data-Provider-Muster für dynamische Daten
- `import imtcontrols 1.0` statt direkter Qt-Imports wo möglich

#### ❌ Vermeiden

- **`prop: { ... JS-Block ... }`** für Model-Bindings
  ```qml
  // ❌ FALSCH
  // model: { return computeModel() }

  // ✅ RICHTIG
  model: myDataProvider.items
  ```

- Desktop-spezifische Qt-Typen ohne JQML-Äquivalent
- Direkte C++-Aufrufe ohne QML-Wrapper-Schicht
- `Qt.createComponent()` in Performance-kritischem Code

#### TreeItemModel-Zugriff

Sowohl Groß- als auch Kleinschreibung prüfen:

```qml
// In TreeModelBuilder
function childModel(item) {
    if (typeof item.GetTreeItemModel === "function")
        return item.GetTreeItemModel()
    if (typeof item.getTreeItemModel === "function")
        return item.getTreeItemModel()
}
```

---

## Weiterführende Dokumentation

- **[JQML Versions](../JQML/Versions.md)** — Versionen v4/v5, Auswahl und Build
- **[QML Documentation Index](QML_Documentation_Index.md)** — Dokumentationsübersicht
- **[QML Module Reference](QML_Module_Reference.md)** — Alle QML-Komponenten
- **[QML Getting Started](QML_Getting_Started.md)** — Einstiegstutorial
- **[QML Component Tutorials](QML_Component_Tutorials.md)** — Praktische Tutorials
