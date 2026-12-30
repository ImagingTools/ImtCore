# QML & JQML Dokumentation — Übersicht

Willkommen zur QML- und JQML-Dokumentation des ImtCore SDK. Diese Dokumentation bietet eine vollständige Referenz aller QML-Module, Tutorials für den Einstieg und eine Anleitung zur JQML-Web-Kompilierung.

## 📚 Dokumentations-Übersicht

| Dokument | Beschreibung | Umfang |
|----------|-------------|--------|
| **[Getting Started](QML_Getting_Started.md)** | Einstieg in die QML-Entwicklung mit ImtCore | ⭐ START HIER |
| **[Modul-Referenz](QML_Module_Reference.md)** | Detaillierte Referenz aller QML-Module und Komponenten | Nachschlagewerk |
| **[JQML Guide](QML_JQML_Guide.md)** | JQML-Versionen, Web-Kompilierung, Cross-Platform-Entwicklung | Web-Deployment |
| **[C++-Typen und ihre Web-Analoga (RU)](../JQML/CppAnalogs.md)** | Welche C++-Typen (TreeItemModel, RemoteFileController usw.) JQML v4 im Web nachbildet und welche nicht | Web-Entwicklung |
| **[Komponenten-Tutorials](QML_Component_Tutorials.md)** | Praktische Tutorials für häufige UI-Muster | Praxis-Beispiele |
| **[Zellen einer Tabelle kopieren (EN)](TableCellCopy.md)** | Zellen und Spalten auswählen und nach Excel kopieren | Nachschlagewerk |
| **[Document Service Client (RU)](DocumentService_Client_Architecture.ru.md)** | Клиентские Document Service: локальный и клиент серверного сервиса | Dokumenten-Workflows |

---

## 🏗️ Architektur-Übersicht

Die QML-Welt von ImtCore ist in mehrere Schichten organisiert:

```
┌─────────────────────────────────────────────────────────────┐
│                    Domain-spezifische Module                 │
│  imtauthgui · imtchatgui · imtdeskgui · imtlicgui · ...    │
├─────────────────────────────────────────────────────────────┤
│              GraphQL-Integration (imtguigql)                 │
│  GqlRequest · SubscriptionClient · CollectionRepresentation │
├─────────────────────────────────────────────────────────────┤
│           Applikations-Framework (imtgui)                    │
│  ApplicationMain · PagesManager · Settings · Params          │
├─────────────────────────────────────────────────────────────┤
│            UI-Basiskomponenten (imtcontrols)                 │
│  Buttons · Inputs · Views · Dialogs · Models · Actions       │
├─────────────────────────────────────────────────────────────┤
│              JQML – Web Runtime & Compiler                   │
│                        v4 · v5                               │
└─────────────────────────────────────────────────────────────┘
```

### Abhängigkeitskette

```
imtcontrols (Basis-UI-Framework)
    ↓
imtgui (Applikations-Framework, nutzt imtcontrols)
    ↓
imtguigql (GraphQL-Integration, nutzt imtgui)
    ↓
Domain-spezifische Module:
├── imtauthgui  (Authentifizierung & Benutzer)
├── imtchatgui  (Chat-System)
├── imtcolgui   (Collection-Verwaltung)
├── imtdeskgui  (Ticket-System)
├── imtdocgui   (Dokument-Management)
├── imtlicgui   (Lizenz-Verwaltung)
├── imtgeogui   (Geo-Visualisierung)
├── imt3dgui    (3D-Visualisierung)
└── web         (Web-spezifische Komponenten)
```

---

## 🌐 JQML — QML für das Web

JQML ist ein Compiler-Toolchain, das QML-Code in JavaScript transpiliert, sodass dieselbe QML-Codebasis sowohl als native Qt-Desktop-Anwendung als auch als Web-Applikation im Browser ausgeführt werden kann.

| Version | Name | Beschreibung |
|---------|------|-------------|
| **v4** | JQML 4 | Standardversion, Engine in `Tools/JQML/v4/src` |
| **v5** | JQML 5 | Runtime in `Tools/JQML/v5/Runtime`, wird in ImtCore weiterentwickelt |

➡️ Details: **[JQML Guide](QML_JQML_Guide.md)**

---

## 📦 Module auf einen Blick

### Kern-UI-Module

| Modul | Komponenten | Beschreibung |
|-------|------------|-------------|
| `imtcontrols` | ~160 | Basis-UI-Framework: Buttons, Inputs, Views, Dialogs, Models, Actions, GraphicsView |
| `imtgui` | ~90 | Applikations-Framework: ApplicationMain, Panels, Params, Settings, Views |
| `imtguigql` | ~35 | GraphQL-Integration: GqlRequest, Subscriptions, Collection-Management |

### Domain-spezifische Module

| Modul | Beschreibung |
|-------|-------------|
| `imtauthgui` | Login, Registration, Tenant-Management, User-Panel |
| `imtchatgui` | Chat-Oberfläche und Messaging |
| `imtcolgui` | Collection-Verwaltung und -Darstellung |
| `imtdeskgui` | Ticket-/Desk-System UI |
| `imtdocgui` | Dokumenten-Management und -Editor |
| `imtlicgui` | Lizenz-Management-Oberfläche |
| `imtgeogui` | Geo-Daten-Visualisierung |
| `imt3dgui` | 3D-Szenen und -Visualisierung |

### Web-spezifisch

| Modul | Beschreibung |
|-------|-------------|
| `web` | Web-spezifische QML-Komponenten für JQML-Builds |

➡️ Details: **[Modul-Referenz](QML_Module_Reference.md)**

---

## 🚀 Schnellstart

```qml
import imtcontrols 1.0
import imtgui 1.0

ApplicationMain {
    PagesManager {
        // Seiten-Definitionen hier
    }
}
```

➡️ Vollständiges Tutorial: **[Getting Started](QML_Getting_Started.md)**

---

## 🔗 Weiterführende Links

- [Include/README.md — User Interface](../../Include/README.md#user-interface-16-libraries-total-7-core--9-domain-specific) — C++ Backend-Bibliotheken
- [Docs/JQML/Versions.md](../JQML/Versions.md) — JQML-Versionen v4/v5 im Web-Build
- [Docs/Tutorials](../Tutorials/) — Bestehende Tutorials und Demos
