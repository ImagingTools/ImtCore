import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import Qt5Compat.GraphicalEffects 6.0

import imtcontrols 1.0


Rectangle {
	id: graphicsView;

	clip: true;

	color: Style.baseColor;

	property GraphicsShapeFactoryManager shapeFactoryManger: GraphicsShapeFactoryManager{
		graphicsViewItem: graphicsView
		sdlShapeModel: graphicsView.sdlShapeModel
		onSdlShapesCreated :{
			graphicsView.sdlShapesCreated();
		}
	}
	property var sdlShapeModel: null

	// The SDL GraphicsModel: its shapes (sdlShapeModel), calibrations and display calibration
	property var sdlGraphicsModel: null

	onSdlGraphicsModelChanged: {
		let model = sdlGraphicsModel
		shapeFactoryManger.sdlCalibrationModel = model && model.m_calibrations ? model.m_calibrations : null
		shapeFactoryManger.displayCalibrationId = model && model.m_displayCalibrationId ? model.m_displayCalibrationId : ""
		sdlShapeModel = model ? model.m_shapes : null
	}

	// Further GraphicsModels shown in the view (iview::IViewExtender), each with its own GraphicsShapeFactoryManager:
	// several modules can show their models in one view. The shapes of a model are bound to it as those of
	// sdlGraphicsModel; a model brings its calibrations, the calibration of the view stays that of sdlGraphicsModel.
	property var shapeModelManagers: []
	property Component shapeModelManagerComp: Component {
		GraphicsShapeFactoryManager {
			isDisplayCalibrationOwner: false
			onSdlShapesCreated: {
				graphicsView.sdlShapesCreated()
			}
		}
	}

	// Shows the shapes of the GraphicsModel in the view (iview::IViewExtender::AddItemsToScene). Every shape goes into the
	// layer of its type as in iview::CViewBase::ConnectShape (GraphicsShapeFactoryManager.getConnectLayer).
	// isBackground: the shapes are placed in the scene background (SF_BACKGROUND): a shape that is not a background shape
	// goes into the inactive layer. Returns the manager of the model (the one there is if the model was added before).
	function addShapeModel(graphicsModel, isBackground){
		if(!graphicsModel){
			return null
		}

		let manager = getShapeModelManager(graphicsModel)
		if(manager){
			return manager
		}

		manager = shapeModelManagerComp.createObject(graphicsView, {
														 "graphicsViewItem": graphicsView,
														 "isBackground": isBackground === true
													 })
		manager.tileLoader = Qt.binding(function(){ return graphicsView.shapeFactoryManger.tileLoader })

		let managers = shapeModelManagers.slice()
		managers.push(manager)
		shapeModelManagers = managers

		manager.setGraphicsModel(graphicsModel)
		requestPaint()

		return manager
	}

	// Removes the shapes of the GraphicsModel from the view (iview::IViewExtender::RemoveItemsFromScene)
	function removeShapeModel(graphicsModel){
		let manager = getShapeModelManager(graphicsModel)
		if(!manager){
			return false
		}

		let managers = shapeModelManagers.slice()
		managers.splice(managers.indexOf(manager), 1)
		shapeModelManagers = managers

		manager.setGraphicsModel(null)
		manager.removeOwnShapes()
		manager.destroy()
		requestPaint()

		return true
	}

	// The manager of a GraphicsModel added with addShapeModel, or null
	function getShapeModelManager(graphicsModel){
		for(let i = 0; i < shapeModelManagers.length; i++){
			if(shapeModelManagers[i].sdlGraphicsModel === graphicsModel){
				return shapeModelManagers[i]
			}
		}

		return null
	}

	// Calibration of the view (GraphicsCalibration2d, iview::CCalibratedViewBase::SetDisplayCalibration): the calibration
	// grid in the layer "calibration" and getCalibratedLogPosition() use it
	property var displayCalibration: null
	property bool isCalibrationGridVisible: true // iview::IVisualCalibrationInfo::IsGridVisible
	property real minGridDistance: 10 // iview::IVisualCalibrationInfo::GetMinGridDistance, screen pixels
	property var calibrationGridShape: null

	// The distance measuring tool (iview::IToolsLayerInfo::IsDistanceMeasureToolActive, CDistanceToolShape) in the
	// tools layer; it gets the mouse before the shapes while it is active
	property bool isDistanceMeasureToolActive: false
	property var distanceToolShape: null
	property bool isToolPressHandled: false

	// Rulers above and left of the view (iview::IViewRulersAccessor); the calibration grid shape fills them
	property bool isRulerVisible: false
	property int rulerThickness: 20

	// Size of the drawing area (the view without the rulers)
	readonly property real viewportWidth: canvas.width
	readonly property real viewportHeight: canvas.height

	// The mouse position in logical units of the display calibration (pixels without calibration) or null
	property var cursorLogPosition: null
	readonly property string cursorPositionText: getPositionText(cursorLogPosition)
	property bool isCursorPositionVisible: false


	property alias selectedIndex: canvas.selectedIndex;

	//for scrollBars
	property real contentHeight: backgroundRec.height;
	property real contentY: -canvas.deltaY;
	property real originY: 0;
	property bool hideScrollbars: false;

	property real contentWidth: backgroundRec.width;
	property real contentX: -canvas.deltaX;
	property real originX: 0;

	property real scaleStep: 0.1;
	property real minZoomLevel: -1;
	property real maxZoomLevel: 1000;
	property var translateXPositiveLimit;
	property var translateYPositiveLimit;
	property var translateXNegativeLimit;
	property var translateYNegativeLimit;
	property bool receiveMouseEvents: false;
	property bool restrictZoom: false;
	property bool restrictMove: false;
	property bool restrictSelect: false;
	property bool restrictMouseReacion: false;
	property bool zoomOnlyInCenter: false;
	property int restrictMoveMargin: -1;
	property bool fitToBorders: false;

	property bool fitToViewMode: false;

	property bool isSelectionMode: true;
	property bool isEditMode: false;
	property bool isPointsEditMode: false;
	property bool isPointsAdditionMode: false;
	property bool isPointsDeletionMode: false;

	property bool hasHoverReaction: true;

	property bool isMultiSelection: true;

	property real drawingAreaWidth: width;
	property real drawingAreaHeight: height;

	property var layerModel: []

	property Component controlPanelComp: null
	property Item controlPanelItem: null

	property real scaleCoeff: canvas.scaleCoeff;
	property alias deltaX: canvas.deltaX;
	property alias deltaY: canvas.deltaY;
	property alias viewMatrix: canvasMatrix;
	property alias mouseArea: controlArea;
	property alias canvasAlias: canvas;

	property var hintShapeModel: []
	property var hintShapePointModel: []
	property var selectedShapeModel: []
	property var selectedShapePointModel: []

	property bool hasLeftButtonMenu: false;
	property bool hasRightButtonMenu: false;
	property var leftMenuCoordinates: Qt.point(Style.marginM, Style.marginS);
	property var rightMenuCoordinates: Qt.point(width - Style.marginL - Style.buttonWidthL, Style.marginS);
	property bool leftMenuIsOpen: false
	property bool rightMenuIsOpen: false

	property bool hasZoomInButton: true;
	property bool hasZoomOutButton: true;
	property bool hasFitToViewButton: true;
	property bool hasResetViewButton: true;

	property bool propagateWheelEvents: false;
	property bool propagateMouseEvents: false;

	property bool restrictDrawing: false;
	property int resizePauseDuration: 100;

	property bool canvasAntialiasing: true
	property int renderStrategy: Canvas.Threaded
	property int paintPauseDuration: 10

	// Draw buffer (iview::CDrawBuffer, the background buffer of iview::CViewBase): the layers up to lastBackgroundLayerIndex
	// (background and calibration, as iview::CCalibratedViewBase::InsertDefaultLayers sets it) are drawn into a second
	// canvas below, which is repainted only if the view transformation, the size or their content changed
	// (requestPaint(), requestLayerPaint() of a buffered layer, a loaded image). The other layers (inactive, active,
	// tools) are drawn on the upper canvas at every paint.
	property bool isDrawBufferEnabled: true
	property int lastBackgroundLayerIndex: -1
	property int bufferRevision: 0
	property int bufferPaintCount: 0 // painted buffer frames, for tests
	property alias drawBufferCanvas: bufferCanvas

	// Navigator (iview::CPopupNavigator) in the lower right corner: the overview of navigatorShape (e.g. TiledImageShape2d)
	property bool isNavigatorVisible: false
	property var navigatorShape: null
	property alias navigator: navigatorItem

	signal copySignal(int index);
	signal pasteSignal(int index);
	signal deleteSignal(int index);
	signal renameSignal(int index);
	signal revertSignal();
	signal modelDataChanged();

	signal cursorPosition(point position)
	signal hintShape(int shapeIndex)
	signal hintShapePoint(int shapeIndex,int pointIndex)

	signal paintTime(int time)

	signal mouseClicked(var mouse)
	signal mousePressed(var mouse)
	signal mouseReleased(var mouse)
	signal mouseDoubleClicked(var mouse)
	signal mousePositionChanged(var mouse)
	signal mouseEntered()
	signal mouseExited()

	signal painted()
	signal imageLoaded()
	signal sdlShapesCreated();

	onSdlShapesCreated: {
		drawSdlShapes()
	}

	Component.onCompleted: {
		Events.subscribeEvent("DesignSchemeChanged", designSchemeChanged);
		Events.subscribeEvent("AppSizeChanged", appSizeChanged)

		insertDefaultLayers()

		if(displayCalibration){
			updateCalibrationGrid()
		}

		if(isDistanceMeasureToolActive){
			updateDistanceTool()
		}
	}

	onScaleCoeffChanged: {
		canvas.scaleCoeff = scaleCoeff
	}

	Component.onDestruction: {
		Events.unSubscribeEvent("DesignSchemeChanged", designSchemeChanged);
		Events.unSubscribeEvent("AppSizeChanged", appSizeChanged)
	}

	onContentXChanged: {
		canvas.deltaX = -contentX
	}

	onContentYChanged: {
		canvas.deltaY = -graphicsView.contentY
	}

	onWidthChanged: {
		graphicsView.restrictDrawing = true
		sizeChangedPause.restart()
	}

	onHeightChanged: {
		graphicsView.restrictDrawing = true
		sizeChangedPause.restart()
	}


	PauseAnimation {
		id: sizeChangedPause;
		duration: graphicsView.resizePauseDuration
		onFinished: {
			graphicsView.restrictDrawing = false
			graphicsView.resize()
		}
	}

	function drawSdlShapes(){
		invalidateDrawBuffer()
		requestPaintPause.restart();
	}

	function resize(){
		if(graphicsView.fitToViewMode){
			fitToView();
		}
		else {
			requestPaintPause.restart();
		}
	}

	function fitToView(){
		fitToActiveLayer();
	}

	function requestPaint(){
		//console.log("Canvas::requestPaint")
		invalidateDrawBuffer()
		requestPaintPause.restart();
	}

	// Repaints the canvas of the layer only: a change in a buffered layer also repaints the draw buffer
	function requestLayerPaint(layer){
		if(!layer || isLayerBuffered(layer)){
			invalidateDrawBuffer()
		}

		requestPaintPause.restart();
	}

	// Whether the layer is drawn into the draw buffer (its index up to lastBackgroundLayerIndex)
	function isLayerBuffered(layer){
		if(!isDrawBufferEnabled || !layer){
			return false
		}

		let index = layerModel.indexOf(layer)

		return index >= 0 && index <= lastBackgroundLayerIndex
	}

	// The content of the buffered layers changed
	function invalidateDrawBuffer(){
		bufferRevision++
	}

	// Repaints the draw buffer if its content, the view transformation or the size changed since the last paint
	function updateDrawBuffer(){
		if(!isDrawBufferEnabled){
			if(bufferCanvas.paintedKey !== ""){
				bufferCanvas.paintedKey = ""
				bufferCanvas.requestPaint() // clears it
			}

			return
		}

		if(getDrawBufferKey() !== bufferCanvas.paintedKey){
			bufferCanvas.requestPaint()
		}
	}

	// The state the draw buffer is painted with
	function getDrawBufferKey(){
		return bufferRevision + ":" + canvas.scaleCoeff + ":" + canvas.deltaX + ":" + canvas.deltaY + ":" + canvas.width + ":" + canvas.height
	}

	onIsDrawBufferEnabledChanged: {
		requestPaint()
	}

	onLastBackgroundLayerIndexChanged: {
		requestPaint()
	}

	function paintImmediately(){
		canvas.requestPaint()
	}

	// The layers of iview::CCalibratedViewBase::InsertDefaultLayers (CViewBase::InsertDefaultLayers and the calibration and
	// tools layers), from the bottom: background, calibration, inactive, active, tools. Shapes of a model are connected
	// to the background, inactive and active layers only (GraphicsShapeFactoryManager.getConnectLayer, as
	// CViewBase::ConnectShape); the calibration layer holds the calibration grid, the tools layer the view tools.
	function insertDefaultLayers(){
		if(layerModel.length > 0){
			return
		}

		insertLayer(createLayerObject("background"), -1)
		insertLayer(createLayerObject("inactive"), -1)

		let activeLayer = createLayerObject("active")
		activeLayer.isActive = true
		insertLayer(activeLayer, -1)

		let calibrationIndex = insertLayer(createLayerObject("calibration"), 1)

		let toolsLayer = createLayerObject("tools")
		toolsLayer.canApplyViewTransform = false
		insertLayer(toolsLayer, -1)

		lastBackgroundLayerIndex = calibrationIndex
	}

	function createLayerObject(layerId){
		let layer = layerComp.createObject(this)
		layer.layerId = layerId
		layer.viewItem = graphicsView

		return layer
	}

	// iview::CViewBase::InsertLayer: inserts the layer at the index (-1: on top) and returns its index.
	// The layers of the draw buffer stay the same (lastBackgroundLayerIndex follows a layer inserted below it).
	function insertLayer(layer, index){
		if(index === undefined || index < 0 || index > layerModel.length){
			index = layerModel.length
		}

		layerModel.splice(index, 0, layer)
		layer.viewItem = graphicsView
		if(lastBackgroundLayerIndex >= index){
			lastBackgroundLayerIndex++
		}

		requestPaint()

		return index
	}

	// iview::CViewBase::RemoveLayer
	function removeLayer(index){
		if(index < 0 || index >= layerModel.length){
			return
		}

		layerModel.splice(index, 1)
		if(lastBackgroundLayerIndex >= index){
			lastBackgroundLayerIndex--
		}

		requestPaint()
	}

	// Creates a layer and inserts it at the index (-1 or none: on top, as InsertLayer)
	function createLayer(layerId, index){
		let layer = createLayerObject(layerId)
		insertLayer(layer, index === undefined ? -1 : index)

		return layer
	}

	function getLayer(layerId){
		for(let i = 0; i < layerModel.length; i++){
			if(layerModel[i].layerId == layerId){
				return layerModel[i];
			}
		}
		return null;
	}

	function getActiveLayer(){
		return getLayer("active");
	}
	function getInactiveLayer(){
		return getLayer("inactive");
	}
	function getBackgroundLayer(){
		return getLayer("background");
	}
	function getToolsLayer(){
		return getLayer("tools");
	}

	// The layer of the calibration grid (iview::CCalibratedViewBase::GetCalibrationLayer), directly above the background
	function getCalibrationLayer(){
		return getLayer("calibration")
	}

	// The layers that take the mouse (iview::ISelectableLayer), from the top as iview::CViewBase::OnMouseButton asks them;
	// an invisible layer takes nothing
	function getSelectableLayers(){
		let result = []
		for(let i = layerModel.length - 1; i >= 0; i--){
			let layer = layerModel[i]
			if(layer.isActive && layer.visible){
				result.push(layer)
			}
		}

		return result
	}

	// The shapes of the selectable layers in the order they are drawn
	function getInteractiveShapes(){
		let result = []
		let layers = getSelectableLayers()
		for(let i = layers.length - 1; i >= 0; i--){
			let shapes = layers[i].shapeModel
			for(let j = 0; j < shapes.length; j++){
				result.push(shapes[j])
			}
		}

		return result
	}

	onDisplayCalibrationChanged: {
		updateCalibrationGrid()
	}

	onIsCalibrationGridVisibleChanged: {
		requestPaint()
	}

	onIsRulerVisibleChanged: {
		updateCalibrationGrid()
	}

	// The grid shape exists while there is a display calibration or the rulers are visible
	function updateCalibrationGrid(){
		if(layerModel.length === 0){
			return // the layers are created in Component.onCompleted
		}

		let isNeeded = displayCalibration || isRulerVisible ? true : false
		if(isNeeded && !calibrationGridShape){
			calibrationGridShape = calibrationGridComp.createObject(graphicsView)
			getCalibrationLayer().addShape(calibrationGridShape)
		}
		else if(!isNeeded && calibrationGridShape){
			let layer = getCalibrationLayer()
			let index = layer.shapeModel.indexOf(calibrationGridShape)
			if(index >= 0){
				layer.removeShape(index)
			}

			calibrationGridShape.destroy()
			calibrationGridShape = null
		}

		requestPaint()
	}

	// The logical position (display calibration) at the screen position; null where the calibration is not defined
	function getCalibratedLogPosition(screenPosition){
		let viewPosition = LinearAlgebra.transformPoint2d(screenPosition, LinearAlgebra.getInvertedMatrix3x3(viewMatrix.matrix))
		if(!displayCalibration){
			return viewPosition
		}

		return displayCalibration.getInvPositionAt(viewPosition)
	}

	// The visible area in view coordinates (without the view transformation)
	function getVisibleViewRect(){
		let scale = canvas.scaleCoeff
		if(!(scale > 0)){
			return Qt.rect(0, 0, 0, 0)
		}

		return Qt.rect(-canvas.deltaX / scale, -canvas.deltaY / scale, viewportWidth / scale, viewportHeight / scale)
	}

	// Moves the view so that the view position is in the middle; the zoom stays
	function centerOn(viewPosition){
		canvas.deltaX = viewportWidth / 2 - viewPosition.x * canvas.scaleCoeff
		canvas.deltaY = viewportHeight / 2 - viewPosition.y * canvas.scaleCoeff
		canvas.setViewMatrixParams()
		requestPaintPause.restart()
	}

	// iview::IViewRulersAccessor: the rulers or null if they are hidden
	function getTopRuler(){
		return isRulerVisible ? topRuler : null
	}

	function getLeftRuler(){
		return isRulerVisible ? leftRuler : null
	}

	function getUnitName(){
		if(!displayCalibration){
			return "px"
		}

		return displayCalibration.argumentUnitName
	}

	function getUnitFactor(){
		return displayCalibration ? displayCalibration.argumentUnitFactor : 1
	}

	// Decimals for the logical size of one screen pixel at the screen position
	function getPositionDecimals(screenPosition){
		let position1 = getCalibratedLogPosition(screenPosition)
		let position2 = getCalibratedLogPosition(Qt.point(screenPosition.x + 1, screenPosition.y + 1))
		if(!position1 || !position2){
			return 0
		}

		let pixelSize = Math.max(Math.abs(position2.x - position1.x), Math.abs(position2.y - position1.y)) * Math.abs(getUnitFactor())
		if(!(pixelSize > 0) || pixelSize >= 1){
			return 0
		}

		return Math.min(6, Math.ceil(-Math.log(pixelSize) / Math.LN10 - 1e-9))
	}

	property int cursorPositionDecimals: 0

	function getPositionText(logPosition){
		if(!logPosition){
			return ""
		}

		let factor = getUnitFactor()
		let unitName = getUnitName()
		let suffix = unitName !== "" ? " " + unitName : ""

		return "x: " + (logPosition.x * factor).toFixed(cursorPositionDecimals) + suffix
				+ ", y: " + (logPosition.y * factor).toFixed(cursorPositionDecimals) + suffix
	}

	// Updates the coordinate display and the cursor marks of the rulers; null: the mouse left the view
	function updateCursorPosition(screenPosition){
		if(!screenPosition){
			cursorLogPosition = null
			topRuler.cursorPosition = -1
			leftRuler.cursorPosition = -1

			return
		}

		cursorPositionDecimals = getPositionDecimals(screenPosition)
		cursorLogPosition = getCalibratedLogPosition(screenPosition)
		topRuler.cursorPosition = viewportWidth > 0 ? screenPosition.x / viewportWidth : -1
		leftRuler.cursorPosition = viewportHeight > 0 ? screenPosition.y / viewportHeight : -1
	}

	property Component calibrationGridComp: Component {
		CalibrationGridShape {}
	}

	property Component distanceToolComp: Component {
		DistanceToolShape {}
	}

	onIsDistanceMeasureToolActiveChanged: {
		updateDistanceTool()
	}

	function updateDistanceTool(){
		let toolsLayer = getToolsLayer()
		if(!toolsLayer){
			return // the layers are created in Component.onCompleted
		}

		if(isDistanceMeasureToolActive && !distanceToolShape){
			distanceToolShape = distanceToolComp.createObject(graphicsView)
			toolsLayer.addShape(distanceToolShape)
		}
		else if(!isDistanceMeasureToolActive && distanceToolShape){
			let index = toolsLayer.shapeModel.indexOf(distanceToolShape)
			if(index >= 0){
				toolsLayer.shapeModel.splice(index, 1)
			}
			distanceToolShape.destroy()
			distanceToolShape = null
		}

		requestPaint()
	}

	// The mouse goes to the distance tool first (CDistanceToolShape::OnMouseButton, OnMouseMove); true if it took it
	function onToolMousePressed(mouse){
		isToolPressHandled = false
		if(!distanceToolShape){
			return false
		}

		canvas.setViewMatrixParams()
		isToolPressHandled = distanceToolShape.onToolMouseButton(Qt.point(mouse.x, mouse.y), true, mouse.button)
		canvas.requestPaint()

		return isToolPressHandled
	}

	function onToolMouseMoved(mouse){
		if(!distanceToolShape){
			return false
		}

		if(distanceToolShape.onToolMouseMove(Qt.point(mouse.x, mouse.y))){
			canvas.requestPaint()

			return true
		}

		return false
	}

	function onToolMouseReleased(mouse){
		let wasPressHandled = isToolPressHandled
		isToolPressHandled = false
		if(!distanceToolShape){
			return false
		}

		let isTaken = distanceToolShape.onToolMouseButton(Qt.point(mouse.x, mouse.y), false, mouse.button)
		canvas.requestPaint()

		return isTaken || wasPressHandled
	}

	property Connections displayCalibrationConnections: Connections {
		target: graphicsView.displayCalibration
		ignoreUnknownSignals: true
		function onCalibrationChanged(){
			graphicsView.requestPaint()
		}
	}

	// Images are loaded into both canvases: each draws with its own context
	function loadImage(source){
		canvas.loadImage(source)
		bufferCanvas.loadImage(source)
	}

	function unloadImage(source){
		canvas.unloadImage(source)
		bufferCanvas.unloadImage(source)
	}

	function isImageLoaded(source){
		return canvas.isImageLoaded(source) && bufferCanvas.isImageLoaded(source)
	}

	function isImageLoading(source){
		return canvas.isImageLoading(source) || bufferCanvas.isImageLoading(source)
	}

	function isImageError(source){
		return canvas.isImageError(source) || bufferCanvas.isImageError(source)
	}

	Component{
		id: layerComp;
		GraphicsLayer{
			onLoadImageSignal:{
				graphicsView.loadImage(source);
			}
		}
	}


	function designSchemeChanged(scheme){
		console.log("designSchemeChanged!!!!")
		invalidateDrawBuffer()
		requestPaintPauseVeryLong.restart()
	}

	function appSizeChanged(params){
	}

	function zoomIn(){
		if (canvas.scaleCoeff < graphicsView.maxZoomLevel){
			let scaleCoeff_ = canvas.scaleCoeff;
			scaleCoeff_ += scaleStep * canvas.scaleCoeff;
			canvas.setScale(scaleCoeff_, canvas.width / 2, canvas.height / 2)
		}
	}

	function zoomOut(){
		if(canvas.scaleCoeff > graphicsView.minZoomLevel){
			let scaleCoeff_ = canvas.scaleCoeff;
			scaleCoeff_ -= scaleStep * canvas.scaleCoeff;
			canvas.setScale(scaleCoeff_, canvas.width / 2, canvas.height / 2)
		}
	}

	function setZoom(scaleCoeff_, scaleX, scaleY){
		if(scaleX == undefined){
			scaleX = canvas.width / 2;
		}
		if(scaleY == undefined){
			scaleY = canvas.height / 2;
		}
		canvas.setScale(scaleCoeff_, canvas.width / 2, canvas.height / 2)
	}

	function resetZoom(){
		canvas.scaleCoeff = 1.0;
		canvas.scaleCoeffPrev = 1.0;

		requestPaint()
	}

	function resetView(requestPaint_){
		canvas.scaleCoeff = 1
		canvas.scaleCoeffPrev = 1
		canvas.deltaX = 0;
		canvas.deltaY = 0;

		canvas.setViewMatrixParams();

		if(requestPaint_ == undefined){
			requestPaint_ = false;
		}
		if(requestPaint_){
			requestPaintPause.restart()		}

	}

	// Shape -> model for the selected shapes of the layer that are bound to an SDL item (GraphicsShapeBase.shapeModel)
	// Editing of the shapes with tickers (GraphicsShapeBase.hasTickers) as in iview: CInteractiveViewLayer::OnMouseButton
	// finds the touched shape, CViewBase drags the selected shapes; the focused shape gets the mouse during a ticker drag.
	// The other shapes keep the older editing.
	property var tickerFocusedShape: null // the shape that has the mouse (ticker drag), like the focused shape of iview
	property bool isShapeDragActive: false // the selected shapes are dragged (CViewBase::VM_DRAG)
	property bool isTickerCursorSet: false
	property var draggedTickerShapes: [] // the shapes moved with the drag of the selection
	property int keyModifiers: 0 // of the last mouse event (iview::CShapeBase::GetKeysState)
	property bool isTickerPressHandled: false // the press went to the shapes with tickers, so does the release

	// The edit mode for the shapes (iview::ISelectable::EditMode): 0 none (the default of iview: shapes are moved and
	// transformed as a whole), 1 move points, 2 add points, 3 remove points
	function getEditMode(){
		if(isPointsEditMode){
			return 1
		}
		if(isPointsAdditionMode){
			return 2
		}
		if(isPointsDeletionMode){
			return 3
		}

		return 0
	}

	function isTickerShape(shape){
		return shape && shape.hasTickers === true && !shape.isHidden
	}

	function getSelectedTickerShapes(){
		let result = []
		let shapes = getInteractiveShapes()
		for(let i = 0; i < shapes.length; i++){
			if(isTickerShape(shapes[i]) && shapes[i].isSelected){
				result.push(shapes[i])
			}
		}

		return result
	}

	function updateSelectedShapeCount(){
		let count = 0
		let shapes = getInteractiveShapes()
		for(let i = 0; i < shapes.length; i++){
			if(shapes[i].isSelected){
				count++
			}
		}

		canvas.selectedShapeCount = count
	}

	// The touched shape with tickers and its touch state: the selectable layers from the top (CViewBase::OnMouseButton),
	// in a layer the selected shapes first, the topmost first (CInteractiveViewLayer)
	function findTouchedTickerShape(position){
		let layers = getSelectableLayers()
		for(let layerIndex = 0; layerIndex < layers.length; layerIndex++){
			let shapes = layers[layerIndex].shapeModel
			for(let pass = 0; pass < 2; pass++){
				let isSelectedPass = pass === 0
				for(let i = shapes.length - 1; i >= 0; i--){
					let shape = shapes[i]
					if(!isTickerShape(shape) || shape.isSelected !== isSelectedPass){
						continue
					}

					let touchState = shape.getTouchState(position)
					if(touchState !== shape.touchNone){
						return {"shape": shape, "touchState": touchState}
					}
				}
			}
		}

		return null
	}

	// Mouse button down (CInteractiveViewLayer::OnMouseButton); true if a shape with tickers took it, then the release
	// goes to them as well
	function onTickerMousePressed(mouse){
		isTickerPressHandled = dispatchTickerMousePress(mouse)

		return isTickerPressHandled
	}

	function dispatchTickerMousePress(mouse){
		canvas.setViewMatrixParams()
		keyModifiers = mouse.modifiers

		let position = Qt.point(mouse.x, mouse.y)
		let found = findTouchedTickerShape(position)
		if(!found){
			return false
		}

		let shape = found.shape
		let isDraggable = found.touchState === shape.touchDraggable
		if(shape.isSelected){
			if(isDraggable && mouse.button === Qt.LeftButton && !(mouse.modifiers & Qt.ShiftModifier)){
				beginShapeDrag(position)
			}
			else if(shape.onTickerMouseButton(position, true, mouse.button)){
				tickerFocusedShape = shape
			}

			return true
		}

		if(restrictSelect || !shape.canSelect){
			return false
		}

		// An unselected shape: it becomes the selection (with Ctrl it is added) and is dragged at once
		if(!(mouse.modifiers & Qt.ControlModifier)){
			clearSelection(shape)
		}
		shape.isSelected = true
		updateSelectedShapeCount()
		if(isEditMode){
			canvas.editShape = shape
		}

		if(isDraggable){
			beginShapeDrag(position)
		}

		return true
	}

	function beginShapeDrag(position){
		if(restrictMove){
			return
		}

		let shapes = getSelectedTickerShapes()
		let draggedShapes = []
		for(let i = 0; i < shapes.length; i++){
			if(shapes[i].isDraggable()){
				shapes[i].beginDrag(position)
				draggedShapes.push(shapes[i])
			}
		}

		draggedTickerShapes = draggedShapes
		isShapeDragActive = true
	}

	// Mouse move with the button down (CViewBase::OnMouseMove); true if a ticker or the selected shapes were moved
	function onTickerMouseMoved(mouse){
		keyModifiers = mouse.modifiers
		let position = Qt.point(mouse.x, mouse.y)
		if(tickerFocusedShape){
			// The shape repaints its layer itself (GraphicsShapeBase.updateModelChanges)
			tickerFocusedShape.onTickerMouseMove(position)

			return true
		}

		if(isShapeDragActive){
			let shapes = draggedTickerShapes
			for(let i = 0; i < shapes.length; i++){
				shapes[i].setDragPosition(position)
			}

			return true
		}

		return false
	}

	// Mouse button up: the ticker drag or the drag of the shapes ends and is written into the models; true if one was active
	function onTickerMouseReleased(mouse){
		let position = Qt.point(mouse.x, mouse.y)
		let wasActive = isTickerPressHandled
		isTickerPressHandled = false
		if(tickerFocusedShape){
			let shape = tickerFocusedShape
			tickerFocusedShape = null
			shape.onTickerMouseButton(position, false, mouse.button)
			wasActive = true
		}

		if(isShapeDragActive){
			isShapeDragActive = false
			let shapes = draggedTickerShapes
			draggedTickerShapes = []
			for(let i = 0; i < shapes.length; i++){
				shapes[i].endDrag()
			}
			wasActive = true
		}

		if(wasActive){
			canvas.requestPaint()
		}

		return wasActive
	}

	// The cursor over the shapes with tickers (CViewBase::CalcMousePointer): cross on a ticker, move on a draggable shape
	function updateTickerCursor(position){
		let found = findTouchedTickerShape(position)
		let cursor = -1
		if(found){
			if(found.touchState === found.shape.touchTicker){
				cursor = Qt.CrossCursor
			}
			else if(found.touchState === found.shape.touchDraggable){
				cursor = Qt.SizeAllCursor
			}
			else if(found.touchState === found.shape.touchArea){
				cursor = Qt.OpenHandCursor
			}
		}

		if(cursor >= 0){
			controlArea.cursorShape = cursor
			isTickerCursorSet = true
		}
		else if(isTickerCursorSet){
			controlArea.cursorShape = Qt.ArrowCursor
			isTickerCursorSet = false
		}
	}

	// layerArg: the layer, else all selectable layers
	function updateSelectedShapeModels(layerArg){
		let shapes = layerArg ? layerArg.shapeModel : getInteractiveShapes()
		for (let i = 0; i < shapes.length; i++){
			let shape = shapes[i];
			if(shape.isSelected && shape.updateModel !== undefined){
				shape.updateModel()
			}
		}
	}

	function findObject(mouseX, mouseY, selectionCodition){
		//console.log("findObject", mouseX, mouseY)

		canvas.setViewMatrixParams();

		if(graphicsView.isEditMode && canvas.selectedShapeCount){
			if(canvas.editShape && canvas.editShape.isInsideBoundingBox(mouseX, mouseY)){
				return canvas.editShape
			}
		}
		for(let i = 0; i < graphicsView.layerModel.length ; i++){
			let layer = graphicsView.layerModel[i];
			if(layer.isActive && layer.visible){
				let shapeModel = layer.shapeModel;

				for(let j = 0; j < shapeModel.length; j++){
					let shape = shapeModel[j];
					if(!shape.canSelect && selectionCodition){
						continue
					}

					// The shapes with tickers are found by their touch state (onTickerMousePressed)
					if(graphicsView.isTickerShape(shape)){
						continue
					}

					//let isInside =  shape.isInside(mouseX, mouseY)
					let isInside = graphicsView.isEditMode && shape.isSelected ? shape.isInsideBoundingBox(mouseX, mouseY) : shape.isInside(mouseX, mouseY)
					if(isInside){
						return shape;
					}
				}
			}
		}

		return null
	}


	function clearSelection(exeptShape){
		for(let i = 0; i < graphicsView.layerModel.length ; i++){
			let layer = graphicsView.layerModel[i];
			if(layer.isActive){
				let shapeModel = layer.shapeModel;
				for(let j = 0; j < shapeModel.length; j++){
					let shape = shapeModel[j];
					if(exeptShape !==undefined && exeptShape == shape){
						continue;
					}
					shape.isSelected = false;
				}
			}
		}
	}

	function hoverReaction(position){
		if(!graphicsView.hasHoverReaction){
			return;
		}
		let interactiveShapes = getInteractiveShapes()

		for (let i = 0; i < interactiveShapes.length; i++){
			let shape = interactiveShapes[i];
			shape.mousePositionChanged(position)
		}
	}

	function fitToShapeList(shapeList, layer){
		if(shapeList == undefined || !shapeList.length || width == 0 || height == 0){
			console.log("fitToShapeList return", width, height)
			return
		}

		resetView();

		let onlyOneLayer = layer !==undefined;
		let margin_ = Style.marginXXL;

		let minX = 0;
		let minY = 0;
		let maxX = 0;
		let maxY = 0;

		let screenPointBottomLeftX = 0;
		let screenPointBottomLeftY = canvas.height;

		let clipRectWidth = canvas.width;
		let clipRectHeight = canvas.height;

		if(onlyOneLayer){
			let clipRect = layer.clipRect;
			let clipRectBackup = layer.clipRectBackup;
			if(clipRectBackup.width == 0 && clipRectBackup.height == 0){
				clipRect.width = canvas.width
				clipRect.height = canvas.height
			}
			clipRectWidth = clipRect.width;
			clipRectHeight = clipRect.height;
			screenPointBottomLeftX = clipRect.x
			screenPointBottomLeftY = clipRect.y + clipRect.height
		}

		for (let i = 0; i < shapeList.length; i++){
			let shape = shapeList[i];
			let boundingBoxPoints = graphicsView.boundingBoxPointsToScreen(shape.getBoundingBoxPoints(), shape);

			if(!Object.keys(boundingBoxPoints).length){
				continue;
			}

			if(i == 0 || (boundingBoxPoints.topLeftPoint).x < minX){
				minX = boundingBoxPoints.topLeftPoint.x
			}
			if(i == 0 || (boundingBoxPoints.topRightPoint).x > maxX){
				maxX = boundingBoxPoints.topRightPoint.x
			}
			if(i == 0 || (boundingBoxPoints.topLeftPoint).y < minY){
				minY = boundingBoxPoints.topLeftPoint.y
			}
			if(i == 0 || (boundingBoxPoints.bottomRightPoint).y > maxY){
				maxY = boundingBoxPoints.bottomRightPoint.y
			}

			if(!onlyOneLayer){
				let layerCurr = shape.layer;
				let clipRectCurr = layerCurr.clipRect;
				let clipRectCurrBackup = layerCurr.clipRectBackup;
				if(clipRectCurrBackup.width == 0 && clipRectCurrBackup.height == 0){
					clipRectCurr.width = canvas.width
					clipRectCurr.height = canvas.height
				}

				if(clipRectCurr.width < clipRectWidth){
					clipRectWidth = clipRectCurr.width;
				}
				if(clipRectCurr.height < clipRectHeight){
					clipRectHeight = clipRectCurr.height;
				}
				if(clipRectCurr.x > screenPointBottomLeftX){
					screenPointBottomLeftX = clipRectCurr.x
				}
				if(clipRectCurr.y + clipRectCurr.height < screenPointBottomLeftY){
					screenPointBottomLeftY = clipRectCurr.y + clipRectCurr.height
				}
			}
		}

		let zoomX = 1
		let zoomY = 1
		let zoom
		let tolerance = 0.0001
		if((maxX - minX) > tolerance && (maxY - minY) > tolerance){
			zoomX = (clipRectWidth - margin_)/((maxX - minX)!==0 ? Math.abs(maxX - minX) : 1)
			zoomY = (clipRectHeight - margin_)/((maxY - minY)!==0 ? Math.abs(maxY - minY) : 1)
			zoom = Math.min(zoomX, zoomY)
		}
		else {
			zoom = 1.05
		}

		graphicsView.setZoom(zoom)

		canvas.setViewMatrixParams();

		minX = 0;
		maxY = 0;

		for (let i = 0; i < shapeList.length; i++){
			let shape = shapeList[i];
			let boundingBoxPoints = graphicsView.boundingBoxPointsToScreen(shape.getBoundingBoxPoints(), shape);
			if(!Object.keys(boundingBoxPoints).length){
				continue;
			}

			if(i == 0 || (boundingBoxPoints.bottomLeftPoint).x < minX){
				minX = boundingBoxPoints.bottomLeftPoint.x
			}
			if(i == 0 || (boundingBoxPoints.bottomLeftPoint).y > maxY){
				maxY = boundingBoxPoints.bottomLeftPoint.y
			}
		}

		let screenPointBottomLeft = Qt.point(screenPointBottomLeftX + margin_/2, screenPointBottomLeftY - margin_/2)
		let screenPointMinXMaxY = Qt.point(minX, maxY)

		canvas.deltaX += (screenPointBottomLeft.x - screenPointMinXMaxY.x)
		canvas.deltaY += (screenPointBottomLeft.y - screenPointMinXMaxY.y)
	}

	function fitToLayer(layer){
		if(layer.shapeModel == undefined || !layer.shapeModel.length){
			return
		}
		fitToShapeList(layer.shapeModel, layer)
	}

	function fitToShape(shape){
		let shapeList = []
		shapeList.push(shape)
		fitToShapeList(shapeList, shape.layer)
	}

	function fitToActiveLayer(){
		let activeLayer = getActiveLayer();
		fitToLayer(activeLayer)
	}

	function fitToInactivAndActiveLayer(){
		let activeLayer = getActiveLayer()
		let inactioveLayer = getInactiveLayer()
		if(!activeLayer || !inactioveLayer){
			requestPaint()
			return;
		}
		let activeShapes = activeLayer.shapeModel
		let inactiveShapes = inactioveLayer.shapeModel
		let shapeList = []
		for(let i = 0; i < activeShapes.length; i++){
			shapeList.push(activeShapes[i])
		}
		for(let i = 0; i < inactiveShapes.length; i++){
			shapeList.push(inactiveShapes[i])
		}
		fitToShapeList(shapeList)
	}

	function boundingBoxPointsToScreen(pointsObjLog, shape){

		let pointsObj = ({});

		let minX = 0;
		let minY = 0;
		let maxX = 0
		let maxY = 0;

		let points = []

		points.push(Qt.point(pointsObjLog.topLeftPoint.x, pointsObjLog.topLeftPoint.y))
		points.push(Qt.point(pointsObjLog.topRightPoint.x, pointsObjLog.topRightPoint.y))
		points.push(Qt.point(pointsObjLog.bottomLeftPoint.x, pointsObjLog.bottomLeftPoint.y))
		points.push(Qt.point(pointsObjLog.bottomRightPoint.x, pointsObjLog.bottomRightPoint.y))

		for(let i = 0; i < points.length; i++){
			let point = points[i]
			point = shape.getScreenPosition(point);
			if (i == 0){
				minX = maxX = point.x
				minY = maxY = point.y

				continue
			}

			let x_ = point.x
			let y_ = point.y
			if(x_ < minX){
				minX = x_
			}
			if(y_ < minY){
				minY = y_
			}
			if(x_ > maxX){
				maxX = x_
			}
			if(y_ > maxY){
				maxY = y_
			}
		}

		pointsObj.topLeftPoint = Qt.point(minX, minY)
		pointsObj.topRightPoint = Qt.point(maxX, minY)
		pointsObj.bottomLeftPoint = Qt.point(minX, maxY)
		pointsObj.bottomRightPoint = Qt.point(maxX, maxY)

		return pointsObj;
	}

	TreeItemModel {
		id: bufferModel;
	}

	TreeItemModel {
		id: emptyModel;
	}

	GraphicsViewRuler {
		id: topRuler

		x: 0
		y: 0
		width: graphicsView.width
		height: graphicsView.rulerThickness
		rulerOffset: mainContainer.x
		rulerLength: mainContainer.width
		orientation: Qt.Horizontal
		visible: graphicsView.isRulerVisible
		displayFactor: graphicsView.getUnitFactor()
		unitName: graphicsView.getUnitName()
	}

	GraphicsViewRuler {
		id: leftRuler

		x: 0
		y: 0
		width: graphicsView.rulerThickness
		height: graphicsView.height
		rulerOffset: mainContainer.y
		rulerLength: mainContainer.height
		orientation: Qt.Vertical
		visible: graphicsView.isRulerVisible
		displayFactor: graphicsView.getUnitFactor()
		unitName: graphicsView.getUnitName()
	}

	// The corner of the rulers shows the unit
	Rectangle {
		id: rulerCorner

		width: graphicsView.rulerThickness
		height: graphicsView.rulerThickness
		visible: graphicsView.isRulerVisible
		color: Style.baseColor
		z: 1

		Text {
			anchors.centerIn: parent
			width: parent.width
			horizontalAlignment: Text.AlignHCenter
			elide: Text.ElideRight
			font.pixelSize: 9
			color: Style.textColor
			text: graphicsView.getUnitName()
		}
	}

	Item{
		id: mainContainer;

		anchors.fill: parent
		anchors.leftMargin: graphicsView.isRulerVisible ? graphicsView.rulerThickness : 0
		anchors.topMargin: graphicsView.isRulerVisible ? graphicsView.rulerThickness : 0

		ControlArea {
			id: controlArea;

			anchors.fill: parent;
			cursorShape: Qt.ArrowCursor//Qt.OpenHandCursor;

			propagateMouseEvents: graphicsView.propagateMouseEvents
			propagateWheelEvents: graphicsView.propagateWheelEvents

			// The right button only reaches the shapes with tickers (e.g. CPolylineShape opens at a node)
			acceptedButtons: Qt.LeftButton | Qt.RightButton

			onClicked: {
				if(mouse.button === Qt.RightButton){
					return
				}

				//console.log("CLICKED!!!")
				if(graphicsView.receiveMouseEvents){
					graphicsView.mouseClicked(mouse)
				}
				if(graphicsView.restrictMouseReacion){
					return
				}

				let interactiveShapes = graphicsView.getInteractiveShapes()

				
for (let i = 0; i < interactiveShapes.length; i++){
					let shape = interactiveShapes[i];
					shape.mouseClicked(mouse)
				}
			}

			onPressed: {
				//console.log("PRESSED!!!")
				if(!graphicsView.restrictMouseReacion && graphicsView.onToolMousePressed(mouse)){
					return
				}

				if(mouse.button === Qt.RightButton){
					if(graphicsView.restrictMouseReacion || !graphicsView.onTickerMousePressed(mouse)){
						controlArea.isPressed = false
						mouse.accepted = false
					}

					return
				}

				if(graphicsView.receiveMouseEvents){
					graphicsView.mousePressed(mouse)
				}
				if(graphicsView.restrictMouseReacion){
					return
				}

				let interactiveShapes = graphicsView.getInteractiveShapes()

				
for (let i = 0; i < interactiveShapes.length; i++){
					let shape = interactiveShapes[i];
					shape.mousePressed(mouse)
				}

				// Shapes with tickers as in iview
				if(graphicsView.onTickerMousePressed(mouse)){
					requestPaintPause.restart()

					return
				}

				let found = false;
				if(!(mouse.modifiers & Qt.ControlModifier) && !graphicsView.restrictSelect){// without Ctrl
					let shape = graphicsView.findObject(mouse.x, mouse.y, true)
					if(shape !== null){
						found = true;
						if(canvas.selectedShapeCount < 2){
							graphicsView.clearSelection(shape)
							canvas.selectedShapeCount = 1;
							if(graphicsView.isEditMode){
								canvas.editShape = shape;
							}
						}
						if(shape.canSelect){
							shape.isSelected = true;
						}
					}
					else {
						graphicsView.clearSelection()
						canvas.selectedShapeCount = 0;
					}

					requestPaintPause.restart()


				}
				if(!found){
					controlArea.cursorShape = Qt.OpenHandCursor;
				}
			}

			onReleased: {
				//console.log("RELEASED!!!")
				if(graphicsView.distanceToolShape && graphicsView.onToolMouseReleased(mouse)){
					controlArea.isPressed = false
					controlArea.cursorShape = Qt.ArrowCursor

					return
				}

				if(mouse.button === Qt.RightButton){
					controlArea.isPressed = false
					graphicsView.onTickerMouseReleased(mouse)

					return
				}

				if(graphicsView.receiveMouseEvents){
					graphicsView.mouseReleased(mouse)
				}
				if(graphicsView.restrictMouseReacion){
					return
				}

				let interactiveShapes = graphicsView.getInteractiveShapes()

				
for (let i = 0; i < interactiveShapes.length; i++){
					let shape = interactiveShapes[i];
					shape.mouseReleased(mouse)
				}

				// A ticker drag or a drag of shapes with tickers ends: they wrote their models, the selection stays
				if(graphicsView.onTickerMouseReleased(mouse)){
					requestPaintPause.restart();
					controlArea.cursorShape = Qt.ArrowCursor;

					return
				}

				// The edit is finished: the shapes bound to an SDL model write their geometry back into it
				// (unchanged values do not report a change)
				graphicsView.updateSelectedShapeModels()

				let shape = graphicsView.findObject(mouse.x, mouse.y)
				if(graphicsView.isSelectionMode && mouse.modifiers & Qt.ControlModifier && !graphicsView.restrictSelect){//Ctrl
					if(shape !== null){
						if(!shape.isSelected && shape.canSelect){
							shape.isSelected = true;
							canvas.selectedShapeCount++
						}
						else {
							shape.isSelected = false;
							canvas.selectedShapeCount--
						}
					}
					else {
						graphicsView.clearSelection()
						canvas.selectedShapeCount = 0;
					}
				}
				else {//without Ctrl
					if(!wasMoving && shape !== null && !graphicsView.restrictSelect){
						if(canvas.selectedShapeCount > 1){
							graphicsView.clearSelection(shape)
							canvas.selectedShapeCount = 1;
							if(graphicsView.isEditMode){
								canvas.editShape = shape;
							}
						}
						if(shape.canSelect){
							shape.isSelected = true;
						}
					}
				}
				requestPaintPause.restart();
				controlArea.cursorShape = Qt.ArrowCursor;
			}

			onDoubleClicked: {
				if(graphicsView.receiveMouseEvents){
					graphicsView.mouseDoubleClicked(mouse)
				}
				if(graphicsView.restrictMouseReacion){
					return
				}

				wasMoving = false;
				isPressed = false;

			}

			onDeltaSignal: {
				// Shapes with tickers are moved in onPositionChanged
				if(graphicsView.isTickerPressHandled || graphicsView.tickerFocusedShape || graphicsView.isShapeDragActive
							|| graphicsView.isToolPressHandled){
					return
				}

				if (canvas.scaleCoeff < 0.0000001 || graphicsView.restrictMove){
					return;
				}

				//console.log("delta:::::: ", delta.x, delta.y)

				let found = false;
				let margin_ = Style.marginM;
				let interactiveShapes = graphicsView.getInteractiveShapes()
				
for (let i = 0; i < interactiveShapes.length; i++){
					let shape = interactiveShapes[i];
					if(shape.isSelected && !graphicsView.isTickerShape(shape) /*&& graphicsView.isSelectionMode*/){
						found = true;

						let deltaX_ = delta.x
						let deltaY_ = delta.y

						// fit to borders
						let correctShapePosition = false
						if(correctShapePosition){
							//correction of position relative to borders
							let boundingBoxPoints = graphicsView.boundingBoxPointsToScreen(shape.getBoundingBoxPoints(), shape)
							let topLeftPoint = boundingBoxPoints.topLeftPoint

							// let topRightPoint = boundingBoxPoints.topRightPoint
							// let bottomLeftPoint = boundingBoxPoints.bottomLeftPoint
							// let bottomRightPoint = boundingBoxPoints.bottomRightPoint

							let width_ = (boundingBoxPoints.topRightPoint.x - boundingBoxPoints.topLeftPoint.x);
							let height_ = (boundingBoxPoints.bottomLeftPoint.y - boundingBoxPoints.topLeftPoint.y);

							let newX = (topLeftPoint.x + delta.x);
							let newY = (topLeftPoint.y + delta.y );

							if(newX < margin_ && delta.x < 0){
								newX = margin_;
							}
							if(newY < margin_ && delta.y < 0){
								newY = margin_;
							}

							if(newX > (canvas.width  - width_) - margin_ && delta.x > 0){
								newX = (canvas.width  - width_) - margin_
							}
							if(newY > (canvas.height  - height_) - margin_&& delta.y > 0){
								newY = (canvas.height  - height_) - margin_
							}

							deltaX_ = newX - topLeftPoint.x
							deltaY_ = newY - topLeftPoint.y
						}// fit to borders

						if(graphicsView.isSelectionMode){
							shape.setCoordinateShift(deltaX_, deltaY_)
						}
					}
				}

				//moving all scene
				if(!found){
					let borderMargin = graphicsView.restrictMoveMargin;

					let wasLimitCorrection = false//canvas.deltaCorrection(canvas.deltaX + delta.x, canvas.deltaY + delta.y)

					let okScale = graphicsView.restrictMove && canvas.scaleCoeff <= graphicsView.minZoomLevel ? false : true
					let okWidth = borderMargin < 0 ? true : canvas.deltaX + delta.x > -1*(canvas.width * canvas.scaleCoeff  - borderMargin)  && canvas.deltaX + delta.x < (canvas.width - borderMargin);
					let okHeight = borderMargin < 0 ? true : canvas.deltaY + delta.y > -1*(canvas.height * canvas.scaleCoeff  - borderMargin)  && canvas.deltaY + delta.y < (canvas.height - borderMargin);

					let ok = okScale && okWidth && okHeight ;

					//console.log(wasLimitCorrection, okScale, okWidth, okHeight)

					if(!wasLimitCorrection && ok){
						canvas.deltaX += delta.x
						canvas.deltaY += delta.y
					}
				}

				canvas.requestPaint()
				//requestPaintPause.restart();
			}

			onWheel: {
				if (canvas.scaleCoeff == 0 || graphicsView.restrictZoom){
					if(controlArea.propagateWheelEvents){
						wheel.accepted = false;
					}

					return
				}

				let deltaX = (wheel.x + canvas.deltaX) / canvas.scaleCoeff
				let wheelDelta = wheel.angleDelta.y
				let scaleCoeff_ = canvas.scaleCoeff;
				if(wheelDelta > 0){//up
					if (canvas.scaleCoeff < graphicsView.maxZoomLevel){
						if(canvas.scaleCoeff < 1 && (canvas.scaleCoeff + scaleStep) > 1){
							scaleCoeff_ = 1
							// if(graphicsView.fitToBorders){
							// 	graphicsView.resetView(false)
							// }
						}
						else {
							scaleCoeff_ += scaleStep  * canvas.scaleCoeff;
						}
						if(scaleCoeff_ > graphicsView.maxZoomLevel){
							scaleCoeff_ = graphicsView.maxZoomLevel
						}
						// if(Math.abs(scaleCoeff_ - 1) <  0.000001){
						// 	if(graphicsView.fitToBorders){
						// 		graphicsView.resetView(false)
						// 	}
						// }
					}
				}
				else{//down
					let minZoom = graphicsView.minZoomLevel > -1 ? graphicsView.minZoomLevel : scaleStep * 2;
					if(canvas.scaleCoeff > minZoom){
						if(canvas.scaleCoeff > 1 && (canvas.scaleCoeff - scaleStep) < 1){
							scaleCoeff_ = 1
							// if(graphicsView.fitToBorders){
							// 	graphicsView.resetView(false)
							// }
						}
						else {
							scaleCoeff_ -= scaleStep * canvas.scaleCoeff;
						}
						if(scaleCoeff_ < minZoom){
							scaleCoeff_ = minZoom;
						}
						// if(Math.abs(scaleCoeff_ - 1) <  0.000001){
						// 	if(graphicsView.fitToBorders){
						// 		graphicsView.resetView(false)
						// 	}
						// }
					}
				}

				if(graphicsView.zoomOnlyInCenter){
					canvas.setScale(scaleCoeff_, canvas.width / 2, canvas.height / 2)
				}
				else {
					canvas.setScale(scaleCoeff_, wheel.x, wheel.y)
				}
			}


			function movingFunction(delta){//reimplemented
			}

			onPositionSignal: {
				if(graphicsView.isSelectionMode || graphicsView.isPointsEditMode){
					positionChangedPause.position = position;
					positionChangedPause.restart();
				}
			}

			onPositionChanged: {
				if(graphicsView.isRulerVisible || graphicsView.isCursorPositionVisible){
					graphicsView.updateCursorPosition(Qt.point(mouse.x, mouse.y))
				}
				if(graphicsView.receiveMouseEvents){
					graphicsView.mousePositionChanged(mouse)
				}
				if(graphicsView.restrictMouseReacion){
					return
				}

				if(graphicsView.onToolMouseMoved(mouse)){
					return
				}

				if(controlArea.isPressed){
					if(graphicsView.onTickerMouseMoved(mouse)){
						return
					}
				}
				else{
					graphicsView.updateTickerCursor(Qt.point(mouse.x, mouse.y))
				}

				if(!graphicsView.isSelectionMode && controlArea.isPressed){
					let interactiveShapes = graphicsView.getInteractiveShapes()

					
for (let i = 0; i < interactiveShapes.length; i++){
						let shape = interactiveShapes[i];
						shape.mousePositionChanged(mouse)
					}
				}

			}

			onEntered: {
				if(graphicsView.receiveMouseEvents){
					graphicsView.mouseEntered()
				}
			}
			onExited: {
				graphicsView.updateCursorPosition(null)
				if(graphicsView.receiveMouseEvents){
					graphicsView.mouseExited()
				}
			}

			PauseAnimation {
				id: positionChangedPause;

				duration: 100;
				property point position;
				onFinished: {
					graphicsView.hoverReaction(position);
					graphicsView.cursorPosition(position)
				}
			}
		}

		Rectangle{
			id: backgroundRec;

			x: canvas.deltaX;
			y: canvas.deltaY;

			width: graphicsView.drawingAreaWidth * canvas.scaleCoeff;
			height: graphicsView.drawingAreaHeight * canvas.scaleCoeff;
			property real topY: y;
			property real bottomY: y + height;
			property real leftX: x;
			property real rightX: x + width;

			color: "transparent";//Style.baseColor;
		}

		// The draw buffer: the buffered layers, below the canvas
		Canvas {
			id: bufferCanvas

			anchors.fill: parent;

			renderStrategy: graphicsView.renderStrategy
			antialiasing: graphicsView.canvasAntialiasing;

			property string paintedKey: ""

			onImageLoaded: {
				graphicsView.invalidateDrawBuffer()
				requestPaintPause.restart();
			}

			onPaint: {
				var ctx = bufferCanvas.getContext('2d');
				ctx.reset()
				ctx.clearRect(0, 0, bufferCanvas.width, bufferCanvas.height)

				if(!graphicsView.isDrawBufferEnabled || graphicsView.restrictDrawing){
					bufferCanvas.paintedKey = "" // cleared, to be painted again by updateDrawBuffer()
					return
				}

				// The view can have changed since the paint was requested
				canvas.setViewMatrixParams()
				bufferCanvas.paintedKey = graphicsView.getDrawBufferKey()

				for(let i = 0; i < graphicsView.layerModel.length; i++){
					let layer = graphicsView.layerModel[i];
					if(!graphicsView.isLayerBuffered(layer)){
						continue
					}

					layer.draw(ctx, layer.canApplyViewTransform ? canvasMatrix : canvasMatrixDefault)
				}

				graphicsView.bufferPaintCount++
			}
		}

		Canvas {
			id: canvas

			anchors.fill: parent;

			renderStrategy: graphicsView.renderStrategy

			antialiasing: graphicsView.canvasAntialiasing;

			property int selectedShapeCount: 0;
			property var editShape

			property real scaleCoeff: 1.0;
			property real scaleCoeffPrev: 1.0;
			property real deltaX: 0.0;
			property real deltaY: 0.0;

			property int selectedIndex: -1;

			onImageLoaded: {
				graphicsView.invalidateDrawBuffer()
				graphicsView.imageLoaded();
				requestPaintPause.restart();
			}

			onScaleCoeffChanged: {
				//console.log("scaleCoeff:::", scaleCoeff)
				graphicsView.scaleCoeff = scaleCoeff
				requestPaintPause.restart();
			}

			onDeltaXChanged: {
				graphicsView.contentX = -deltaX
			}

			onDeltaYChanged: {
				graphicsView.contentY = -canvas.deltaY
			}


			PauseAnimation {
				id: requestPaintPause;
				duration: graphicsView.paintPauseDuration
				onFinished: {
					canvas.requestPaint();
				}
			}

			PauseAnimation {
				id: requestPaintPauseLong;
				duration: 100
				onFinished: {
					canvas.requestPaint();
				}
			}

			PauseAnimation {
				id: requestPaintPauseVeryLong;
				duration: 500
				onFinished: {
					canvas.requestPaint();
				}
			}

			CanvasMatrix{
				id: canvasMatrix;
			}
			CanvasMatrix{
				id: canvasMatrixDefault;
			}

			function setScale(newScale, scaleX, scaleY){
				if (newScale < 0.0000001){
					return;
				}

				let scaleCoeffBack = canvas.scaleCoeff;
				if (scaleCoeffBack * newScale + canvas.deltaX === 0 ||
						scaleCoeffBack * newScale + canvas.deltaY === 0){

					return;
				}

				let newX = (scaleX - canvas.deltaX) / scaleCoeffBack * newScale + canvas.deltaX
				let newY = (scaleY - canvas.deltaY) / scaleCoeffBack * newScale + canvas.deltaY

				let wasLimitCorrection = false//deltaCorrection(canvas.deltaX - (newX - scaleX), canvas.deltaY - (newY - scaleY), newScale);

				if(!wasLimitCorrection){
					canvas.deltaX -= (newX - scaleX)
					canvas.deltaY -= (newY - scaleY)
				}

				canvas.scaleCoeff = newScale
				canvas.scaleCoeffPrev = newScale;

				canvas.setViewMatrixParams();
			}

			function deltaCorrection(deltaXArg, deltaYArg, scale_){
				if(scale_ == undefined){
					scale_ = canvas.scaleCoeff;
				}
				let wasLimitCorrection = false;
				if(graphicsView.translateXPositiveLimit !== undefined && deltaXArg > -graphicsView.translateXPositiveLimit * (scale_ - 1)){
					canvas.deltaX = -graphicsView.translateXPositiveLimit * (scale_ - 1)
					wasLimitCorrection = true
				}
				if(graphicsView.translateYPositiveLimit !== undefined && deltaYArg > -graphicsView.translateYPositiveLimit * (scale_ - 1)){
					canvas.deltaY = -graphicsView.translateYPositiveLimit* (scale_ - 1)
					wasLimitCorrection = true
				}
				if(graphicsView.translateXNegativeLimit !== undefined && deltaXArg < graphicsView.translateXNegativeLimit * (scale_ - 1) - canvas.width  *(scale_-1)){
					canvas.deltaX = graphicsView.translateXNegativeLimit * (scale_ - 1) - canvas.width * (scale_-1)
					wasLimitCorrection = true
				}
				if(graphicsView.translateYNegativeLimit !== undefined && deltaYArg < graphicsView.translateYNegativeLimit *(scale_-1) - canvas.height  *(scale_-1)){
					canvas.deltaY = graphicsView.translateYNegativeLimit *(scale_-1) - canvas.height * (scale_-1)
					wasLimitCorrection = true
				}
				return wasLimitCorrection;
			}

			function setViewMatrixParams(){
				canvasMatrix.setXScale(canvas.scaleCoeff);
				canvasMatrix.setYScale(canvas.scaleCoeff);
				canvasMatrix.setXTranslation(canvas.deltaX);
				canvasMatrix.setYTranslation(canvas.deltaY);
			}

			property var startPaintTime

			onPaint: {
				if(graphicsView.restrictDrawing){
					return;
				}
				startPaintTime = new Date().valueOf()
				//console.log("Canvas::onPaint")

				var ctx = canvas.getContext('2d');
				ctx.reset()
				ctx.clearRect(0, 0, canvas.width, canvas.height)

				canvas.setViewMatrixParams();

				graphicsView.updateDrawBuffer()

				for(let i = 0; i < graphicsView.layerModel.length; i++){
					let layer = graphicsView.layerModel[i];
					if(graphicsView.isLayerBuffered(layer)){
						continue // in the draw buffer
					}

					if(layer.canApplyViewTransform){
						layer.draw(ctx, canvasMatrix)
					}
					else {
						layer.draw(ctx, canvasMatrixDefault)
					}
				}

				graphicsView.painted()

			}//onPaint

			onPainted: {
				let endPaintTime = new Date().valueOf()
				//console.log("PAINT TIME:: ", endPaintTime - startPaintTime)
				graphicsView.paintTime(endPaintTime - startPaintTime)
				//graphicsView.painted()
			}

		}//canvas


	}//mainContainer


	// Only while it is shown: a hidden view, as a chart on another page, would take the keys from every table
	Shortcut {
		sequence: "Ctrl+C";
		enabled: graphicsView.visible;
		onActivated: {
			console.log("Ctrl+C");
			graphicsView.copySignal(canvas.selectedIndex);
		}
	}

	Shortcut {
		id: pasteShortcut;

		sequence: "Ctrl+V";
		enabled: graphicsView.visible;
		onActivated: {
			console.log("Ctrl+V");
			graphicsView.pasteSignal(canvas.selectedIndex);
		}
	}


	Shortcut {
		sequence: "Delete";
		enabled: graphicsView.visible;
		onActivated: {
			console.log("Delete");
			graphicsView.deleteSignal(canvas.selectedIndex);
		}
	}

	Shortcut {
		sequence: "Ctrl+Z";
		enabled: graphicsView.visible;
		onActivated: {
			console.log("Ctrl+Z");
			graphicsView.revertSignal();
		}
	}

	// Shortcut {
	// 	sequence: "F2";
	// 	enabled: true;
	// 	onActivated: {
	// 		//console.log("F2");
	// 		graphicsView.renameSignal(canvas.selectedIndex);
	// 	}
	// }

	Shortcut {
		sequence: "Ctrl+0";
		enabled: graphicsView.visible;
		onActivated: {
			//console.log("Ctrl + 0");
			graphicsView.resetView(true);
		}
	}



	GraphicsViewNavigator {
		id: navigatorItem

		anchors.right: mainContainer.right
		anchors.bottom: mainContainer.bottom
		anchors.margins: Style.marginS
		visible: graphicsView.isNavigatorVisible
		viewItem: graphicsView
		imageShape: graphicsView.navigatorShape
		z: 19
	}

	// Coordinate display: the mouse position in logical units of the display calibration
	Rectangle {
		id: cursorPositionLabel

		anchors.left: mainContainer.left
		anchors.bottom: mainContainer.bottom
		anchors.margins: Style.marginS
		width: cursorPositionText.width + 2 * Style.marginS
		height: cursorPositionText.height + Style.marginS
		radius: 2
		color: Style.baseColor
		opacity: 0.8
		visible: graphicsView.isCursorPositionVisible && graphicsView.cursorPositionText !== ""
		z: 19

		Text {
			id: cursorPositionText

			anchors.centerIn: parent
			font.pixelSize: Style.fontSizeXSmall
			color: Style.textColor
			text: graphicsView.cursorPositionText
		}
	}

	CustomScrollbar{
		id: scrollVert;

		anchors.right: parent.right;
		anchors.rightMargin: 1;
		anchors.bottom: parent.bottom;

		secondSize: 12;
		visible: graphicsView.hideScrollbars ? false : (backgroundRec.topY >=0 && backgroundRec.bottomY <= graphicsView.height) ? false : true;
		alwaysVisible: true;
		canDragOutOfBounds: true;
		targetItem: parent;
		z: (scrollVert.isOnTop && scrollHoriz.isOnTop) ? 21 : (!scrollVert.isOnTop && !scrollHoriz.isOnTop) ? 21 : 20 + scrollVert.isOnTop;
		property bool isOnTop: true;
		onContentYSignal: {
			requestPaintPause.restart();
		}
		onMovingSignal: {
			scrollVert.isOnTop = true;
			scrollHoriz.isOnTop = false;
		}

	}

	CustomScrollbar{
		id: scrollHoriz;

		anchors.right: parent.right;
		anchors.bottom: parent.bottom;
		anchors.bottomMargin: 1;

		secondSize: 12;

		visible: graphicsView.hideScrollbars ? false : (backgroundRec.leftX >=0 && backgroundRec.rightX <= graphicsView.width) ? false : true;
		alwaysVisible: true;
		canDragOutOfBounds: true;

		vertical: false;
		targetItem: parent;
		z: (scrollHoriz.isOnTop && scrollVert.isOnTop) ? 20 : (!scrollHoriz.isOnTop && !scrollVert.isOnTop) ? 20 : 20 + scrollHoriz.isOnTop;
		property bool isOnTop: false;
		onContentXSignal: {
			requestPaintPause.restart();
		}
		onMovingSignal: {
			scrollVert.isOnTop = false;
			scrollHoriz.isOnTop = true;
		}
	}

	// left button panel
	Button{
		id: leftMenuButton;

		x: graphicsView.leftMenuCoordinates.x
		y: graphicsView.leftMenuCoordinates.y

		width: Style.buttonWidthM;
		height: width;
		visible: graphicsView.hasLeftButtonMenu;

		iconSource: "../../../" + Style.getIconPath("Icons/More", Icon.State.On, Icon.Mode.Normal)
		onClicked: {
			leftMenuButtonPanel.isOpen = !leftMenuButtonPanel.isOpen
		}
	}

	DropShadow {
		anchors.fill: leftMenuButtonPanel;

		horizontalOffset: 1;
		verticalOffset: 1;

		radius: leftMenuButtonPanel.radius;
		color: Style.shadowColor;
		visible: leftMenuButton.visible;

		source: leftMenuButtonPanel;
	}

	Rectangle{
		id: leftMenuButtonPanel;

		anchors.left: leftMenuButton.right;
		anchors.leftMargin: Style.marginXS;
		anchors.verticalCenter: leftMenuButton.verticalCenter;

		height: Style.buttonWidthM + Style.marginXS;
		radius: 4;

		color: Style.baseColor;
		border.color: Style.shadowColor;
		clip: true;
		visible: leftMenuButton.visible;

		property bool isOpen: graphicsView.leftMenuIsOpen;
		property bool canRunAnim: !graphicsView.leftMenuIsOpen;
		onIsOpenChanged: {
			if(isOpen){
				if(canRunAnim){
					leftMenuWidthAnim.from = leftMenuButtonPanel.width;
					leftMenuWidthAnim.to = leftMenuButtonRow.width + 2*leftMenuButtonRow.anchors.leftMargin;
					leftMenuWidthAnim.start()
				}
				canRunAnim = true
			}
			else {
				leftMenuWidthAnim.from = leftMenuButtonPanel.width;
				leftMenuWidthAnim.to = 0;
				leftMenuWidthAnim.start()
			}
		}

		NumberAnimation {
			id: leftMenuWidthAnim

			target: leftMenuButtonPanel
			property: "width"
			duration: 100
		}

		Row{
			id: leftMenuButtonRow;

			anchors.left: parent.left;
			anchors.leftMargin: Style.marginXS;
			anchors.verticalCenter: parent.verticalCenter;

			height: leftMenuButton.height
			spacing: Style.marginXS;

			onWidthChanged: {
				if(graphicsView.leftMenuIsOpen){
					leftMenuButtonPanel.width = leftMenuButtonRow.width + 2*leftMenuButtonRow.anchors.leftMargin;
				}

			}

			Button{
				id: selectModeButton;

				anchors.verticalCenter: parent.verticalCenter;

				width: Style.buttonWidthM;
				height: width;

				property bool isActive: graphicsView.isSelectionMode;

				iconSource: "../../../" + Style.getIconPath("Icons/Pointer", Icon.State.On, isActive ? Icon.Mode.Normal : Icon.Mode.Disabled)

				tooltipText: qsTr("Selection mode")

				onClicked: {
					graphicsView.isSelectionMode = true;
					graphicsView.isEditMode = false;
					graphicsView.isPointsEditMode = false;
					graphicsView.isPointsAdditionMode = false;
					graphicsView.isPointsDeletionMode = false;
				}


			}
			Button{
				id: editModeButton;

				anchors.verticalCenter: parent.verticalCenter;

				width: Style.buttonWidthM;
				height: width;

				property bool isActive: graphicsView.isEditMode;

				iconSource: "../../../" + Style.getIconPath("Icons/Edit", Icon.State.On, isActive ? Icon.Mode.Normal : Icon.Mode.Disabled)

				tooltipText: qsTr("Edit mode")
				onClicked: {
					graphicsView.isSelectionMode = false;
					graphicsView.isEditMode = true;
					graphicsView.isPointsEditMode = false;
					graphicsView.isPointsAdditionMode = false;
					graphicsView.isPointsDeletionMode = false;
				}
			}
			Button{
				id: editPointsModeButton;

				anchors.verticalCenter: parent.verticalCenter;

				width: Style.buttonWidthM;
				height: width;

				property bool isActive: graphicsView.isPointsEditMode;

				iconSource: "../../../" + Style.getIconPath("Icons/PointsMove", Icon.State.On, isActive ? Icon.Mode.Normal : Icon.Mode.Disabled)
				tooltipText: qsTr("Edit points mode")
				onClicked: {
					graphicsView.isSelectionMode = false;
					graphicsView.isEditMode = false;
					graphicsView.isPointsEditMode = true;
					graphicsView.isPointsAdditionMode = false;
					graphicsView.isPointsDeletionMode = false;
				}
			}
			Button{
				id: addPointsModeButton;

				anchors.verticalCenter: parent.verticalCenter;

				width: Style.buttonWidthM;
				height: width;

				property bool isActive: graphicsView.isPointsAdditionMode;

				iconSource: "../../../" + Style.getIconPath("Icons/PointsAdd", Icon.State.On, isActive ? Icon.Mode.Normal : Icon.Mode.Disabled)
				tooltipText: qsTr("Add points mode")
				onClicked: {
					graphicsView.isSelectionMode = false;
					graphicsView.isEditMode = false;
					graphicsView.isPointsEditMode = false;
					graphicsView.isPointsAdditionMode = true;
					graphicsView.isPointsDeletionMode = false;
				}
			}
			Button{
				id: deletePointsModeButton;

				anchors.verticalCenter: parent.verticalCenter;

				width: Style.buttonWidthM;
				height: width;

				property bool isActive: graphicsView.isPointsDeletionMode;

				iconSource: "../../../" + Style.getIconPath("Icons/PointsSub", Icon.State.On, isActive ? Icon.Mode.Normal : Icon.Mode.Disabled)
				tooltipText: qsTr("Delete points mode")
				onClicked: {
					graphicsView.isSelectionMode = false;
					graphicsView.isEditMode = false;
					graphicsView.isPointsEditMode = false;
					graphicsView.isPointsAdditionMode = false;
					graphicsView.isPointsDeletionMode = true;
				}
			}
		}
	}


	// right button panel
	Button{
		id: rightMenuButton;

		x: graphicsView.rightMenuCoordinates.x
		y: graphicsView.rightMenuCoordinates.y

		width: Style.buttonWidthM;
		height: width;

		rotation: 90;
		visible: graphicsView.hasRightButtonMenu;

		iconSource: "../../../" + Style.getIconPath("Icons/More", Icon.State.On, Icon.Mode.Normal)
		onClicked: {
			rightMenuButtonPanel.isOpen = !rightMenuButtonPanel.isOpen
		}
	}
	DropShadow {

		anchors.fill: rightMenuButtonPanel;

		horizontalOffset: 1;
		verticalOffset: 1;

		radius: rightMenuButtonPanel.radius;
		visible: rightMenuButton.visible;
		color: Style.shadowColor;

		source: rightMenuButtonPanel;
	}

	Rectangle{
		id: rightMenuButtonPanel;

		anchors.top: rightMenuButton.bottom;
		anchors.topMargin: Style.marginXS;
		anchors.horizontalCenter: rightMenuButton.horizontalCenter;

		width: Style.buttonWidthM + Style.marginXS;
		radius: 4;

		color: Style.baseColor;
		border.color: Style.shadowColor;
		clip: true;
		visible: rightMenuButton.visible;

		property bool isOpen: graphicsView.rightMenuIsOpen;
		property bool canRunAnim: !graphicsView.rightMenuIsOpen;

		onIsOpenChanged: {
			if(isOpen){
				if(canRunAnim){
					rightMenuWidthAnim.from = rightMenuButtonPanel.height;
					rightMenuWidthAnim.to = rightMenuButtonColumn.height + 2*rightMenuButtonColumn.anchors.topMargin;
					rightMenuWidthAnim.start()
				}
				canRunAnim = true
			}
			else {
				rightMenuWidthAnim.from = rightMenuButtonPanel.height;
				rightMenuWidthAnim.to = 0;
				rightMenuWidthAnim.start()
			}
		}

		NumberAnimation {
			id: rightMenuWidthAnim

			target: rightMenuButtonPanel
			property: "height"
			duration: 100
		}

		Column{
			id: rightMenuButtonColumn;

			anchors.top: parent.top;
			anchors.topMargin: Style.marginXS;
			anchors.horizontalCenter: parent.horizontalCenter;

			width: rightMenuButton.width
			spacing: Style.marginXS;

			onHeightChanged: {
				if(graphicsView.rightMenuIsOpen){
					rightMenuButtonPanel.height = rightMenuButtonColumn.height + 2*rightMenuButtonColumn.anchors.topMargin
				}
			}

			Button{
				id: zoomIncreaseButton;

				width: parent.width;
				height: width;

				iconSource: "../../../" + Style.getIconPath("Icons/ZoomIn", Icon.State.On, Icon.Mode.Normal)

				tooltipText: qsTr("Zoom in")
				visible: graphicsView.hasZoomInButton

				onClicked: {
				}
				onPressed: {
					graphicsView.zoomIn()
					zoomInAnim.start();
				}
				onReleased: {
					zoomInAnim.stop();
				}
			}
			Button{
				id: zoomDecreaseButton;

				width: parent.width;
				height: width;

				iconSource: "../../../" + Style.getIconPath("Icons/ZoomOut", Icon.State.On, Icon.Mode.Normal)
				tooltipText: qsTr("Zoom out")
				visible: graphicsView.hasZoomOutButton

				onClicked: {

				}
				onPressed: {
					graphicsView.zoomOut()
					zoomOutAnim.start();
				}
				onReleased: {
					zoomOutAnim.stop();
				}

			}

			Button{
				id: resetViewButton;

				width: parent.width;
				height: width;

				//iconSource: "../../../" + Style.getIconPath("Icons/ZoomReset", Icon.State.On, Icon.Mode.Normal)
				iconSource: "../../../" + Style.getIconPath("Icons/FitToScreen", Icon.State.On, Icon.Mode.Normal)
				tooltipText: qsTr("Reset view")
				visible: graphicsView.hasResetViewButton

				onClicked: {
					graphicsView.resetView(true);
				}
			}

			Button{
				id: fitToScreenButton;

				width: parent.width;
				height: width;

				iconSource: "../../../" + Style.getIconPath("Icons/ZoomToFit", Icon.State.On, Icon.Mode.Normal)
				tooltipText: qsTr("Fit to view")
				visible: graphicsView.hasFitToViewButton

				onClicked: {
					graphicsView.fitToActiveLayer()
				}
			}
		}

		PauseAnimation {
			id: zoomInAnim;
			duration: 500
			onFinished: {
				graphicsView.zoomIn()
				start()
			}
		}
		PauseAnimation {
			id: zoomOutAnim;
			duration: 500
			onFinished: {
				graphicsView.zoomOut()
				start()
			}

		}
	}

}
