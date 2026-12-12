# Realisierungsvorschlag: `iview`/`iqt2d`-Funktionalität in ImtCore-QML

Status: Vorschlag (zur Diskussion)
Bezug: ImagingTools/Acf#277 — „Architectural comparison of iview and iqt2d with web frameworks“

## 1. Ausgangslage

Acf#277 beschreibt `iview` (2D-Szene, Ebenen, Bildschirmtransformation, Kalibrierung, interaktive Formen mit Tickern) und
`iqt2d` (Einbindung in Komponenten, Parameterformulare mit Zwei-Wege-Synchronisation über `TShapeParamsGuiCompBase`) und
vergleicht sie mit dem Web. Fazit dort: das Web liefert 60–70 % fertig (Konva.js / react-konva), 30–40 % sind
Fachlogik (Sonder-Ticker, Kalibrierung in mm, 16-Bit-Bilder/LUT, Parameterformulare); empfohlen wird React + Konva + Zustand.

Für ImtCore passt diese Empfehlung nicht direkt, denn ImtCore hat bereits:

- **QML-UI, die auf Desktop und im Browser läuft.** JQML v5 bildet `Canvas`/`Context2D` nach Qt 6.12 nach
  (`Docs/JQML/Canvas.md`). Derselbe Canvas-Code zeichnet in Qt und im Browser.
- **Eine Canvas-2D-Szene** in `Qml/imtcontrols/GraphicsView` (≈ 6500 Zeilen QML): Ebenen, Matrizen, Zoom/Pan,
  Auswahl, Bounding-Box-Ticker mit Rotation, Punktbearbeitung, Koordinatengitter.
- **Ein SDL-Szenenmodell** `Sdl/imt2d/1.0` (`PaintSystem.sdl`, `Geometry.sdl`, `PaintPrimitives.sdl`), aus dem C++- und
  QML-Klassen erzeugt werden (`imt2dsdl`), dazu `imt2d::CPaintConverters` (SDL ↔ `QPen`/`QBrush`).
- **Ein Parameter-Editor-Framework** in `Qml/imtgui/Params` (`ParamEditorBase`, `ComposedParamsGui`), das auf
  `modelChanged(changeSet)` der SDL-QML-Objekte reagiert.

**Empfehlung:** kein React/Konva-Strang neben QML aufbauen, sondern `GraphicsView` gezielt zu einem „`iview` für QML“
ausbauen. Das SDL-Modell `imt2d` wird dabei die einzige Datenquelle (Ersatz für `imod::IModel`). Damit gibt es eine
Codebasis für Desktop und Web und denselben Stil wie die übrigen ImtCore-Oberflächen (AGENTS.md, Abschnitt 9).

## 2. Bestandsaufnahme: `iview`/`iqt2d` ↔ ImtCore

| Acf (`iview`/`iqt2d`) | ImtCore heute | Bewertung |
|---|---|---|
| `CViewBase`, `CConsoleGui`, `CViewport` | `GraphicsView.qml`: Canvas, Zoom zum Cursor, Pan, Fit-to-View, Scrollbars, Moduspanels | vorhanden |
| `IViewLayer` (`LT_BACKGROUND`, `LT_INACTIVE`, `LT_ACTIVE`, `LT_TOOLS`) | `GraphicsLayer.qml`, Ebenen `background`, `inactive`, `active`, `tools`; `createLayer()` | vorhanden |
| `LT_CALIBRATION` | — | fehlt |
| `CScreenTransform` (mit gecachter Inversen) | `CanvasMatrix`/`Matrix3x3`; `getScreenPosition()`/`getLogPosition()` in `GraphicsShapeBase` | vorhanden, Inverse wird bei jedem Aufruf neu berechnet |
| `CCalibratedViewBase`, `i2d::ICalibration2d` | `hasCalibration` + `getCalibratedPosition()` als Identität | nur Platzhalter |
| Adaptives mm-Gitter, `IRuler` | `CoordinateGridShape` (Pixelschritte, Ausdünnung über Zoomstufen); Lineal nur als Demo in der Gallery | teilweise |
| `CRectangleShape`, `CCircleShape`, `CPolygonShape`, `CPolylineShape`, `CArcShape`, `CLabelShape`, `CImageShape` | `RectangleShape`, `CircleShape`, `PolygonShape`, `PolyLineShape`, `ArcShape`, `TextShape`, `ImageShape2d` | vorhanden |
| `CAnnulusShape`, `CAnnulusSegmentShape` | `DiskSegmentShape` (Zeichnen und Trefferprüfung vorhanden) | Zeichnen ja, eigene Ticker fehlen |
| `CTubePolylineShape`, `CAffineTransformation2dShape`, `CParallelogramShape`, `COrientedCircleShape`, `CSplineShape`, `CPinShape`, `CDistanceToolShape` | — (`BezierCurveShape`/`QuadraticCurveShape` sind 8-Zeilen-Rümpfe) | fehlt |
| `CRectControlledShapeBase` (Ticker) | `BoundingBox.qml`: 8 Griffe + Rotation (mittleres Drittel) | vorhanden, nur für die Hüllbox |
| `ITouchable` (`TS_TICKER`, `TS_DRAGGABLE`, `TS_AREA`) | `isInside()`, `isInsideBoundingBox()`, `findNodeIndex()` | verstreut, kein gemeinsamer Zustand |
| `IMouseActionObserver`, `IDraggable` | `ControlArea` in `GraphicsView` verteilt Ereignisse an alle Formen der aktiven Ebene | vorhanden |
| `IEditModeButtons` | `isSelectionMode`, `isEditMode`, `isPointsEditMode`, `isPointsAdditionMode`, `isPointsDeletionMode` | vorhanden |
| `CPopupNavigator` | — | fehlt |
| `CDrawBuffer` | — (alle Ebenen inkl. Hintergrundbild werden bei jeder Änderung neu gezeichnet) | fehlt |
| `imod::IModel` ↔ `IShape` (Observer) | `GraphicsShapeFactoryManager`: SDL → QML-Form **einmalig kopiert**; keine Rückschreibung | nur eine Richtung |
| C++-Brücke `i2d` ↔ Ansicht | `Include/imtqml2d`: Rumpf (`dummy.h` „MUST be erased“), Build in `Build/CMake/CMakeLists.txt:320` auskommentiert | nicht nutzbar |
| `TShapeParamsGuiCompBase`, `C*ParamsGuiComp` | `Qml/imtgui/Params` (allgemeine Editoren), für Formen nichts | fehlt, Grundlage vorhanden |
| `CSceneBinderComp`, `IViewExtender` | Formen werden imperativ per `layer.addShape()` hinzugefügt | fehlt |
| `CImageShape` + LUT (`icmm`) | `ImageShape2d` (`drawImage` aus URL/Base64), `CBitmapImageProvider` (`image://bitmap/...`), nur 8 Bit | teilweise |

### 2.1 Gefundene Fehler (Phase 0)

| Stelle | Problem |
|---|---|
| `GraphicsShapeFactoryManager.qml:291`, `:295` | Factory `AnnulusShape` liest `m_circle`, `m_beginAngle`, `m_endAngle`; laut SDL heißt das Feld `annulus`, und `Annulus` hat keine Winkel. |
| `GraphicsShapeFactoryManager.qml:298`, `:325` | `center` wird als Array `[Qt.point(...)]` gesetzt; `CircleShape`/`SegmentBaseShape` erwarten einen Punkt (`getScreenPosition(center)`). |
| `GraphicsShapeFactoryManager.qml:266` | `Line2dShape` nimmt die Füllfarbe statt der Stiftfarbe. |
| `GraphicsShapeFactoryManager.qml:275` | Factory `SegmentShape` hat keinen SDL-Typ und eine leere `createQmlShape()`. |
| `PaintSystem.sdl` ↔ Factory | `Point2dShape`, `AnnulusSegmentShape`, `ShapeGroup` stehen in der Union `GraphicsShape`, haben aber keine Factory; unbekannte Typen werden stillschweigend übergangen. |
| `CircleShape.qml:76`, `:80` | `getBoundingBoxWidth()`/`getBoundingBoxHeight()` liefern den Radius statt des Durchmessers. |
| `BoundingBox.qml` (Rotation) | Die Drehung landet in `shapeMatrix` und nicht in der Geometrie; ein `Rectangle2d` (achsparallel) kann sie nicht speichern. Sie geht beim Rückschreiben verloren. |

## 3. Zielbild

```
          ┌──────────────────────────────────────────────────────────────┐
          │  SDL imt2d (GraphicsModel, Shapes, Calibration2d)            │  ← einzige Datenquelle
          │  C++: generierte Klassen + Konverter i2d ↔ SDL               │
          │  QML: generierte Objekte mit modelChanged(changeSet)          │
          └───────────────┬───────────────────────────────┬──────────────┘
                          │ bindet (liest/schreibt)        │ bindet (liest/schreibt)
          ┌───────────────▼──────────────┐   ┌─────────────▼──────────────────┐
          │ GraphicsView (imtcontrols)   │   │ Form-Parametereditoren          │
          │  Ebenen, ScreenTransform,    │   │ (imtgui/Params-Stil)            │
          │  Kalibrierung, Steuerpunkte  │   │ Rectangle2d, Circle, Annulus,   │
          │  Formen je SDL-Typ           │   │ AnnulusSegment, Polygon, …      │
          └──────────────────────────────┘   └────────────────────────────────┘
                     Desktop: Qt Quick Canvas   |   Web: JQML Canvas
```

Grundsatz: Die QML-Form **kopiert keine Werte mehr**, sondern hält eine Referenz auf ihr SDL-Objekt (`shapeModel`). Zeichnen
liest aus dem Modell, Bearbeiten schreibt ins Modell. Das Modell meldet `modelChanged`, darauf zeichnen die Ansicht und
aktualisiert der Editor. Das ist das Muster von `TShapeParamsGuiCompBase` (`UpdateModel`/`UpdateGui`) ohne eigenen
Synchronisationscode.

### 3.1 Modell (SDL `imt2d`)

Erweiterungen in `Sdl/imt2d/1.0`, abwärtskompatibel (nur neue Typen und optionale Felder):

- `Geometry.sdl`: `TubeNode`/`TubePolyline` (Punkte mit linker/rechter Breite), `Parallelogram`, `AffineTransformation2d`
  (Ursprung + zwei Achsvektoren), `OrientedCircle`, `Position2d`.
- `PaintSystem.sdl`: passende `*Shape`-Typen in der Union `GraphicsShape`.
- Gemeinsame Formattribute als optionales Feld an jedem `*Shape`:

```
type ShapeAttributes {
	id: ID                  ## stabile Kennung für Auswahl und Rückmeldung
	layer: String           ## "background" | "inactive" | "active" | "calibration" | "tools"
	isEditable: Bool
	isSelectable: Bool
	canRotate: Bool         ## false für Rectangle2d (achsparallel)
}
```

- Neues `Calibration.sdl`:

```
type Calibration2d {
	unit: String!               ## "mm", "um", …
	pixelToPhysical: Transform2d!   ## affin, Transform2d aus PaintPrimitives.sdl
}
```

  Nichtlineare `i2d::ICalibration2d` bildet der Server zunächst als affine Näherung pro Ansicht ab; eine Gitter-/Polynomform
  folgt nur bei Bedarf.

### 3.2 C++-Brücke

- `Include/imtqml2d` (Rumpf, nicht gebaut) entfernen und durch Konverter in `imt2d` ersetzen, analog zu `CPaintConverters`:
  `imt2d::CGeometryConverters` mit `ToSdl*/FromSdl*` für `i2d::CRectangle`, `CCircle`, `CAnnulus`, `CAnnulusSegment`,
  `CPolygon`, `CPolyline`, `CTubePolyline`, `CParallelogram`, `CAffineTransformation2d`, `CLine2d`, `CPosition2d`
  sowie `ICalibration2d` → `Calibration2d`.
- Auslieferung über den vorhandenen GQL/SDL-Weg (Representation-Controller, der `GraphicsModel` liefert und Änderungen
  annimmt). Desktop und Web nutzen denselben Weg; die direkte QObject-Bindung von `imtqml2d` entfällt.
- Bilder: `CBitmapImageProvider` bleibt für den Desktop; fürs Web liefert der Server PNG/JPEG (`ImageShape.imageData`) oder
  eine URL.

### 3.3 Ansicht (`Qml/imtcontrols/GraphicsView`)

1. **Bindung statt Kopie.** `GraphicsShapeFactoryBase.createQmlShape(shapeItem, layer)` setzt nur noch
   `shape.shapeModel = shapeItem`. Jede Form liest in `draw()` aus `shapeModel`. `GraphicsView` verbindet sich mit
   `modelChanged` des `GraphicsModel` und ruft `requestPaint()` auf. Die Ebene kommt aus `ShapeAttributes.layer`.
2. **Steuerpunkte als allgemeines Konzept** (Ersatz für die feste Griff-Logik in `BoundingBox.editFunction`):

```qml
// GraphicsShapeBase: neue, überschreibbare Funktionen
function getControlPoints(){
	// Liste von Objekten: id, point (logisch), cursorShape
	return []
}

function moveControlPoint(pointId, logPosition){
}
```

   `GraphicsView` übernimmt Trefferprüfung, Hervorhebung, Cursor und Ziehen für alle Formen gleich (Zustände wie
   `ITouchable`: kein Treffer / Steuerpunkt / ziehbar / Fläche). `BoundingBox` wird zu einer Implementierung dieser
   Schnittstelle (8 Griffe, Drehung nur bei `canRotate`). Sonder-Ticker sind dann wenige Zeilen pro Form:

```qml
SegmentBaseShape {
	id: annulusSegmentShape

	property var shapeModel: null

	function getControlPoints(){
		let segment = annulusSegmentShape.shapeModel.m_annulusSegment
		let center = Qt.point(segment.m_center.m_x, segment.m_center.m_y)
		let result = []
		result.push({"id": "center", "point": center, "cursorShape": Qt.SizeAllCursor})
		result.push({"id": "outer", "point": AnalyticGeometry.getPointOnCircle(center, segment.m_outerRadius, segment.m_endAngle), "cursorShape": Qt.SizeFDiagCursor})
		result.push({"id": "inner", "point": AnalyticGeometry.getPointOnCircle(center, segment.m_innerRadius, segment.m_endAngle), "cursorShape": Qt.SizeFDiagCursor})
		result.push({"id": "begin", "point": AnalyticGeometry.getPointOnCircle(center, segment.m_outerRadius, segment.m_beginAngle), "cursorShape": Qt.PointingHandCursor})
		return result
	}

	function moveControlPoint(pointId, logPosition){
		let segment = annulusSegmentShape.shapeModel.m_annulusSegment
		let center = Qt.point(segment.m_center.m_x, segment.m_center.m_y)
		let distance = AnalyticGeometry.distanceBetweenPoints2d(center, logPosition)
		if (pointId === "outer"){
			segment.m_outerRadius = Math.max(distance, segment.m_innerRadius)
		}
		else if (pointId === "inner"){
			segment.m_innerRadius = Math.min(distance, segment.m_outerRadius)
		}
		else if (pointId === "begin"){
			segment.m_beginAngle = annulusSegmentShape.getAngle(logPosition.x, logPosition.y, center, true)
		}
	}
}
```

   (`getPointOnCircle` ist neu in `AnalyticGeometry`.) Ebenso: `TubePolylineShape` (Knoten + Breitengriffe je Knoten),
   `AffineTransformationShape` (Ursprung, zwei Achsenden, zwei Skalengriffe = 5 Punkte wie in `iview`),
   `ParallelogramShape`, `DistanceToolShape` (Ebene `tools`, Anzeige in Kalibriereinheit).
3. **`ScreenTransform`-Objekt** in der Ansicht: Matrix View × Layer, gecachte Inverse, wird nur bei Zoom/Pan neu berechnet.
   `GraphicsShapeBase.getScreenPosition()`/`getLogPosition()` greifen darauf zu, statt je Punkt zu multiplizieren und zu
   invertieren (`GraphicsShapeBase.qml:136`).
4. **Kalibrierung.** `GraphicsView.calibration` (SDL `Calibration2d`) ersetzt `hasCalibration`/`getCalibratedPosition`.
   Neue Ebene `calibration` unter `tools` mit `CalibrationGridShape` (Schritt 1–2–5 × 10ⁿ in Kalibriereinheit, automatisch
   nach Zoom; Basis: `CoordinateGridShape`) und `RulerShape` an zwei Rändern (`IRuler`). Mausposition in physikalischen
   Einheiten über `cursorPosition`.
5. **Zeichenpuffer** (`CDrawBuffer`): zwei übereinanderliegende `Canvas`-Elemente — unten `background`+`inactive`
   (nur bei Zoom/Pan/Bildwechsel neu), oben `active`+`calibration`+`tools` (bei jeder Interaktion). In JQML ist jedes
   `Canvas` ein eigenes DOM-Canvas; der Ansatz wirkt also auf beiden Plattformen.
6. **Navigator** (`CPopupNavigator`): kleines `Canvas` mit verkleinertem Hintergrund und Sichtrechteck, optional.
7. **Erweiterung statt Imperativ** (`IViewExtender`): `GraphicsView.addShapeModel(graphicsModel, layerId)`, damit mehrere
   Module ihre `GraphicsModel` an dieselbe Ansicht hängen können.

### 3.4 Parametereditoren (Ersatz für `iqt2d::C*ParamsGuiComp`)

Je SDL-Formtyp ein Editor im Stil von `Qml/imtgui/Params` (eigene Controls, keine Quick Controls, Zugriffe über `id`):

```qml
ShapeParamsEditorBase {
	id: circleParamsEditor

	property var circle: shapeModel ? shapeModel.m_circle : null

	sourceComp: Component {
		Column {
			spacing: Style.marginM

			DoubleInputElementView {
				name: qsTr("Center X")
				text: circleParamsEditor.circle ? circleParamsEditor.circle.m_center.m_x : 0
				readOnly: circleParamsEditor.readOnly
				onEditingFinished: {
					circleParamsEditor.circle.m_center.m_x = value
				}
			}

			DoubleInputElementView {
				name: qsTr("Radius")
				text: circleParamsEditor.circle ? circleParamsEditor.circle.m_radius : 0
				readOnly: circleParamsEditor.readOnly
				onEditingFinished: {
					circleParamsEditor.circle.m_radius = value
				}
			}
		}
	}
}
```

- `ShapeParamsEditorBase` (neu in `Qml/imtgui/Params` oder `Qml/imtgui/Shapes`) wählt den Editor per `__typename` des
  ausgewählten Formmodells (wie `ComposedParamsGui.getEditorComp`).
- Werte in physikalischen Einheiten, wenn `GraphicsView.calibration` gesetzt ist (Umrechnung im Editor, Speicherung in
  Pixelkoordinaten wie in `iview`).
- Leinwand und Formular schreiben in dasselbe SDL-Objekt; beide sind dadurch ohne weiteren Code synchron.

### 3.5 Bilder und LUT

- Stufe 1 (Standard): Der Server/C++ wandelt 10/12/16-Bit-Bilder mit Fensterung/LUT nach 8 Bit (`iimg`, `icmm`) und liefert
  PNG/JPEG bzw. `image://bitmap`. Das Fenster (min/max, LUT-Id) ist Teil des Bildformmodells; eine Änderung fordert ein
  neues Bild an.
- Stufe 2 (optional, kleine Bilder): LUT auf dem Client über `getImageData`/`putImageData` (in JQML Qt-konform
  umgesetzt), nur für 8-Bit-Quellen.
- WebGL ist nicht vorgesehen; JQML stellt nur die Qt-Canvas-API bereit (`Docs/JQML/Canvas.md`, „Только API Qt“).

## 4. Abgrenzung zu Acf#277 (React + Konva)

| Kriterium | React + Konva | QML `GraphicsView` + JQML |
|---|---|---|
| Codebasen für Desktop und Web | zwei (Qt Widgets/QML + React) | eine |
| Bestehender Code | Neustart | ≈ 6500 Zeilen QML, SDL-Modell, Editor-Framework |
| Datenmodell | eigenes (Zustand) | SDL `imt2d`, aus C++ generiert, GQL-fähig |
| Stil/Controls | neues UI-Kit (Mantine/MUI) | `imtcontrols`, `Style`, `DesignScheme` |
| Standard-Transformer (Box) | fertig | vorhanden (`BoundingBox`) |
| Sonder-Ticker, mm-Kalibrierung, 16 Bit/LUT | selbst entwickeln | selbst entwickeln (Abschnitte 3.3–3.5) |
| Risiko | Doppelpflege, zweiter Technologie-Stack | Canvas-Leistung in JS bei vielen Formen/großen Bildern |

Die 30–40 % Fachlogik aus Acf#277 fallen in beiden Fällen an. Mit QML entfällt zusätzlich der Aufbau eines zweiten Stacks.

## 5. Umsetzungsplan

| Phase | Inhalt | Ergebnis | Aufwand (grobe Schätzung) |
|---|---|---|---|
| 0 | Fehler aus 2.1 beheben; Factories für `Point2dShape`, `AnnulusSegmentShape`, `ShapeGroup`; Warnung bei unbekanntem Typ | SDL-Szenen werden vollständig und korrekt dargestellt | S (2–3 PT) |
| 1 | Bindung statt Kopie (3.3.1), `ScreenTransform` mit gecachter Inverse (3.3.3), `ShapeAttributes`; `imtqml2d` entfernen, `CGeometryConverters` + Tests | Bearbeitung auf der Leinwand landet im Modell und beim Server | M (8–12 PT) |
| 2 | Steuerpunkt-Schnittstelle (3.3.2), `BoundingBox` darauf umstellen; Formen `Annulus`, `AnnulusSegment`, `TubePolyline`, `Parallelogram`, `AffineTransformation`, `DistanceTool` | Sonder-Ticker wie `iview` | L (12–18 PT) |
| 3 | `Calibration2d`, Ebene `calibration`, mm-Gitter, Lineale, Koordinatenanzeige | Messen in physikalischen Einheiten | M (6–10 PT) |
| 4 | `ShapeParamsEditorBase` + Editoren je Formtyp | Ersatz für `iqt2d::C*ParamsGuiComp`, Zwei-Wege-Sync | M (6–10 PT) |
| 5 | Zeichenpuffer (zwei Canvas), Navigator, `addShapeModel` | Leistung bei großen Bildern, Erweiterbarkeit | M (5–8 PT) |
| 6 | Bildfensterung/LUT serverseitig, optional clientseitig | Industriebilder 10/12/16 Bit | M (5–8 PT) |

Die Schätzungen beruhen nur auf dieser Codeanalyse und sind vor der Planung im Team zu prüfen.

## 6. Tests

- C++: `Include/imt2d/Test` um `CGeometryConverters`-Tests erweitern (Hin- und Rückweg je `i2d`-Typ, Kalibrierung).
- QML: `Tests/QmlTest/imtcontrols` um `tst_GraphicsShapeFactory.qml` (jeder Typ der Union `GraphicsShape` erzeugt eine Form
  mit korrekten Werten), `tst_ControlPoints.qml` (`moveControlPoint` ändert das SDL-Objekt, Grenzen wie
  inner ≤ outer) und `tst_ScreenTransform.qml` (Hin-/Rücktransformation, Kalibrierung).
- Web: dieselben Gallery-Seiten (`Impl/ImtControlsGallery`, `GraphicsViewPage.qml`) unter JQMLHost prüfen; für die
  Leinwand reicht der Pixelvergleich aus `Tools/JQML/v5/tests/web` als Muster.

## 7. Offene Fragen

1. Soll ein gedrehtes Rechteck möglich sein? Dann als `Parallelogram`/`Rectangle2d` + Winkel speichern; sonst
   `canRotate: false` für `Rectangle2d`.
2. Reicht eine affine Kalibrierung pro Ansicht, oder werden nichtlineare Kalibrierungen im Client gebraucht?
3. Bis zu welcher Bildgröße und Formanzahl muss die Web-Version flüssig bleiben? Davon hängt ab, ob Phase 5 vor Phase 2
   kommt.
4. Zielmodul für die Editoren: `imtgui/Params` (allgemein) oder ein eigenes `imtgui/Shapes`?
