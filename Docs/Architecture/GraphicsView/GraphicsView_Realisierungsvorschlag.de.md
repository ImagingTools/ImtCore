# Realisierungsvorschlag: `iview`/`iqt2d`-Funktionalität in ImtCore-QML

Status: Vorschlag; Entscheidungen des Teams zu den offenen Fragen sind eingearbeitet (Abschnitt 7)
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
- **Eine Abhängigkeit zu AcfSln** (`imt3d` nutzt bereits `AcfSln::icalib`, siehe
  `Config/CMake/ImtCoreLibraryDependencies.cmake`). Die Kalibriermodelle aus AcfSln sind also in ImtCore verfügbar.

**Empfehlung:** kein React/Konva-Strang neben QML aufbauen, sondern `GraphicsView` gezielt zu einem „`iview` für QML“
ausbauen. Das SDL-Modell `imt2d` wird dabei die einzige Datenquelle (Ersatz für `imod::IModel`). Damit gibt es eine
Codebasis für Desktop und Web und denselben Stil wie die übrigen ImtCore-Oberflächen (AGENTS.md, Abschnitt 9).
Maßstab für Verhalten und Darstellung ist **ACF/AcfSln selbst**: Ticker, Grenzen, Drehbarkeit und Kalibrierung werden aus
den jeweiligen `iview`-/`icalib`-Klassen übernommen, nicht neu erfunden.

## 2. Bestandsaufnahme: `iview`/`iqt2d` ↔ ImtCore

| Acf/AcfSln | ImtCore heute | Bewertung |
|---|---|---|
| `CViewBase`, `CConsoleGui`, `CViewport` | `GraphicsView.qml`: Canvas, Zoom zum Cursor, Pan, Fit-to-View, Scrollbars, Moduspanels | vorhanden |
| `IViewLayer` (`LT_BACKGROUND`, `LT_INACTIVE`, `LT_ACTIVE`, `LT_TOOLS`) | `GraphicsLayer.qml`, Ebenen `background`, `inactive`, `active`, `tools`; `createLayer()` | vorhanden |
| Kalibrierebene (`CCalibratedViewBase::GetCalibrationLayer`) | — | fehlt |
| `CScreenTransform` (mit gecachter Inversen) | `CanvasMatrix`/`Matrix3x3`; `getScreenPosition()`/`getLogPosition()` in `GraphicsShapeBase` | vorhanden, Inverse wird bei jedem Aufruf neu berechnet |
| `i2d::ICalibration2d` + AcfSln `icalib`: `CAffineCalibration2d`, `CPerspectiveCalibration2d`, `CSimpleLensCorrection`, `CLUTCalibration2d`, `CNoneCalibration2d`, kombinierte Kalibrierungen | `hasCalibration` + `getCalibratedPosition()` als Identität | nur Platzhalter |
| Kalibriertes Gitter (`icalibgui::CGeneralCalibrationShape`, `SetGridInMm`, `SetMinGridDistance`), `IRuler` | `CoordinateGridShape` (Pixelschritte, Ausdünnung über Zoomstufen); Lineal nur als Demo in der Gallery | teilweise |
| `CRectangleShape`, `CCircleShape`, `CPolygonShape`, `CPolylineShape`, `CArcShape`, `CLabelShape`, `CImageShape` | `RectangleShape`, `CircleShape`, `PolygonShape`, `PolyLineShape`, `ArcShape`, `TextShape`, `ImageShape2d` | Zeichnen vorhanden, Bearbeitung weicht von ACF ab (2.1) |
| `CAnnulusShape`, `CAnnulusSegmentShape` | `DiskSegmentShape` (Zeichnen und Trefferprüfung vorhanden) | Zeichnen ja, eigene Ticker fehlen |
| `CTubePolylineShape`, `CAffineTransformation2dShape`, `CParallelogramShape`, `COrientedCircleShape`, `CSplineShape`, `CPinShape`, `CStarShape`, `CDistanceToolShape` | — (`BezierCurveShape`/`QuadraticCurveShape` sind 8-Zeilen-Rümpfe) | fehlt |
| `CRectControlledShapeBase` (Ticker für Polygon, Polyline, TubePolyline, Spline) | `BoundingBox.qml`: 8 Griffe + Rotation (mittleres Drittel) für alle Formen | vorhanden, aber anderes Verhalten |
| `ITouchable` (`TS_TICKER`, `TS_DRAGGABLE`, `TS_AREA`) | `isInside()`, `isInsideBoundingBox()`, `findNodeIndex()` | verstreut, kein gemeinsamer Zustand |
| `IMouseActionObserver`, `IDraggable` | `ControlArea` in `GraphicsView` verteilt Ereignisse an alle Formen der aktiven Ebene | vorhanden |
| `IEditModeButtons` | `isSelectionMode`, `isEditMode`, `isPointsEditMode`, `isPointsAdditionMode`, `isPointsDeletionMode` | vorhanden |
| `CPopupNavigator` | — | fehlt |
| `CDrawBuffer` | — (alle Ebenen inkl. Hintergrundbild werden bei jeder Änderung neu gezeichnet) | fehlt |
| `imod::IModel` ↔ `IShape` (Observer) | `GraphicsShapeFactoryManager`: SDL → QML-Form **einmalig kopiert**; keine Rückschreibung | nur eine Richtung |
| C++-Brücke `i2d` ↔ Ansicht | `Include/imtqml2d`: Rumpf (`dummy.h` „MUST be erased“), Build in `Build/CMake/CMakeLists.txt:320` auskommentiert | nicht nutzbar |
| `TShapeParamsGuiCompBase`, `C*ParamsGuiComp` | `Qml/imtgui/Params` (allgemeine Editoren), für Formen nichts | fehlt, Grundlage vorhanden |
| `CSceneBinderComp`, `IViewExtender` | Formen werden imperativ per `layer.addShape()` hinzugefügt | fehlt |
| `CImageShape` + LUT (`icmm`) | `ImageShape2d` (`drawImage` eines ganzen Bildes aus URL/Base64), `CBitmapImageProvider` (`image://bitmap/...`), nur 8 Bit | ungeeignet für große Bilder (3.5) |

### 2.1 Gefundene Fehler und Abweichungen von ACF (Phase 0)

| Stelle | Problem |
|---|---|
| `GraphicsShapeFactoryManager.qml:291`, `:295` | Factory `AnnulusShape` liest `m_circle`, `m_beginAngle`, `m_endAngle`; laut SDL heißt das Feld `annulus`, und `Annulus` hat keine Winkel. |
| `GraphicsShapeFactoryManager.qml:298`, `:325` | `center` wird als Array `[Qt.point(...)]` gesetzt; `CircleShape`/`SegmentBaseShape` erwarten einen Punkt (`getScreenPosition(center)`). |
| `GraphicsShapeFactoryManager.qml:266` | `Line2dShape` nimmt die Füllfarbe statt der Stiftfarbe. |
| `GraphicsShapeFactoryManager.qml:275` | Factory `SegmentShape` hat keinen SDL-Typ und eine leere `createQmlShape()`. |
| `PaintSystem.sdl` ↔ Factory | `Point2dShape`, `AnnulusSegmentShape`, `ShapeGroup` stehen in der Union `GraphicsShape`, haben aber keine Factory; unbekannte Typen werden stillschweigend übergangen. |
| `CircleShape.qml:76`, `:80` | `getBoundingBoxWidth()`/`getBoundingBoxHeight()` liefern den Radius statt des Durchmessers. |
| `RectangleShape.qml` + `BoundingBox.qml` | Das Rechteck bekommt 8 Griffe und eine Drehung. In ACF ist `iview::CRectangleShape` achsparallel (`i2d::CRectangle`), hat vier Eck-Ticker, verschiebt beim Ziehen und dreht **nicht**. |
| `BoundingBox.qml` (Drehung/Skalierung) | Die Transformation landet in `shapeMatrix` statt in der Geometrie. In ACF (`CRectControlledShapeBase::CalcRotatedTransform`/`CalcScaleTransform`) wird die affine Abbildung auf die Punkte des Modells angewendet; im Modell steht danach nur Geometrie. |

## 3. Zielbild

```
          ┌──────────────────────────────────────────────────────────────┐
          │  SDL imt2d (GraphicsModel, Shapes, Calibration2d)            │  ← einzige Datenquelle
          │  C++: generierte Klassen + Konverter i2d/icalib ↔ SDL        │
          │  QML: generierte Objekte mit modelChanged(changeSet)          │
          └───────┬───────────────────────────────┬──────────────┬───────┘
                  │ bindet (liest/schreibt)        │ bindet        │ Kacheln (Bildpyramide)
          ┌───────▼──────────────────────┐   ┌────▼──────────────┐   ┌────▼───────────────────┐
          │ GraphicsView (imtcontrols)   │   │ imtgui/Shapes      │   │ Server/C++: Kachel-    │
          │  Ebenen, ScreenTransform,    │   │ Editoren je        │   │ dienst mit Fensterung/ │
          │  Kalibrierung, Ticker wie    │   │ Formtyp            │   │ LUT (iimg, icmm)       │
          │  iview, Formen je SDL-Typ    │   │                    │   │                        │
          └──────────────────────────────┘   └────────────────────┘   └────────────────────────┘
                     Desktop: Qt Quick Canvas   |   Web: JQML Canvas
```

Grundsatz: Die QML-Form **kopiert keine Werte mehr**, sondern hält eine Referenz auf ihr SDL-Objekt (`shapeModel`). Zeichnen
liest aus dem Modell, Bearbeiten schreibt ins Modell. Das Modell meldet `modelChanged`, darauf zeichnen die Ansicht und
aktualisiert der Editor. Das ist das Muster von `TShapeParamsGuiCompBase` (`UpdateModel`/`UpdateGui`) ohne eigenen
Synchronisationscode.

### 3.1 Modell (SDL `imt2d`)

Erweiterungen in `Sdl/imt2d/1.0`, abwärtskompatibel (nur neue Typen und optionale Felder):

- `Geometry.sdl`: Typen für alle `i2d`-Modelle, die `iview` darstellt: `TubeNode`/`TubePolyline`, `Parallelogram`,
  `AffineTransformation2d`, `OrientedCircle`, `Position2d`, `Spline`, `Quadrangle`. Felder 1:1 wie die `i2d`-Klassen.
- `PaintSystem.sdl`: passende `*Shape`-Typen in der Union `GraphicsShape`.
- Gemeinsame Formattribute als optionales Feld an jedem `*Shape`. Die Bearbeitungsschalter heißen und wirken wie in
  `iview` (`CInteractiveShapeBase`, `CRectControlledShapeBase`, `CParallelogramShape`); ein Schalter, den die
  ACF-Klasse des Typs nicht kennt, wird ignoriert:

```
type ShapeAttributes {
	id: ID                      ## stabile Kennung für Auswahl und Rückmeldung
	layer: String               ## "background" | "inactive" | "active" | "calibration" | "tools"
	calibrationId: ID           ## Kalibrierung des Objekts (i2d::IObject2d::GetCalibration)
	isEditablePosition: Bool
	isEditableRotation: Bool    ## nur Typen, die in iview drehbar sind
	isEditableWidth: Bool
	isEditableHeight: Bool
	isEditableAngle: Bool       ## Parallelogram
	isProportionalScaled: Bool
}
```

- Neues `Calibration.sdl` mit den Kalibriermodellen aus AcfSln `icalib`. Die Abbildung geht wie in ACF von
  logischen Koordinaten (z. B. mm) zu Bildpixeln (`GetPositionAt`); die Umkehrung ist `GetInvPositionAt`:

```
type UnitInfo {
	unitName: String!                   ## imath::IUnitInfo::GetUnitName
	displayMultiplicationFactor: Double ## imath::IUnitInfo::GetDisplayMultiplicationFactor
}

type AffineCalibration2d {
	transform: Transform2d!             ## i2d::CAffine2d
}

type PerspectiveCalibration2d {
	affinePart: Transform2d!            ## CPerspectiveCalibration2d::GetAffinePart
	perspectiveAxis: Point2d!           ## CPerspectiveCalibration2d::GetPerspAxis
}

type SimpleLensCorrection {
	opticalCenter: Point2d!
	distortionFactor: Double!
	scaleFactor: Double!
}

## CLUTCalibration2d: das Original ist ein PF_XY32-Bild mit einem Messpunkt je Pixel.
## Zum Client geht nur ein ausgedünntes Gitter (siehe 3.3.4).
type LutCalibrationGrid {
	imageSize: Point2d!                 ## Größe der Original-LUT in Pixeln
	step: Int!                          ## Abstand der Gitterpunkte in Pixeln
	columns: Int!
	rows: Int!
	values: [Double]!                   ## x,y je Gitterpunkt, zeilenweise; NaN = undefiniert
}

union CalibrationModel = AffineCalibration2d | PerspectiveCalibration2d | SimpleLensCorrection | LutCalibrationGrid

type Calibration2d {
	id: ID!
	chain: [CalibrationModel]!          ## ein Element oder Kombination (CreateCombinedCalibration), in Anwendungsreihenfolge
	argumentArea: Rectangle2d
	resultArea: Rectangle2d
	argumentUnit: UnitInfo
	resultUnit: UnitInfo
}
```

  `GraphicsModel` bekommt `calibrations: [Calibration2d]` und `displayCalibrationId: ID`
  (`CCalibratedViewBase::SetDisplayCalibration`).

### 3.2 C++-Brücke

- `Include/imtqml2d` (Rumpf, nicht gebaut) entfernen und durch Konverter in `imt2d` ersetzen, analog zu `CPaintConverters`:
  - `imt2d::CGeometryConverters` mit `ToSdl*/FromSdl*` für `i2d::CRectangle`, `CCircle`, `CAnnulus`, `CAnnulusSegment`,
    `CPolygon`, `CPolyline`, `CTubePolyline`, `CParallelogram`, `CAffineTransformation2d`, `COrientedCircle`, `CSpline`,
    `CQuadrangle`, `CLine2d`, `CPosition2d`;
  - `imt2d::CCalibrationConverters` für `icalib::CAffineCalibration2d`, `CPerspectiveCalibration2d`,
    `CSimpleLensCorrection`, `CLUTCalibration2d` (Ausdünnung auf `LutCalibrationGrid`), `CNoneCalibration2d` und
    Kombinationen. `imt2d` bekommt dafür die Abhängigkeit `AcfSln::icalib` (in ImtCore schon für `imt3d` genutzt).
- Auslieferung über den vorhandenen GQL/SDL-Weg (Representation-Controller, der `GraphicsModel` liefert und Änderungen
  annimmt). Desktop und Web nutzen denselben Weg; die direkte QObject-Bindung von `imtqml2d` entfällt.
- Exakte Berechnungen (`ExactnessMode::EM_EXACT`, z. B. Messwerte bei LUT-Kalibrierung) liefert der Server mit der
  Original-`icalib`-Klasse; der Client rechnet für die Darstellung (`EM_VISUAL`).
- Bilder kommen als Kacheln aus einem Kacheldienst (3.5).

### 3.3 Ansicht (`Qml/imtcontrols/GraphicsView`)

1. **Bindung statt Kopie.** `GraphicsShapeFactoryBase.createQmlShape(shapeItem, layer)` setzt nur noch
   `shape.shapeModel = shapeItem`. Jede Form liest in `draw()` aus `shapeModel`. `GraphicsView` verbindet sich mit
   `modelChanged` des `GraphicsModel` und ruft `requestPaint()` auf. Die Ebene kommt aus `ShapeAttributes.layer`.
2. **Ticker exakt wie in ACF.** Jede QML-Form übernimmt Ticker, Trefferprüfung, Cursor und Grenzen ihrer `iview`-Klasse.
   Drehen, Skalieren und Verschieben ändern immer die Geometrie im Modell (keine `shapeMatrix` mehr). Technisch bekommt
   `GraphicsShapeBase` eine einheitliche Schnittstelle; `GraphicsView` übernimmt Trefferprüfung, Hervorhebung, Cursor und
   Ziehen für alle Formen gleich (Zustände wie `ITouchable`):

```qml
// GraphicsShapeBase: neue, überschreibbare Funktionen
function getControlPoints(){
	// Liste von Objekten: id, point (logisch), tickerType (wie iview::IColorSchema::TickerType), cursorShape
	return []
}

function moveControlPoint(pointId, logPosition){
}
```

   | QML-Form | Vorbild in ACF | Verhalten (aus ACF übernommen) |
   |---|---|---|
   | `RectangleShape` | `CRectangleShape` | 4 Eck-Ticker, Ziehen der Fläche verschiebt, keine Drehung; Ecke kann die Gegenkante nicht überschreiten |
   | `PolygonShape`, `PolyLineShape`, `TubePolylineShape`, `SplineShape` | `CRectControlledShapeBase` | 4 Ecken, 4 Kantenmitten, Mitte, 2 Drehticker; Schalter Drehung/Breite/Höhe/proportional; Knotenbearbeitung wie in `CPolygonShape`/`CPolylineShape` |
   | `ParallelogramShape` | `CParallelogramShape` | 4 Knoten; Schalter Drehung/Breite/Höhe/Winkel |
   | `CircleShape`, `AnnulusShape`, `AnnulusSegmentShape`, `OrientedCircleShape` | gleichnamige `iview`-Klassen | Ticker für Mittelpunkt, Radien und Winkel wie dort |
   | `AffineTransformationShape` | `CAffineTransformation2dShape` | 5 aktive Steuerpunkte, einzeln freischaltbar (`SetActiveControlPoints`) |
   | `PinShape`, `StarShape`, `DistanceToolShape` | gleichnamige `iview`-Klassen | wie dort; Messwert in Kalibriereinheit |

   Die bisherige `BoundingBox` wird zur QML-Entsprechung von `CRectControlledShapeBase` und nur noch von den Formen
   genutzt, die in ACF davon erben. Ein Beispiel für eine Form mit eigenen Tickern:

```qml
SegmentBaseShape {
	id: annulusSegmentShape

	property var shapeModel: null

	function getControlPoints(){
		let segment = annulusSegmentShape.shapeModel.m_annulusSegment
		let center = Qt.point(segment.m_center.m_x, segment.m_center.m_y)
		let result = []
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

   (Anzahl und Lage der Ticker sind hier nur angedeutet; maßgeblich ist `iview::CAnnulusSegmentShape`.
   `getPointOnCircle` ist neu in `AnalyticGeometry`.)
3. **`ScreenTransform`-Objekt** in der Ansicht: Matrix View × Layer, gecachte Inverse, wird nur bei Zoom/Pan neu berechnet.
   `GraphicsShapeBase.getScreenPosition()`/`getLogPosition()` greifen darauf zu, statt je Punkt zu multiplizieren und zu
   invertieren (`GraphicsShapeBase.qml:136`).
4. **Kalibrierung wie in ACF/AcfSln.**
   - Neues QML-Objekt `Calibration2d` in `imtcontrols/GraphicsView` mit `getPositionAt(logPosition)`,
     `getInvPositionAt(pixelPosition)`, `getDistance(p1, p2)`, `getLocalTransform(logPosition)`, je Modelltyp
     umgesetzt nach den Formeln aus AcfSln:
     - affin: Matrix;
     - perspektivisch: `affinePart · p / (perspAxis · p + 1)`, Umkehrung über die 2×2-Gleichung wie in
       `CPerspectiveCalibration2d::GetInvPositionAt`;
     - Linsenkorrektur: `opticalCenter + p · (1 + distortionFactor · |p|) · scaleFactor`, Umkehrung über die quadratische
       Gleichung wie in `CSimpleLensCorrection::GetInvPositionAt`;
     - LUT: bilineare Interpolation im ausgedünnten Gitter (Pixel → logisch); die Vorwärtsrichtung (logisch → Pixel) durch
       Suche der Gitterzelle und Newton-Schritte. Das ist für die Darstellung genau genug; exakte Messwerte kommen vom
       Server (3.2);
     - Kette: Anwendung der Glieder in Reihenfolge.
   - `GraphicsShapeBase.getScreenPosition(log)` = `ScreenTransform(calibration.getPositionAt(log))`, wie
     `iview::CShapeBase::GetScreenPosition` (Modus `STM_SHAPE`). Die Kalibrierung kommt aus
     `ShapeAttributes.calibrationId`, sonst aus `displayCalibrationId`.
   - Gerade Kanten werden unter nichtlinearer Kalibrierung gekrümmt gezeichnet, wie in ACF: Das Rechteck setzt
     Bézier-Kontrollpunkte aus der lokalen Ableitung (`CRectangleShape::CalcPoints`); die übrigen Formen wie ihre
     `iview`-Klasse.
   - Neue Ebene `calibration` unter `tools` mit `CalibrationGridShape`: Portierung von
     `icalibgui::CGeneralCalibrationShape::Draw` (11 × 11 Rückprojektion des Sichtbereichs, Rasterweite
     `10^ceil(log10(minGridDistance))` mit Stufen 5/10 bzw. 2/20, Gitterpunkte über `getPositionAt`, drei Stifte).
     Dazu `RulerShape` an zwei Rändern (`IRuler`) und Mausposition in physikalischen Einheiten über `cursorPosition`.
5. **Zeichenpuffer** (`CDrawBuffer`), wegen der Bildgrößen Pflicht: zwei übereinanderliegende `Canvas`-Elemente — unten
   `background`+`inactive` (nur bei Zoom/Pan/Bildwechsel/neuer Kachel neu), oben `active`+`calibration`+`tools` (bei jeder
   Interaktion). In JQML ist jedes `Canvas` ein eigenes DOM-Canvas; der Ansatz wirkt also auf beiden Plattformen.
6. **Navigator** (`CPopupNavigator`): kleines `Canvas` mit der gröbsten Pyramidenstufe des Bildes und dem Sichtrechteck.
7. **Erweiterung statt Imperativ** (`IViewExtender`): `GraphicsView.addShapeModel(graphicsModel, layerId)`, damit mehrere
   Module ihre `GraphicsModel` an dieselbe Ansicht hängen können.

### 3.4 Parametereditoren: neues Modul `imtgui/Shapes`

Ersatz für `iqt2d::C*ParamsGuiComp`. Neuer Ordner `Qml/imtgui/Shapes` (Einträge in `Qml/imtgui/qmldir` und der `.qrc`),
je SDL-Formtyp ein Editor, aufgebaut wie die Editoren in `Qml/imtgui/Params` (eigene Controls, keine Quick Controls,
Zugriffe über `id`):

```qml
ShapeParamsEditorBase {
	id: circleParamsEditor

	property var circle: shapeModel ? shapeModel.m_circle : null

	sourceComp: Component {
		Column {
			spacing: Style.marginM

			DoubleInputElementView {
				name: qsTr("Center X")
				text: circleParamsEditor.circle ? circleParamsEditor.getDisplayValue(circleParamsEditor.circle.m_center.m_x) : 0
				readOnly: circleParamsEditor.readOnly
				onEditingFinished: {
					circleParamsEditor.circle.m_center.m_x = circleParamsEditor.getModelValue(value)
				}
			}

			DoubleInputElementView {
				name: qsTr("Radius")
				text: circleParamsEditor.circle ? circleParamsEditor.getDisplayValue(circleParamsEditor.circle.m_radius) : 0
				readOnly: circleParamsEditor.readOnly
				onEditingFinished: {
					circleParamsEditor.circle.m_radius = circleParamsEditor.getModelValue(value)
				}
			}
		}
	}
}
```

- Inhalt: `ShapeParamsEditorBase`, `ShapeParamsEditor` (wählt den Editor per `__typename`, wie
  `ComposedParamsGui.getEditorComp`) und `Rectangle2dParamsEditor`, `CircleParamsEditor`, `AnnulusParamsEditor`,
  `AnnulusSegmentParamsEditor`, `PolygonParamsEditor`, `PolylineParamsEditor`, `Line2dParamsEditor`,
  `QuadrangleParamsEditor`, `TubePolylineParamsEditor`, `AffineTransformationParamsEditor`, `Position2dParamsEditor` —
  dieselbe Liste wie in `iqt2d`.
- Die Modellkoordinaten sind logische Koordinaten der Kalibrierung (wie in ACF). `getDisplayValue`/`getModelValue`
  wenden nur den Anzeigefaktor der Einheit an (`UnitInfo.displayMultiplicationFactor`).
- Leinwand und Formular schreiben in dasselbe SDL-Objekt; beide sind dadurch ohne weiteren Code synchron.

### 3.5 Große Bilder (bis 10000 × 10000 Pixel und mehr) und LUT

Ein Bild dieser Größe hat 100 Megapixel (bei 16 Bit 200 MB Rohdaten). Es kann weder als Ganzes zum Web-Client gehen noch
bei jedem Neuzeichnen vollständig per `drawImage` gezeichnet werden. Deshalb wird das Bild als **Kachelpyramide**
dargestellt (wie bei Kartendiensten; JQML hat für `Map` bereits Kachel-Laden, `Docs/JQML/Map.md`):

- **Server/C++:** Kacheldienst für `iimg::IBitmap`: Stufe 0 = Originalauflösung, jede weitere Stufe halbiert; Kacheln
  256 × 256 (oder 512 × 512) als PNG/JPEG. Fensterung/LUT (`icmm`) wird beim Erzeugen der Kachel angewendet; Parameter
  sind Teil der Kachel-URL, damit Browser- und Canvas-Cache greifen. Stufen werden bei Bedarf erzeugt und zwischengespeichert.
  Desktop: dieselbe URL-Form über einen `QQuickImageProvider` (`image://tiles/...`), Web: HTTP-Endpunkt.
- **SDL:** `ImageShape` bekommt alternativ zu `imageData` eine Kachelquelle:

```
type TiledImageSource {
	imageId: ID!
	imageSize: Point2d!          ## Größe in Pixeln (Stufe 0)
	tileSize: Int!
	levelCount: Int!
	urlTemplate: String!         ## z. B. ".../{imageId}/{level}/{x}/{y}?window={window}"
	window: String               ## Fensterung/LUT-Kennung
}
```

- **QML:** `TiledImageShape` in der Ebene `background`: wählt die Stufe aus dem Zoom (eine Kachelpixel ≈ ein
  Bildschirmpixel), berechnet die sichtbaren Kacheln aus `ScreenTransform`, lädt fehlende (`Canvas.loadImage`), zeigt bis
  dahin die gröbere Stufe gestreckt, und gibt Kacheln außerhalb eines Cache-Limits wieder frei (`Canvas.unloadImage`).
  Pro Neuzeichnen sind damit nur einige Dutzend Kacheln zu zeichnen, unabhängig von der Bildgröße.
- **LUT auf dem Client** (`getImageData`/`putImageData`) ist bei diesen Größen nicht sinnvoll und entfällt; eine
  Änderung von Fensterung/LUT lädt die sichtbaren Kacheln neu. WebGL ist nicht vorgesehen; JQML stellt nur die
  Qt-Canvas-API bereit (`Docs/JQML/Canvas.md`).
- Die LUT-Kalibrierung eines solchen Bildes (`CLUTCalibration2d`, 2 × float je Pixel ≈ 800 MB) geht nur als ausgedünntes
  Gitter zum Client (3.1, 3.3.4); bei Schritt 32 sind das ≈ 313 × 313 Punkte.

## 4. Abgrenzung zu Acf#277 (React + Konva)

| Kriterium | React + Konva | QML `GraphicsView` + JQML |
|---|---|---|
| Codebasen für Desktop und Web | zwei (Qt Widgets/QML + React) | eine |
| Bestehender Code | Neustart | ≈ 6500 Zeilen QML, SDL-Modell, Editor-Framework |
| Datenmodell | eigenes (Zustand) | SDL `imt2d`, aus C++ generiert, GQL-fähig |
| Stil/Controls | neues UI-Kit (Mantine/MUI) | `imtcontrols`, `Style`, `DesignScheme` |
| Standard-Transformer (Box) | fertig, aber anderes Verhalten als ACF | wird auf ACF-Verhalten umgestellt |
| Sonder-Ticker, nichtlineare Kalibrierung, Kachelpyramide, LUT | selbst entwickeln | selbst entwickeln (Abschnitte 3.3–3.5) |
| Risiko | Doppelpflege, zweiter Technologie-Stack | Canvas-Leistung in JS bei vielen Formen; Kachel-Laden in JQML |

Die 30–40 % Fachlogik aus Acf#277 fallen in beiden Fällen an. Mit QML entfällt zusätzlich der Aufbau eines zweiten Stacks.

## 5. Umsetzungsplan

Wegen der Bildgrößen kommen Kachelpyramide und Zeichenpuffer vor den neuen Formen.

| Phase | Inhalt | Ergebnis | Aufwand (grobe Schätzung) |
|---|---|---|---|
| 0 | Fehler aus 2.1 (ohne Ticker-Umbau); Factories für `Point2dShape`, `AnnulusSegmentShape`, `ShapeGroup`; Warnung bei unbekanntem Typ | SDL-Szenen werden vollständig und korrekt dargestellt | S (2–3 PT) |
| 1 | Bindung statt Kopie (3.3.1), `ScreenTransform` mit gecachter Inverse (3.3.3), `ShapeAttributes`; `imtqml2d` entfernen, `CGeometryConverters` + Tests | Bearbeitung auf der Leinwand landet im Modell und beim Server | M (8–12 PT) |
| 2 | Kacheldienst (C++, Desktop-Provider + Web-Endpunkt), Fensterung/LUT serverseitig, `TiledImageShape`, Zeichenpuffer (zwei Canvas), Navigator | 10000 × 10000-Bilder flüssig auf Desktop und Web | L (12–18 PT) |
| 3 | `Calibration.sdl`, `CCalibrationConverters`, QML-`Calibration2d` (affin, perspektivisch, Linse, LUT-Gitter, Kette), Ebene `calibration`, Gitter nach `CGeneralCalibrationShape`, Lineale, Koordinatenanzeige, exakte Messwerte vom Server | Kalibrierung wie in ACF/AcfSln | L (12–18 PT) |
| 4 | Ticker-Schnittstelle (3.3.2); `RectangleShape` und `BoundingBox` auf ACF-Verhalten; neue Formen `Annulus`, `AnnulusSegment`, `TubePolyline`, `Parallelogram`, `AffineTransformation`, `OrientedCircle`, `Spline`, `Pin`, `Star`, `DistanceTool`; gekrümmte Kanten unter Kalibrierung | Bearbeitung exakt wie `iview` | L (15–22 PT) |
| 5 | `imtgui/Shapes`: `ShapeParamsEditorBase`, `ShapeParamsEditor`, Editoren je Formtyp | Ersatz für `iqt2d::C*ParamsGuiComp`, Zwei-Wege-Sync | M (6–10 PT) |
| 6 | `addShapeModel` (`IViewExtender`), Aufräumen alter Pfade (`shapeMatrix`, kopierende Factories) | Erweiterbarkeit | S (3–5 PT) |

Die Schätzungen beruhen nur auf dieser Codeanalyse und sind vor der Planung im Team zu prüfen.

## 6. Tests

- C++ (organisiert wie in Acf): `Include/imt2d/Test` um Tests für `CGeometryConverters` und `CCalibrationConverters`
  erweitern (Hin- und Rückweg je `i2d`-/`icalib`-Typ).
- **Kalibrier-Konformität:** Ein C++-Test erzeugt mit den Original-Klassen aus AcfSln Referenzpunkte
  (`GetPositionAt`/`GetInvPositionAt`/`GetDistance` für affin, perspektivisch, Linse, Kette) als Testdaten; ein QML-Test
  rechnet dieselben Punkte mit `Calibration2d` und vergleicht (Toleranz ~1e-9; für das LUT-Gitter eine
  darstellungsgerechte Toleranz in Pixeln).
- QML: `Tests/QmlTest/imtcontrols` um `tst_GraphicsShapeFactory.qml` (jeder Typ der Union `GraphicsShape` erzeugt eine Form
  mit korrekten Werten), `tst_ControlPoints.qml` (Ticker und Grenzen je Form wie in der `iview`-Klasse, z. B. Rechteck-Ecke
  überschreitet die Gegenkante nicht), `tst_ScreenTransform.qml` und `tst_TiledImage.qml` (Stufenwahl, sichtbare Kacheln,
  Cache-Limit) erweitern.
- Web: dieselben Gallery-Seiten (`Impl/ImtControlsGallery`, `GraphicsViewPage.qml`) unter JQMLHost prüfen, mit einem
  10000 × 10000-Testbild; für die Leinwand reicht der Pixelvergleich aus `Tools/JQML/v5/tests/web` als Muster.

## 7. Entscheidungen

| Frage | Entscheidung | Folge im Vorschlag |
|---|---|---|
| Gedrehtes Rechteck? | Verhalten muss exakt wie in ACF sein. | `RectangleShape` wie `iview::CRectangleShape`: achsparallel, 4 Eck-Ticker, keine Drehung. Drehung nur bei den Typen, die sie in ACF haben (`CRectControlledShapeBase`, `CParallelogramShape`), mit denselben Schaltern; Transformationen ändern die Geometrie (3.3.2). |
| Nur affine Kalibrierung? | Nein, nichtlineare Kalibrierungen werden gebraucht (AcfSln). | Alle `icalib`-Modelle in SDL und QML; parametrische exakt, LUT als ausgedünntes Gitter, exakte Messwerte vom Server; gekrümmte Kanten und Gitter wie in ACF (3.1, 3.3.4). |
| Bildgrößen? | Sehr groß, 10000 × 10000 Pixel ist üblich. | Kachelpyramide mit serverseitiger Fensterung/LUT, Zeichenpuffer und Navigator; Phase 2 vor den neuen Formen (3.5, 5). |
| Modul für die Editoren? | `imtgui/Shapes`. | Neuer Ordner `Qml/imtgui/Shapes` (3.4). |

## 8. Offene Punkte

1. Kachelgröße (256 oder 512) und Bildformat der Kacheln (PNG verlustfrei oder JPEG kleiner) für 16-Bit-Quellen nach
   Fensterung.
2. Schritt des LUT-Gitters für den Client (Vorschlag 32 Pixel) und die zulässige Darstellungsabweichung.
3. Wo der Kacheldienst läuft: im bestehenden Server der Anwendung (GQL/HTTP) oder als eigene Komponente in einer `.acc`.
