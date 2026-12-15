# Предложение по реализации: функциональность `iview`/`iqt2d` в QML ImtCore

Статус: предложение; решения команды по открытым вопросам учтены (раздел 7). Фазы 0 и 1 реализованы в этом же PR
(ImagingTools/ImtCore#1370), фазы 2–6 — тоже; состояние — в разделе 5.1. Таблицы раздела 2 описывают исходное состояние до этих изменений.
Связь: ImagingTools/Acf#277 — «Architectural comparison of iview and iqt2d with web frameworks»

## 1. Исходная ситуация

Acf#277 описывает `iview` (2D-сцена, слои, экранное преобразование, калибровка, интерактивные фигуры с тикерами) и
`iqt2d` (встраивание в компоненты, формы параметров с двусторонней синхронизацией через `TShapeParamsGuiCompBase`) и
сравнивает их с вебом. Вывод там: веб даёт 60–70 % готового (Konva.js / react-konva), 30–40 % — предметная логика
(нестандартные тикеры, калибровка в мм, 16-битные изображения/LUT, формы параметров); рекомендуется React + Konva + Zustand.

Для ImtCore эта рекомендация напрямую не подходит, потому что в ImtCore уже есть:

- **QML-интерфейс, работающий на десктопе и в браузере.** JQML v5 воспроизводит `Canvas`/`Context2D` по Qt 6.12
  (`Docs/JQML/Canvas.md`). Один и тот же код Canvas рисует в Qt и в браузере.
- **2D-сцена на Canvas** в `Qml/imtcontrols/GraphicsView` (≈ 6500 строк QML): слои, матрицы, масштаб/панорамирование,
  выделение, тикеры ограничивающего прямоугольника с поворотом, редактирование точек, координатная сетка.
- **SDL-модель сцены** `Sdl/imt2d/1.0` (`PaintSystem.sdl`, `Geometry.sdl`, `PaintPrimitives.sdl`), из которой генерируются
  классы C++ и QML (`imt2dsdl`), а также `imt2d::CPaintConverters` (SDL ↔ `QPen`/`QBrush`).
- **Фреймворк редакторов параметров** в `Qml/imtgui/Params` (`ParamEditorBase`, `ComposedParamsGui`), реагирующий на
  `modelChanged(changeSet)` объектов SDL-QML.
- **Зависимость от AcfSln** (`imt3d` уже использует `AcfSln::icalib`, см.
  `Config/CMake/ImtCoreLibraryDependencies.cmake`). Модели калибровки из AcfSln в ImtCore доступны.

**Рекомендация:** не строить параллельно QML отдельный стек React/Konva, а целенаправленно развить `GraphicsView` в
«`iview` для QML». SDL-модель `imt2d` становится единственным источником данных (замена `imod::IModel`). Так получается
одна кодовая база для десктопа и веба и тот же стиль, что у остальных интерфейсов ImtCore (AGENTS.md, раздел 9).
Эталон поведения и отображения — **сами ACF/AcfSln**: тикеры, ограничения, возможность поворота и калибровка
переносятся из соответствующих классов `iview`/`icalib`, а не придумываются заново.

## 2. Текущее состояние: `iview`/`iqt2d` ↔ ImtCore

| Acf/AcfSln | ImtCore сейчас | Оценка |
|---|---|---|
| `CViewBase`, `CConsoleGui`, `CViewport` | `GraphicsView.qml`: Canvas, масштаб к курсору, панорамирование, Fit-to-View, полосы прокрутки, панели режимов | есть |
| `IViewLayer` (`LT_BACKGROUND`, `LT_INACTIVE`, `LT_ACTIVE`, `LT_TOOLS`) | `GraphicsLayer.qml`, слои `background`, `inactive`, `active`, `tools`; `createLayer()` | есть |
| Слой калибровки (`CCalibratedViewBase::GetCalibrationLayer`) | — | нет |
| `CScreenTransform` (с кэшированной обратной матрицей) | `CanvasMatrix`/`Matrix3x3`; `getScreenPosition()`/`getLogPosition()` в `GraphicsShapeBase` | есть, обратная матрица считается при каждом вызове |
| `i2d::ICalibration2d` + AcfSln `icalib`: `CAffineCalibration2d`, `CPerspectiveCalibration2d`, `CSimpleLensCorrection`, `CLUTCalibration2d`, `CNoneCalibration2d`, комбинированные калибровки | `hasCalibration` + `getCalibratedPosition()` как тождественное преобразование | только заглушка |
| Калиброванная сетка (`icalibgui::CGeneralCalibrationShape`, `SetGridInMm`, `SetMinGridDistance`), `IRuler` | `CoordinateGridShape` (шаг в пикселях, прореживание по уровням масштаба); линейка — только демо в Gallery | частично |
| `CRectangleShape`, `CCircleShape`, `CPolygonShape`, `CPolylineShape`, `CArcShape`, `CLabelShape`, `CImageShape` | `RectangleShape`, `CircleShape`, `PolygonShape`, `PolyLineShape`, `ArcShape`, `TextShape`, `ImageShape2d` | отрисовка есть, редактирование отличается от ACF (2.1) |
| `CAnnulusShape`, `CAnnulusSegmentShape` | `DiskSegmentShape` (отрисовка и проверка попадания есть) | отрисовка есть, своих тикеров нет |
| `CTubePolylineShape`, `CAffineTransformation2dShape`, `CParallelogramShape`, `COrientedCircleShape`, `CSplineShape`, `CPinShape`, `CStarShape`, `CDistanceToolShape` | — (`BezierCurveShape`/`QuadraticCurveShape` — заготовки по 8 строк) | нет |
| `CRectControlledShapeBase` (тикеры для Polygon, Polyline, TubePolyline, Spline) | `BoundingBox.qml`: 8 маркеров + поворот (средняя треть) для всех фигур | есть, но поведение другое |
| `ITouchable` (`TS_TICKER`, `TS_DRAGGABLE`, `TS_AREA`) | `isInside()`, `isInsideBoundingBox()`, `findNodeIndex()` | разрознено, нет общего состояния |
| `IMouseActionObserver`, `IDraggable` | `ControlArea` в `GraphicsView` раздаёт события всем фигурам активного слоя | есть |
| `IEditModeButtons` | `isSelectionMode`, `isEditMode`, `isPointsEditMode`, `isPointsAdditionMode`, `isPointsDeletionMode` | есть |
| `CPopupNavigator` | — | нет |
| `CDrawBuffer` | — (все слои, включая фоновое изображение, перерисовываются при каждом изменении) | нет |
| `imod::IModel` ↔ `IShape` (наблюдатель) | `GraphicsShapeFactoryManager`: SDL → QML-фигура **копируется один раз**; обратной записи нет | только в одну сторону |
| C++-мост `i2d` ↔ представление | `Include/imtqml2d`: заготовка (`dummy.h` «MUST be erased»), сборка в `Build/CMake/CMakeLists.txt:320` закомментирована | не используется |
| `TShapeParamsGuiCompBase`, `C*ParamsGuiComp` | `Qml/imtgui/Params` (общие редакторы), для фигур ничего | нет, основа есть |
| `CSceneBinderComp`, `IViewExtender` | фигуры добавляются императивно через `layer.addShape()` | нет |
| `CImageShape` + LUT (`icmm`) | `ImageShape2d` (`drawImage` целого изображения по URL/Base64), `CBitmapImageProvider` (`image://bitmap/...`), только 8 бит | не подходит для больших изображений (3.5) |

### 2.1 Найденные ошибки и отличия от ACF (фаза 0)

| Место | Проблема | Фаза 0 |
|---|---|---|
| `GraphicsShapeFactoryManager.qml` | Фабрика `AnnulusShape` читает `m_circle`, `m_beginAngle`, `m_endAngle`; по SDL поле называется `annulus`, а у `Annulus` нет углов. | исправлено |
| `GraphicsShapeFactoryManager.qml` | `center` задаётся массивом `[Qt.point(...)]`; `CircleShape`/`SegmentBaseShape` ожидают точку (`getScreenPosition(center)`). | исправлено |
| `GraphicsShapeFactoryManager.qml` | `Line2dShape` берёт цвет заливки вместо цвета пера. | исправлено |
| `GraphicsShapeFactoryManager.qml` | У фабрики `SegmentShape` нет SDL-типа, `createQmlShape()` пустая. | удалена |
| `PaintSystem.sdl` ↔ фабрики | `Point2dShape`, `AnnulusSegmentShape`, `ShapeGroup` входят в объединение `GraphicsShape`, но фабрик для них нет; неизвестные типы молча пропускаются. | фабрики добавлены (`PointShape` новая), предупреждение для неизвестного типа |
| `GraphicsShapeFactoryManager.qml` | Без `painter`, пера или кисти фабрики падают (painter в SDL необязателен); `ImageShape` получает неверный MIME-тип (`data:image/PNG`, для SVG нужен `image/svg+xml`). | исправлено |
| `PolygonShape.qml` | Опечатка `boderColor` (контур без цвета), `penAlpha`/`brashAlpha` не применяются, проверка попадания сравнивает экранную точку с логическими. | исправлено |
| `CircleShape.qml` | `getBoundingBoxWidth()`/`getBoundingBoxHeight()` возвращают радиус вместо диаметра. | исправлено |
| `GraphicsShapeBase.qml` (`drawComplex`) | Матрица фигуры записывается в общую матрицу слоя и искажает следующие фигуры. | исправлено |
| `RectangleShape.qml` + `BoundingBox.qml` | Прямоугольник получает 8 маркеров и поворот. В ACF `iview::CRectangleShape` выровнен по осям (`i2d::CRectangle`), имеет четыре угловых тикера, при перетаскивании сдвигается и **не** поворачивается. | фаза 4 |
| `BoundingBox.qml` (поворот/масштаб) | Преобразование попадает в `shapeMatrix`, а не в геометрию. В ACF (`CRectControlledShapeBase::CalcRotatedTransform`/`CalcScaleTransform`) аффинное преобразование применяется к точкам модели; в модели остаётся только геометрия. | фаза 4 |

## 3. Целевая картина

```
          ┌──────────────────────────────────────────────────────────────┐
          │  SDL imt2d (GraphicsModel, Shapes, Calibration2d)            │  ← единственный источник данных
          │  C++: сгенерированные классы + конвертеры i2d/icalib ↔ SDL   │
          │  QML: сгенерированные объекты с modelChanged(changeSet)       │
          └───────┬───────────────────────────────┬──────────────┬───────┘
                  │ привязка (чтение/запись)       │ привязка      │ тайлы (пирамида изображения)
          ┌───────▼──────────────────────┐   ┌────▼──────────────┐   ┌────▼───────────────────┐
          │ GraphicsView (imtcontrols)   │   │ imtgui/Shapes      │   │ Сервер/C++: сервис     │
          │  слои, ScreenTransform,      │   │ редакторы для      │   │ тайлов с окном/LUT     │
          │  калибровка, тикеры как в    │   │ каждого типа       │   │ (iimg, icmm)           │
          │  iview, фигуры по типам SDL  │   │ фигуры             │   │                        │
          └──────────────────────────────┘   └────────────────────┘   └────────────────────────┘
                     Десктоп: Qt Quick Canvas   |   Веб: JQML Canvas
```

Принцип: QML-фигура **больше не копирует значения**, а хранит ссылку на свой SDL-объект (`shapeModel`). Отрисовка читает
из модели, редактирование пишет в модель. Модель сообщает `modelChanged`, после чего представление перерисовывается, а
редактор обновляется. Это схема `TShapeParamsGuiCompBase` (`UpdateModel`/`UpdateGui`) без собственного кода синхронизации.

### 3.1 Модель (SDL `imt2d`)

Расширения в `Sdl/imt2d/1.0` с обратной совместимостью (только новые типы и необязательные поля):

- `Geometry.sdl`: типы для всех моделей `i2d`, которые отображает `iview`: `TubeNode`/`TubePolyline`, `Parallelogram`,
  `AffineTransformation2d`, `OrientedCircle`, `Position2d`, `Spline`, `Quadrangle`. Поля 1:1 как в классах `i2d`.
- `PaintSystem.sdl`: соответствующие типы `*Shape` в объединении `GraphicsShape`.
- Общие атрибуты фигуры как необязательное поле у каждого `*Shape`. Флаги редактирования называются и действуют как в
  `iview` (`CInteractiveShapeBase`, `CRectControlledShapeBase`, `CParallelogramShape`); флаг, которого класс ACF данного
  типа не знает, игнорируется:

```
type ShapeAttributes {
	id: ID                      ## стабильный идентификатор для выделения и обратной связи
	layer: String               ## "background" | "inactive" | "active" | "calibration" | "tools"
	calibrationId: ID           ## калибровка объекта (i2d::IObject2d::GetCalibration)
	isEditablePosition: Bool
	isEditableRotation: Bool    ## только типы, которые в iview можно поворачивать
	isEditableWidth: Bool
	isEditableHeight: Bool
	isEditableAngle: Bool       ## Parallelogram
	isProportionalScaled: Bool
}
```

- Новый `Calibration.sdl` с моделями калибровки из AcfSln `icalib`. Отображение, как в ACF, идёт из логических координат
  (например, мм) в пиксели изображения (`GetPositionAt`); обратное — `GetInvPositionAt`:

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

## CLUTCalibration2d: оригинал — изображение PF_XY32 с одной измерительной точкой на пиксель.
## Клиенту передаётся только прореженная сетка (см. 3.3.4).
type LutCalibrationGrid {
	imageSize: Point2d!                 ## размер исходной LUT в пикселях
	step: Int!                          ## шаг узлов сетки в пикселях
	columns: Int!
	rows: Int!
	values: [Double]!                   ## x,y для каждого узла, по строкам; NaN = не определено
}

union CalibrationModel = AffineCalibration2d | PerspectiveCalibration2d | SimpleLensCorrection | LutCalibrationGrid

type Calibration2d {
	id: ID!
	chain: [CalibrationModel]!          ## один элемент или комбинация (CreateCombinedCalibration) в порядке применения
	argumentArea: Rectangle2d
	resultArea: Rectangle2d
	argumentUnit: UnitInfo
	resultUnit: UnitInfo
}
```

  `GraphicsModel` получает `calibrations: [Calibration2d]` и `displayCalibrationId: ID`
  (`CCalibratedViewBase::SetDisplayCalibration`).

### 3.2 C++-мост

- `Include/imtqml2d` (заготовка, не собирается) удалить и заменить конвертерами в `imt2d` по образцу `CPaintConverters`:
  - `imt2d::CGeometryConverters` с `ToSdl*/FromSdl*` для `i2d::CRectangle`, `CCircle`, `CAnnulus`, `CAnnulusSegment`,
    `CPolygon`, `CPolyline`, `CTubePolyline`, `CParallelogram`, `CAffineTransformation2d`, `COrientedCircle`, `CSpline`,
    `CQuadrangle`, `CLine2d`, `CPosition2d`;
  - `imt2d::CCalibrationConverters` для `icalib::CAffineCalibration2d`, `CPerspectiveCalibration2d`,
    `CSimpleLensCorrection`, `CLUTCalibration2d` (прореживание до `LutCalibrationGrid`), `CNoneCalibration2d` и
    комбинаций. Для этого `imt2d` получает зависимость `AcfSln::icalib` (в ImtCore уже используется для `imt3d`).
- Доставка через существующий путь GQL/SDL (Representation-Controller, который отдаёт `GraphicsModel` и принимает
  изменения). Десктоп и веб используют один путь; прямая привязка QObject из `imtqml2d` не нужна.
- Точные вычисления (`ExactnessMode::EM_EXACT`, например измерения при LUT-калибровке) выполняет сервер оригинальным
  классом `icalib`; клиент считает для отображения (`EM_VISUAL`). Схема `CalibrationMeasurement.sdl`: `GetCalibration`
  (калибровка для отображения), `TransformPositions` и `MeasureDistances` (точно, в обе стороны); контроллер
  `imt2dgql::CCalibrationControllerComp` берёт калибровки из `IObjectCollection`, расчёт — `imt2d::CCalibrationMeasurements`;
  на клиенте — `GqlCalibrationService`.
- Изображения приходят тайлами из сервиса тайлов (3.5).

### 3.3 Представление (`Qml/imtcontrols/GraphicsView`)

1. **Привязка вместо копии** (реализовано в фазе 1). Фигура хранит свой SDL-элемент (`GraphicsShapeBase.shapeModel`) и
   создавшую её фабрику (`shapeFactory`). Фабрика (`GraphicsShapeFactoryBase`) реализует оба направления:
   `updateQmlShape(shape, item)` (модель → фигура) и `updateShapeModel(shape, item)` (фигура → модель).
   - Фигура подписана на `modelChanged` своего элемента: изменение модели сразу показывается (`updateFromModel()`).
   - После правки на холсте (отпускание мыши, добавление/удаление узла) `GraphicsView` вызывает `updateModel()` у
     выделенных фигур. Запись идёт одной транзакцией (`beginChanges`/`endChanges`) — одно уведомление на правку;
     неизменённые значения изменений не порождают (углы вне 0..2π, например, остаются в модели как были).
   - Координаты записываются локальными: смещение `ShapeGroup.origin` хранится в `GraphicsShapeBase.origin` (с фазы 6;
     раньше — в `shapeMatrix`) и в элемент не попадает.
   - Добавление/удаление элементов в `GraphicsModel.shapes` пересоздаёт фигуры (один раз на серию изменений).
   - Слой фигуры — как `CViewBase::ConnectShape` (см. п. 8): `ShapeAttributes.layer`, иначе слой по умолчанию её класса
     `iview`.
   - Свойства QML-фигур (`points`, `center`, `radius` …) сохранены, поэтому фигуры без SDL работают как раньше.
2. **Тикеры точно как в ACF.** Каждая QML-фигура перенимает тикеры, проверку попадания, курсор и ограничения своего
   класса `iview`. Поворот, масштабирование и сдвиг всегда меняют геометрию в модели (`shapeMatrix` больше нет).
   Технически `GraphicsShapeBase` получает единый интерфейс; `GraphicsView` одинаково для всех фигур берёт на себя
   проверку попадания, подсветку, курсор и перетаскивание (состояния как в `ITouchable`):

```qml
// GraphicsShapeBase: новые переопределяемые функции
function getControlPoints(){
	// список объектов: id, point (логическая), tickerType (как iview::IColorSchema::TickerType), cursorShape
	return []
}

function moveControlPoint(pointId, logPosition){
}
```

   | QML-фигура | Образец в ACF | Поведение (перенимается из ACF) |
   |---|---|---|
   | `RectangleShape` | `CRectangleShape` | 4 угловых тикера, перетаскивание площади сдвигает, без поворота; угол не может перейти противоположную сторону |
   | `PolygonShape`, `PolyLineShape`, `TubePolylineShape`, `SplineShape` | `CRectControlledShapeBase` | 4 угла, 4 середины сторон, центр, 2 тикера поворота; флаги поворот/ширина/высота/пропорционально; редактирование узлов как в `CPolygonShape`/`CPolylineShape` |
   | `ParallelogramShape` | `CParallelogramShape` | 4 узла; флаги поворот/ширина/высота/угол |
   | `CircleShape`, `AnnulusShape`, `AnnulusSegmentShape`, `OrientedCircleShape` | одноимённые классы `iview` | тикеры центра, радиусов и углов как там |
   | `AffineTransformationShape` | `CAffineTransformation2dShape` | 5 активных управляющих точек, включаются по отдельности (`SetActiveControlPoints`) |
   | `PinShape`, `StarShape`, `DistanceToolShape` | одноимённые классы `iview` | как там; результат измерения в единицах калибровки |

   Нынешний `BoundingBox` становится QML-аналогом `CRectControlledShapeBase` и используется только фигурами, которые в
   ACF наследуются от него. Пример фигуры с собственными тикерами:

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

   (Количество и положение тикеров здесь только намечены; определяющим является `iview::CAnnulusSegmentShape`.
   `getPointOnCircle` — новая функция в `AnalyticGeometry`.)
3. **Кэш экранного преобразования** (реализовано в фазе 1): `GraphicsShapeBase.getScreenTransform()` хранит
   View × Layer × Shape и обратную матрицу и пересчитывает их только при изменении одной из трёх матриц (сравнение по
   значениям, так как `CanvasMatrix` меняется и на месте). `getScreenPosition()`/`getLogPosition()` больше не умножают и
   не обращают матрицы для каждой точки.
4. **Калибровка как в ACF/AcfSln.**
   - Новый QML-объект `GraphicsCalibration2d` в `imtcontrols/GraphicsView` (имя `Calibration2d` занято QML-типом
     SDL-модуля) с `getPositionAt(logPosition)`,
     `getInvPositionAt(pixelPosition)`, `getDistance(p1, p2)`, `getLocalTransform(logPosition)`, реализованными для каждого
     типа модели по формулам AcfSln:
     - аффинная: матрица;
     - перспективная: `affinePart · p / (perspAxis · p + 1)`, обратное — через систему 2×2, как в
       `CPerspectiveCalibration2d::GetInvPositionAt`;
     - коррекция объектива: `opticalCenter + p · (1 + distortionFactor · |p|) · scaleFactor`, обратное — через квадратное
       уравнение, как в `CSimpleLensCorrection::GetInvPositionAt`;
     - LUT: билинейная интерполяция по прореженной сетке (пиксель → логические координаты); прямое направление
       (логические → пиксель) — начальная точка (предыдущий результат или ближайший узел) и шаги Ньютона. Для отображения этого достаточно; точные измерения
       приходят с сервера (3.2);
     - цепочка: последовательное применение звеньев.
   - `GraphicsShapeBase.getScreenPosition(log)` = `ScreenTransform(calibration.getPositionAt(log))`, как
     `iview::CShapeBase::GetScreenPosition` (режим `STM_SHAPE`). Калибровка берётся только из
     `ShapeAttributes.calibrationId` (группа передаёт её дочерним фигурам); без неё позиция не меняется, как в ACF.
     Калибровка отображения (`displayCalibrationId`, `CCalibratedViewBase::SetDisplayCalibration`) действует только на
     сетку, линейки и отображение координат.
   - При нелинейной калибровке прямые рёбра рисуются изогнутыми, как в ACF: прямоугольник строит управляющие точки Безье
     по локальной производной (`CRectangleShape::CalcPoints`); остальные фигуры — как их класс `iview`.
   - Слой `calibration` (индекс 1, над `background`, как в `CCalibratedViewBase`) с `CalibrationGridShape`: перенос `icalibgui::CGeneralCalibrationShape::Draw`
     (обратная проекция видимой области 11 × 11, шаг сетки `10^ceil(log10(minGridDistance))` с уровнями 5/10 или 2/20,
     узлы через `getPositionAt`, три пера). Плюс линейки `GraphicsViewRuler` сверху и слева (модель `IRuler`, доступ как
     `IViewRulersAccessor`), которые `CalibrationGridShape` заполняет при отрисовке, как калибровочные фигуры `icalibgui`;
     и положение мыши в физических единицах (`cursorLogPosition`, `cursorPositionText`).
5. **Буфер отрисовки** (`CDrawBuffer`), из-за размеров изображений обязателен: два `Canvas` друг над другом — нижний
   `background`+`calibration` (фоновый буфер `CViewBase` до `lastBackgroundLayerIndex`; перерисовка только при
   масштабе/панорамировании/смене изображения/новом тайле), верхний `inactive`+`active`+`tools` (при каждом
   взаимодействии). В JQML каждый `Canvas` — отдельный DOM-canvas, поэтому подход работает на обеих платформах.
   Реализация: `GraphicsView.bufferCanvas` рисует слои с индексом до `lastBackgroundLayerIndex`;
   он перерисовывается, только когда меняется ключ «ревизия буфера + масштаб + сдвиг + размер», а ревизию повышают
   изменения фигур и слоёв этих слоёв (`requestLayerPaint`), загрузка изображений и смена модели или стиля.
6. **Навигатор** (`CPopupNavigator`): маленький `Canvas` с самым грубым уровнем пирамиды изображения и прямоугольником
   видимой области. Реализация: `GraphicsViewNavigator` (`GraphicsView.isNavigatorVisible`, `navigatorShape`) показывает
   обзорный тайл `TiledImageShape2d` (самый грубый уровень, остаётся загруженным); видимая область — перетаскиваемый
   прямоугольник, щелчок или перетаскивание центрирует вид (`GraphicsView.centerOn`).
7. **Расширение вместо императивного добавления** (`IViewExtender`): `GraphicsView.addShapeModel(graphicsModel, isBackground)`,
   чтобы несколько модулей могли подключать свои `GraphicsModel` к одному представлению; `isBackground` — флаг
   `SF_BACKGROUND` из `iqt2d::TViewExtenderCompBase` (фигура, не относящаяся к фону, попадает в `inactive`).
8. **Слои как в `CViewBase`/`CCalibratedViewBase`.** `insertDefaultLayers()` создаёт снизу вверх `background`,
   `calibration`, `inactive`, `active`, `tools`; `insertLayer(layer, index)`/`removeLayer(index)`/`createLayer(id, index)`
   ведут себя как `InsertLayer`/`RemoveLayer` (−1 — наверх). Фоновый буфер — слои до `lastBackgroundLayerIndex`
   (`background` и `calibration`). Мышь получают только выбираемые слои (`GraphicsLayer.isActive`, как
   `ISelectableLayer`/`CInteractiveViewLayer`) сверху вниз, в слое — сначала выделенные фигуры; `inactive`, `background`
   и `calibration` только рисуют (`CViewLayer`). Невидимый слой (`GraphicsLayer.visible`, `IViewLayer::SetVisible`) не
   рисуется и не получает мышь. Фигура модели подключается как в `ConnectShape`: тип слоя — `ShapeAttributes.layer`
   (или её `ShapeGroup`), иначе тип фабрики (`TiledImageShape` — `background`, как `CImageViewComp`), иначе умолчание
   класса — интерактивная фигура (`hasTickers`, `CInteractiveShapeBase`) в `active`, остальные (`CShapeBase`) в
   `inactive`; неинтерактивная фигура никогда не попадает в `active`, а в `inactive`. Слои `calibration`, `tools` и любые
   другие фигуры модели не принимают (фигура не создаётся, предупреждение).

### 3.4 Редакторы параметров: новый модуль `imtgui/Shapes`

Замена `iqt2d::C*ParamsGuiComp`. Новая папка `Qml/imtgui/Shapes` (записи в `Qml/imtgui/qmldir` и `.qrc`), для каждого
SDL-типа фигуры свой редактор, устроенный как редакторы в `Qml/imtgui/Params` (собственные контролы, без Quick Controls,
обращения через `id`):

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

- Состав: `ShapeParamsEditorBase`, `ShapeParamsEditor` (выбирает редактор по `__typename`, как
  `ComposedParamsGui.getEditorComp`) и `Rectangle2dParamsEditor`, `CircleParamsEditor`, `AnnulusParamsEditor`,
  `AnnulusSegmentParamsEditor`, `PolygonParamsEditor`, `PolylineParamsEditor`, `Line2dParamsEditor`,
  `QuadrangleParamsEditor`, `TubePolylineParamsEditor`, `AffineTransformationParamsEditor`, `Position2dParamsEditor` —
  тот же список, что в `iqt2d`.
- Координаты модели — логические координаты калибровки (как в ACF). `getDisplayValue`/`getModelValue` применяют только
  коэффициент отображения единицы (`UnitInfo.displayMultiplicationFactor`).
- Холст и форма пишут в один и тот же SDL-объект, поэтому синхронизированы без дополнительного кода.

### 3.5 Большие изображения (до 10000 × 10000 пикселей и больше) и LUT

Изображение такого размера — 100 мегапикселей (200 МБ сырых данных при 16 битах). Его нельзя ни передать веб-клиенту
целиком, ни рисовать полностью через `drawImage` при каждой перерисовке. Поэтому изображение отображается как
**пирамида тайлов** (как у картографических сервисов; в JQML для `Map` загрузка тайлов уже есть, `Docs/JQML/Map.md`):

- **Сервер/C++:** сервис тайлов для `iimg::IBitmap`: уровень 0 — исходное разрешение, каждый следующий уровень вдвое
  меньше; тайлы 256 × 256 (или 512 × 512) в PNG/JPEG. Окно применяется при создании тайла, LUT (`icmm::IColorTransformation`,
  как `iview::CImageShape::SetLookupTableToImage`: 256 уровней серого → таблица цветов, тайл `Indexed8`) — при выдаче,
  поэтому смена LUT не пересоздаёт пирамиду; параметры входят в URL тайла (`?window=…&lut=…`), чтобы работали кэш
  браузера и Canvas. Уровни создаются по требованию и кэшируются. LUT задаются в контроллере (`LookupTables`,
  `LookupTableIds`, `LookupTableNames`), их список отдаёт запрос `GetLookupTables`.
  Десктоп и веб: GraphQL-контроллер `imt2dgql::CImageTileControllerComp` (схема `ImageTiles.sdl`, запросы
  `GetTiledImageSource` и `GetImageTiles`) отдаёт тайлы пачками в base64; на клиенте их запрашивает
  `GqlImageTileLoader`. Дополнительно для десктопа есть `QQuickImageProvider` (`image://tiles/...`).
- **SDL:** `ImageShape` получает вместо `imageData` источник тайлов:

```
type TiledImageSource {
	imageId: ID!
	imageSize: Point2d!          ## размер в пикселях (уровень 0)
	tileSize: Int!
	levelCount: Int!
	urlTemplate: String!         ## пусто = тайлы через GraphQL; иначе ".../{imageId}/{level}/{x}/{y}?window={window}&lut={lut}"
	window: String               ## окно "lower,upper"
	lut: ID                      ## LUT, раскрашивающая серые тайлы после окна
}
```

- **QML:** `TiledImageShape2d` (фигура для SDL-типа `TiledImageShape`) в слое `background`: выбирает уровень по масштабу (пиксель тайла ≈ пиксель экрана),
  вычисляет видимые тайлы из `ScreenTransform`, загружает недостающие (`Canvas.loadImage`), до загрузки показывает
  растянутый более грубый уровень и освобождает тайлы сверх лимита кэша (`Canvas.unloadImage`). За одну перерисовку
  рисуется лишь несколько десятков тайлов независимо от размера изображения.
- **LUT на клиенте** (`getImageData`/`putImageData`) при таких размерах не имеет смысла и не делается; изменение окна/LUT
  перезагружает видимые тайлы. WebGL не предусмотрен; JQML даёт только API Qt Canvas (`Docs/JQML/Canvas.md`).
- LUT-калибровка такого изображения (`CLUTCalibration2d`, 2 × float на пиксель ≈ 800 МБ) передаётся клиенту только как
  прореженная сетка (3.1, 3.3.4); при шаге 32 это ≈ 313 × 313 узлов.

## 4. Сравнение с Acf#277 (React + Konva)

| Критерий | React + Konva | QML `GraphicsView` + JQML |
|---|---|---|
| Кодовые базы для десктопа и веба | две (Qt Widgets/QML + React) | одна |
| Существующий код | начинать заново | ≈ 6500 строк QML, SDL-модель, фреймворк редакторов |
| Модель данных | своя (Zustand) | SDL `imt2d`, генерируется из C++, готова для GQL |
| Стиль/контролы | новый UI-кит (Mantine/MUI) | `imtcontrols`, `Style`, `DesignScheme` |
| Стандартный трансформер (рамка) | готов, но поведение отличается от ACF | переводится на поведение ACF |
| Нестандартные тикеры, нелинейная калибровка, пирамида тайлов, LUT | разрабатывать самим | разрабатывать самим (разделы 3.3–3.5) |
| Риск | двойная поддержка, второй технологический стек | производительность Canvas в JS при большом числе фигур; загрузка тайлов в JQML |

30–40 % предметной логики из Acf#277 нужны в обоих случаях. С QML дополнительно не нужно строить второй стек.

## 5. План реализации

Из-за размеров изображений пирамида тайлов и буфер отрисовки идут раньше новых фигур.

| Фаза | Содержание | Результат | Трудоёмкость (грубая оценка) |
|---|---|---|---|
| 0 | Ошибки из 2.1 (без переделки тикеров); фабрики для `Point2dShape`, `AnnulusSegmentShape`, `ShapeGroup`; предупреждение для неизвестного типа | SDL-сцены отображаются полностью и правильно | S (2–3 чел.-дня) — **реализовано** |
| 1 | Привязка вместо копии (3.3.1), `ScreenTransform` с кэшированной обратной матрицей (3.3.3), `ShapeAttributes`; удалить `imtqml2d`, `CGeometryConverters` + тесты | редактирование на холсте попадает в модель и на сервер | M (8–12 чел.-дней) — **реализовано** |
| 2 | Сервис тайлов (C++, провайдер для десктопа + GraphQL-контроллер), окно/LUT на сервере, `TiledImageShape`, буфер отрисовки (два Canvas), навигатор | изображения 10000 × 10000 плавно на десктопе и в вебе | L (12–18 чел.-дней) — **реализовано** |
| 3 | `Calibration.sdl`, `CCalibrationConverters`, QML-`GraphicsCalibration2d` (аффинная, перспективная, объектив, LUT-сетка, цепочка), слой `calibration`, сетка по `CGeneralCalibrationShape`, линейки, отображение координат, точные измерения с сервера | калибровка как в ACF/AcfSln | L (12–18 чел.-дней) — **реализовано** (изогнутые рёбра — вместе с фигурами фазы 4) |
| 4 | Интерфейс тикеров (3.3.2); `RectangleShape` и `BoundingBox` на поведение ACF; новые фигуры `Annulus`, `AnnulusSegment`, `TubePolyline`, `Parallelogram`, `AffineTransformation`, `OrientedCircle`, `Spline`, `Pin`, `Star`, `DistanceTool`; изогнутые рёбра при калибровке | редактирование точно как в `iview` | L (15–22 чел.-дня) — **реализовано** |
| 5 | `imtgui/Shapes`: `ShapeParamsEditorBase`, `ShapeParamsEditor`, редакторы для каждого типа фигуры | замена `iqt2d::C*ParamsGuiComp`, двусторонняя синхронизация | M (6–10 чел.-дней) — **реализовано** |
| 6 | `addShapeModel` (`IViewExtender`), удаление старых путей (`shapeMatrix`, копирующие фабрики) | расширяемость | S (3–5 чел.-дней) — **реализовано** |

Оценки основаны только на этом анализе кода и должны быть проверены командой перед планированием.

### 5.1 Состояние реализации

| Фаза | Что сделано | Где |
|---|---|---|
| 0 | Исправлены ошибки из 2.1 (кроме тикеров `RectangleShape`/`BoundingBox`, это фаза 4); фабрики для всех членов `GraphicsShape`, включая `Point2dShape` (новая `PointShape`), `AnnulusSegmentShape` и `ShapeGroup`; предупреждение для неизвестного типа | `Qml/imtcontrols/GraphicsView`, `Tests/QmlTest/imtcontrols/tst_GraphicsShapeFactory.qml` |
| 1 | Двусторонняя привязка (3.3.1); кэш экранного преобразования (3.3.3); `ShapeAttributes` в SDL и выбор слоя; `imt2d::CGeometryConverters` (`i2d` ↔ `Geometry.sdl`) с тестами; `Include/imtqml2d` удалён | `Qml/imtcontrols/GraphicsView`, `Sdl/imt2d/1.0/PaintSystem.sdl`, `Include/imt2d`, `Tests/QmlTest/imtcontrols/tst_GraphicsShapeScreenTransform.qml` |
| 2 | SDL `TiledImageSource`/`TiledImageShape`; QML `TiledImageShape2d` (выбор уровня, только видимые тайлы, более грубый уровень до загрузки, лимит кэша, перезагрузка при смене окна); `imt2d::CBitmapTileGenerator` (пирамида из `iimg::IBitmap`, окно для 16/32 бит и float) и `imt2d::CBitmapTileService` (адресация как в `urlTemplate`, заполнение `TiledImageSource`); `imtqml::CBitmapTileImageProvider` (`image://tiles/...`); GraphQL-интерфейс тайлов: схема `ImageTiles.sdl` (`GetTiledImageSource`, `GetImageTiles` — пачка тайлов одного изображения и окна), контроллер `imt2dgql::CImageTileControllerComp` (изображения из `IObjectCollection`, LRU-кэш пирамид, лимит тайлов на запрос, PNG/JPEG) и пакет `Imt2dGqlPck`; QML `GqlImageTileLoader` (собирает тайлы в пачки, грубые уровни первыми, лимит параллельных запросов) и свойство `tileLoader` у `TiledImageShape2d`/фабрики; LUT (`icmm::IColorTransformation`) на сервере: `CBitmapTileGenerator::SetColorTransformation`, LUT по ID в `CBitmapTileService` и контроллере, `GetLookupTables`, `TiledImageShape2d.lutId`; буфер отрисовки (`bufferCanvas` для `background`/`inactive`); навигатор `GraphicsViewNavigator` | `Qml/imtcontrols/GraphicsView/TiledImageShape2d.qml`, `Qml/imtcontrols/GraphicsView/GraphicsView.qml`, `Qml/imtcontrols/GraphicsView/GraphicsViewNavigator.qml`, `Qml/imtguigql/GqlImageTileLoader.qml`, `Sdl/imt2d/1.0/ImageTiles.sdl`, `Include/imt2d`, `Include/imt2dgql`, `Impl/Imt2dGqlPck`, `Include/imtqml`, `Tests/QmlTest/imtcontrols/tst_TiledImageShape2d.qml`, `Tests/QmlTest/imtguigql/tst_GqlImageTileLoader.qml`, `Tests/QmlTest/imtcontrols/tst_GraphicsViewNavigator.qml` |
| 3 | SDL `Calibration.sdl` (аффинная, перспективная, объектив, LUT-сетка, цепочка, области и единицы), `GraphicsModel.calibrations`/`displayCalibrationId`; `imt2d::CCalibrationConverters` (AcfSln `icalib` ↔ SDL, восстановление калибровки из SDL) с опорными значениями; QML `GraphicsCalibration2d` (прямое/обратное преобразование, расстояние, локальное преобразование по формулам AcfSln); калибровка фигур по `calibrationId`; `CalibrationGridShape` (перенос `CGeneralCalibrationShape`) в слое `calibration` по калибровке отображения; линейки `GraphicsViewRuler` (`IRuler`) и отображение координат в `GraphicsView`; точные измерения на сервере: `CalibrationMeasurement.sdl`, `imt2d::CCalibrationMeasurements`, `imt2dgql::CCalibrationControllerComp` (пакет `Imt2dGqlPck`), QML `GqlCalibrationService` | `Sdl/imt2d/1.0/Calibration.sdl`, `Sdl/imt2d/1.0/CalibrationMeasurement.sdl`, `Include/imt2d/CCalibrationConverters.*`, `Include/imt2d/CCalibrationMeasurements.*`, `Include/imt2dgql`, `Qml/imtcontrols/GraphicsView/GraphicsCalibration2d.qml`, `Qml/imtcontrols/GraphicsView/CalibrationGridShape.qml`, `Qml/imtcontrols/GraphicsView/GraphicsViewRuler.qml`, `Qml/imtguigql/GqlCalibrationService.qml`, `Tests/QmlTest/imtcontrols/tst_GraphicsCalibration2d.qml`, `Tests/QmlTest/imtcontrols/tst_GraphicsViewRuler.qml`, `Tests/QmlTest/imtguigql/tst_GqlCalibrationService.qml` |
| 4 | Интерфейс тикеров (`hasTickers`): состояния касания `ITouchable`, диспетчеризация мыши как в `CInteractiveViewLayer` (сначала выделенные фигуры, тикеры только у выделенных, перетаскивание всех выделенных, запись в модель в конце перетаскивания), режим редактирования вида как `ISelectable::EditMode` (по умолчанию «нет», как в `CViewBase`), правая кнопка только для фигур с тикерами; тикеры и цвета `IColorSchema`/`CColorSchemaBase` в `DesignScheme`; флаги редактирования из `ShapeAttributes`; `RectangleShape` как `CRectangleShape`; `RectControlledShapeBase` как `CRectControlledShapeBase` (рамка с тикерами размера, сторон и поворота); `PolygonShape` как `CPolygonShape`/`CPolylineShape` (`isPolyline`; перемещение, вставка и удаление узлов, правая кнопка размыкает ломаную); `PinShape` как `CPinShape`; `CircleShape` как `CCircleShape`; `AnnulusShape` как `CAnnulusShape`/`CAnnulusSegmentShape` (`isSegment`, углы модели в радианах); новые типы SDL `OrientedCircle`, `Affine2d`, `Spline2d`, `TubePolyline2d` с конвертерами C++ и фигуры `OrientedCircleShape` (`CircleShape` с `isOrientationVisible`), `StarShape` (`CStarShape`), `SplineShape` (`CSplineShape`, коэффициенты `CSpline`), `ParallelogramShape` (`CParallelogramShape`), `AffineTransformationShape` (`CAffineTransformation2dShape`), `TubePolylineShape` (`CTubePolylineShape`); инструмент `DistanceToolShape` (`CDistanceToolShape`, `GraphicsView.isDistanceMeasureToolActive`) | `Qml/imtcontrols/GraphicsView/GraphicsShapeBase.qml`, `GraphicsView.qml`, `RectangleShape.qml`, `RectControlledShapeBase.qml`, `PolygonShape.qml`, `PinShape.qml`, `CircleShape.qml`, `AnnulusShape.qml`, `StarShape.qml`, `SplineShape.qml`, `ParallelogramShape.qml`, `AffineTransformationShape.qml`, `TubePolylineShape.qml`, `DistanceToolShape.qml`, `Qml/imtcontrols/Base/DesignScheme.qml`, `Sdl/imt2d/1.0/Geometry.sdl`, `PaintSystem.sdl`, `Include/imt2d/CGeometryConverters.*`, `Tests/QmlTest/imtcontrols/tst_ControlPoints.qml`, `tst_PolygonShapeEditing.qml`, `tst_CircleShapeEditing.qml`, `tst_IviewShapes.qml` |
| 5 | Новый модуль `Qml/imtgui/Shapes`: `ShapeParamsEditorBase` (редактирует SDL-элемент фигуры на месте, единица из калибровки фигуры — `calibration` или `calibrationProvider` по `ShapeAttributes.calibrationId`, иначе `defaultUnitName`; значение пишется, только если отличается в показанных знаках), `ShapeParamsEditor` (выбор по `__typename`, `editorComps` для своих типов), `ShapeValueInput`, `ShapeNodeListEditor` (таблица узлов `TPolygonBasedParamsGuiComp`: вставка перед выбранным узлом или в конец, удаление выбранного); редакторы `Position2dParamsEditor` (`Point2dShape`, `StarShape`), `Line2dParamsEditor`, `Rectangle2dParamsEditor`, `CircleParamsEditor` (и `OrientedCircleShape`), `AnnulusParamsEditor`, `AnnulusSegmentParamsEditor` (углы в градусах), `PolygonParamsEditor` (с «замкнут»), `PolylineParamsEditor` (и `Spline2dShape`), `TubePolylineParamsEditor`, `ParallelogramParamsEditor`, `AffineTransformationParamsEditor` | `Qml/imtgui/Shapes`, `Qml/imtgui/qmldir`, `Qml/imtgui/imtguiqml.qrc`, `Tests/QmlTest/imtgui/tst_ShapeParamsEditors.qml` |
| 6 | `GraphicsView.addShapeModel(graphicsModel, isBackground)`/`removeShapeModel`/`getShapeModelManager` (`IViewExtender::AddItemsToScene`/`RemoveItemsFromScene`): у каждой модели свой `GraphicsShapeFactoryManager` (`isBackground`, `isDisplayCalibrationOwner`), обновление модели заменяет только её фигуры (`removeBoundShapes` вместо очистки слоя); смещение `ShapeGroup.origin` — свойство фигуры `origin` вместо `shapeMatrix` | `Qml/imtcontrols/GraphicsView/GraphicsView.qml`, `GraphicsShapeFactoryManager.qml`, `GraphicsShapeBase.qml`, `BoundingBox.qml`, `Tests/QmlTest/imtcontrols/tst_GraphicsViewShapeModels.qml`, `tst_GraphicsShapeFactory.qml`, `tst_GraphicsShapeScreenTransform.qml` |

Не входит в фазу 1 и остаётся за приложением: передача изменённой `GraphicsModel` на сервер идёт по существующему пути
GQL/SDL приложения (Representation-Controller); общего контроллера для `GraphicsModel` в ImtCore пока нет. Флаги
редактирования из `ShapeAttributes` передаются, но действуют только с тикерами фазы 4. `CGeometryConverters` пока
покрывает типы, которые уже есть в `Geometry.sdl`; новые типы (`TubePolyline`, `Parallelogram` …) добавляются вместе с их
фигурами в фазе 4.

Фаза 2: окно тайла — `lower,upper` в значениях пикселей, LUT — ID из `GetLookupTables` (`GqlImageTileLoader.loadLookupTables`)
в `TiledImageShape2d.lutId`; неизвестная LUT — ошибка запроса, а не серый тайл. Приложение подключает
`ImageTileController` к своей коллекции изображений и LUT и передаёт `GqlImageTileLoader` в
`GraphicsShapeFactoryManager.tileLoader`. Буфер отрисовки включён по умолчанию (`isDrawBufferEnabled`); фигуры слоёв
`inactive`, `active` и `tools` при взаимодействии перерисовывают только верхний `Canvas` (буферизуются `background` и
`calibration`, как в `CCalibratedViewBase`).

Фаза 3: линейки размечаются там, где линии сетки калибровки отображения пересекают края вида (уровни и шаг как у сетки);
нелинейная калибровка отслеживается по участкам, при повороте больше 45° оси линеек меняются местами (как в
`CPerspectiveCalibrationShape`). Без калибровки отображения линейки показывают пиксели. Изогнутые рёбра при нелинейной
калибровке идут вместе с тикерами в фазе 4 (прямоугольник, окружность и кольцо уже рисуются кривыми через калиброванные
точки, как в `CRectangleShape::CalcPoints` и `CCircleShape::Draw`). Комбинация из SDL восстанавливается
в C++ только для чисто аффинной цепочки (как `CreateCombinedCalibration`); LUT-сетка в C++ не восстанавливается — на
сервере остаётся исходная `CLUTCalibration2d`.

Фаза 4: фигуры с `hasTickers` обрабатываются новой диспетчеризацией, остальные (графики, галерея) — прежним путём с
`BoundingBox`. Режимы `GraphicsView` соответствуют `ISelectable::EditMode`: `isSelectionMode` — «нет» (фигура
перемещается и преобразуется рамкой), `isPointsEditMode` — перемещение узлов, `isPointsAdditionMode` — вставка,
`isPointsDeletionMode` — удаление. Как в ACF, касание невыделенной фигуры только выделяет её (и сразу начинает
перетаскивание, если она касается на линии); тикеры работают со второго нажатия. Ширина касания линии — 4 пикселя экрана
(`GetLogicalLineWidth`), у прямоугольника, окружности и кольца она пересчитывается в логические единицы с учётом
калибровки (`GetLocalLineWidth`). Замкнутый `Polygon2d` — `CPolygonShape`, разомкнутый и `Polyline2d` — `CPolylineShape`;
замкнутая ломаная из SDL не отличима от многоугольника. `DiskSegmentShape`, `PolyLineShape` и `BoundingBox` остаются для
графиков и галереи.

Новые фигуры фазы 4 перенесены из `iview` построчно; отклонения — только там, где в ACF явная ошибка:
`CParallelogramShape::IsCurveTouched` берёт за начало рёбер центр (`GetCenter()`), а не узел 11 (`translation`), отчего
касаются рёбра, сдвинутые на половину диагонали, — в QML рёбра касаются там, где нарисованы;
`CAffineTransformation2dShape::IsTouched` сравнивает логические позиции контрольных точек с позицией на экране (без
преобразования вида), а поворот точкой 5 считает старый и новый угол из одного вектора и поэтому никогда не поворачивает —
в QML точки касаются на экране, поворот работает, контрольная точка при перетаскивании выбирается по тому же окну тикера.
`DistanceToolShape` — инструмент вида, а не фигура модели (в SDL его нет): он живёт в слое `tools`, пока
`isDistanceMeasureToolActive`, и получает мышь раньше фигур; длина показывается в единицах калибровки вида (ACF всегда
пишет «mm»). `Point2dShape` — это булавка (`CPinShape`), `StarShape` — позиция в виде креста. У `TubePolylineShape`
диапазон трубки хранится при каждом узле (`tubeRanges`), при вставке узел получает середину диапазонов соседей, как в ACF;
`Ctrl` при перетаскивании границы меняет обе стороны симметрично (`GraphicsView.keyModifiers` вместо `GetKeysState`).

Фаза 5: редакторы устроены как `iqt2d`: те же поля и те же операции (вставка узла в (0, 0), удаление выбранного узла,
открыть/замкнуть ломаную, у трубки — диапазон при каждом узле, новый узел с диапазоном −10…10 как `i2d::CTubeNode`).
Аффинное преобразование, как `CAffineTransformationParamsGuiComp`, редактирует только смещение: изменённое смещение
сбрасывает преобразование к нему (`Reset(translation)`, без поворота и масштаба), кнопка «Reset» — к тождественному.
В SDL нет четырёхугольника (`CQuadrangle`), поэтому вместо `QuadrangleParamsEditor` есть `ParallelogramParamsEditor`
(угол и обе оси; в `iqt2d` для параллелограмма редактора нет). Как в `iqt2d`, у значения показывается имя единицы
калибровки фигуры; коэффициент отображения (`displayMultiplicationFactor`) по умолчанию 1, и тогда числа совпадают с
`iqt2d`. Холст и форма пишут в один SDL-элемент: правка на холсте видна в форме после отпускания мыши, правка в форме —
сразу на холсте.

Слои (п. 3.3.8) после фазы 6 приведены точно к ACF: порядок с `calibration` на индексе 1, фоновый буфер `background` +
`calibration`, подключение фигур по `ConnectShape`, видимость слоя и все выбираемые слои для мыши
(`GraphicsView.qml`, `GraphicsLayer.qml`, `GraphicsShapeFactoryManager.qml`, тест `tst_GraphicsViewLayers.qml`).
Следствие: текст и изображения из SDL без `ShapeAttributes.layer` лежат в `inactive` и не выбираются, как `CShapeBase`
в ACF (`TextLabelShape` пока не перенос `CLabelShape`, у неё нет тикеров).

Фаза 6: `sdlGraphicsModel` остаётся основной моделью вида (она задаёт калибровку вида); `addShapeModel` добавляет
другие модели со своими фигурами и калибровками. Изменение одной модели больше не очищает слой: фигуры других моделей и
фигуры, добавленные в слой напрямую (`layer.addShape`), остаются. Копирующих фабрик больше нет (с фазы 1 каждая фабрика
привязывает фигуру к элементу и пишет правки обратно). `shapeMatrix` фигурами моделей не используется: смещение групп —
`origin`, повороты и масштабирование меняют геометрию; матрица осталась только как временный поворот при перетаскивании
у старого `BoundingBox` (графики, галерея), после отпускания он переносится в точки.

Изогнутые рёбра при калибровке фигуры рисуют так же, как их классы `iview`: прямоугольник — кривыми Безье с управляющими
точками по локальной производной (`CRectangleShape::CalcPoints`), окружность и кольцо — четырьмя кривыми через
откалиброванные точки, сектор кольца — по точкам дуг, сплайн — откалиброванными точками Безье; многоугольник, ломаная,
параллелограмм, трубка и аффинное преобразование соединяют откалиброванные узлы прямыми на экране, как в ACF.

## 6. Тесты

- C++ (организация как в Acf): `Include/imt2d/Test` дополнить тестами `CGeometryConverters` и `CCalibrationConverters`
  (туда и обратно для каждого типа `i2d`/`icalib`).
- **Соответствие калибровки:** C++-тест строит оригинальными классами AcfSln опорные точки
  (`GetPositionAt`/`GetInvPositionAt`/`GetDistance` для аффинной, перспективной, объектива, цепочки) как тестовые данные;
  QML-тест (`tst_GraphicsCalibration2d.qml`) считает те же точки через `GraphicsCalibration2d` и сравнивает (допуск ~1e-9; для LUT-сетки — допуск отображения в
  пикселях).
- QML: `Tests/QmlTest/imtcontrols` — `tst_GraphicsShapeFactory.qml` (фаза 0: каждый тип объединения `GraphicsShape`
  создаёт фигуру с правильными значениями), далее `tst_ControlPoints.qml` (тикеры и ограничения каждой фигуры как в
  классе `iview`, например угол прямоугольника не переходит противоположную сторону), `tst_GraphicsShapeScreenTransform.qml` и
  `tst_TiledImageShape2d.qml` (выбор уровня, видимые тайлы, лимит кэша), `tst_GraphicsViewShapeModels.qml` (несколько
  моделей в одном виде), `tst_GraphicsViewLayers.qml` (слои как в `CViewBase`); `Tests/QmlTest/imtgui/tst_ShapeParamsEditors.qml` — редакторы фигур (поля, единицы, узлы,
  синхронизация с фигурой на холсте).
- Веб: те же страницы Gallery (`Impl/ImtControlsGallery`, `GraphicsViewPage.qml`) под JQMLHost с тестовым изображением
  10000 × 10000; для холста образцом служит попиксельное сравнение из `Tools/JQML/v5/tests/web`.

## 7. Решения

| Вопрос | Решение | Следствие в предложении |
|---|---|---|
| Повёрнутый прямоугольник? | Поведение должно быть точно как в ACF. | `RectangleShape` как `iview::CRectangleShape`: выровнен по осям, 4 угловых тикера, без поворота. Поворот только у типов, где он есть в ACF (`CRectControlledShapeBase`, `CParallelogramShape`), с теми же флагами; преобразования меняют геометрию (3.3.2). |
| Только аффинная калибровка? | Нет, нужны и нелинейные калибровки (AcfSln). | Все модели `icalib` в SDL и QML; параметрические — точно, LUT — прореженной сеткой, точные измерения с сервера; изогнутые рёбра и сетка как в ACF (3.1, 3.3.4). |
| Размеры изображений? | Очень большие, 10000 × 10000 пикселей — обычное дело. | Пирамида тайлов с окном/LUT на сервере, буфер отрисовки и навигатор; фаза 2 раньше новых фигур (3.5, 5). |
| Модуль для редакторов? | `imtgui/Shapes`. | Новая папка `Qml/imtgui/Shapes` (3.4). |
| Где создаются тайлы? | На сервере, в GraphQL-контроллере, вместе с пирамидой разрешений. | `ImageTiles.sdl`, `imt2dgql::CImageTileControllerComp`, `GqlImageTileLoader` (3.5, 5.1). |

## 8. Открытые вопросы

1. Размер тайла (256 или 512) и формат тайлов (PNG без потерь или более компактный JPEG) для 16-битных источников после
   применения окна.
2. Шаг LUT-сетки для клиента (предложение — 32 пикселя) и допустимое отклонение отображения.
3. Права доступа к тайлам: `GqlImageTileLoader.permissionPath` и проверка в контроллере приложения.
