import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0

import imtcontrols 1.0


QtObject {
	id: shapeBase

	property Item viewItem: null;
	property var layer;

	// Calibration of the model (GraphicsCalibration2d, ShapeAttributes.calibrationId): the points are logical coordinates,
	// drawn at calibration.getPositionAt() as in iview::CShapeBase (STM_SHAPE)
	property var calibration: null
	property string calibrationId: "" // ID of the calibration in the GraphicsModel
	property bool hasCalibration: calibration ? true : false
	property bool isTouched: false;
	property bool isSelected: false;
	property bool canSelect: false;
	property bool isEditable: true;
	property bool showNodes: false;
	property bool showControlPoints: false;
	property int touchedNodeIndex: -1;
	property int highlightedNodeIndex: -1;
	property int editNodeIndex: -1;

	property var highlightedNodeCoordinate
	property var touchedNodeCoordinate

	property CanvasMatrix viewMatrix: CanvasMatrix{};
	property CanvasMatrix layerMatrix: CanvasMatrix{};
	// Only the temporary transformation of the older editing (BoundingBox rotation while dragging); identity otherwise.
	// Shapes of a GraphicsModel keep all geometry in the model; the offset of a ShapeGroup is origin.
	property CanvasMatrix shapeMatrix: CanvasMatrix{};
	// Offset of the local coordinates of the shape (the summed ShapeGroup.origin of the groups it is in), in view coordinates
	property point origin: Qt.point(0, 0)
	property CanvasMatrix tempMatrix: CanvasMatrix{};
	property CanvasMatrix identityMatrix: CanvasMatrix{};

	property var viewMode;
	property var points: [];

	property bool mouseIsPressed: false;
	property var mousePressedCoord: Qt.point(0,0);

	property bool isHidden: false;
	property var lineDashArray: [];

	// The SDL item (imt2d GraphicsShape) the shape is bound to, and the factory that created the shape for it.
	// Both are null for shapes that were not created from a GraphicsModel.
	property var shapeModel: null
	property var shapeFactory: null
	property bool isModelUpdating: false

	property Connections shapeModelConnections: Connections {
		target: shapeBase.shapeModel
		enabled: shapeBase.shapeModel !== null && shapeBase.shapeModel !== undefined
		ignoreUnknownSignals: true
		function onModelChanged(changeSet){
			if(!shapeBase.isModelUpdating){
				shapeBase.updateFromModel()
			}
		}
	}

	// Editing as in iview (CInteractiveShapeBase): a shape with hasTickers reports with getTouchState() what lies at a
	// screen position; GraphicsView routes the mouse to its tickers (onTickerMouseButton/onTickerMouseMove) or drags the
	// selected shapes (beginLogDrag/setLogDragPosition), as iview::CInteractiveViewLayer and CViewBase do.
	// Shapes without hasTickers keep the older editing (BoundingBox, edit modes of the view).
	property bool hasTickers: false
	// ShapeAttributes.isEditablePosition (iview::CInteractiveShapeBase::IsEditablePosition), true by default
	property bool isEditablePosition: true
	// The defaults of the editing flags, kept by the factory when it sets the flags of ShapeAttributes
	property var defaultAttributeFlags
	// A ticker is dragged (CInteractiveShapeBase::BeginTickerDrag ... EndTickerDrag)
	property bool isTickerDragActive: false

	// Touch states (iview::ITouchable::TouchState)
	readonly property int touchNone: 0
	readonly property int touchInactive: 1
	readonly property int touchTicker: 2
	readonly property int touchDraggable: 3
	readonly property int touchArea: 4
	readonly property int touchOther: 5

	// Edit modes of the view (iview::ISelectable::EditMode)
	readonly property int editModeNone: 0
	readonly property int editModeMove: 1
	readonly property int editModeAdd: 2
	readonly property int editModeRemove: 3

	signal shapeChanged();
	signal shapeInfo(var info);
	signal pointInfo(var info);

	signal mouseClicked(var mouseEvent)
	signal mousePressed(var mouseEvent)
	signal mouseReleased(var mouseEvent)
	signal mouseDoubleClicked(var mouseEvent)
	signal mousePositionChanged(var mouseEvent)
	signal mousePositionShift(real deltaX, real deltaY)

	onShapeChanged: {
		if(viewItem){
			if(viewItem.requestLayerPaint){
				viewItem.requestLayerPaint(layer);
			}
			else{
				viewItem.requestPaint();
			}
		}
	}

	onMousePressed: {
		mouseIsPressed = true;
		mousePressedCoord = Qt.point(mouseEvent.x, mouseEvent.y)
		if(viewItem.isPointsEditMode){
			editNodeIndex = findNodeIndex(mousePressedCoord)
		}
	}
	onMouseReleased: {
		mouseIsPressed = false;
		editNodeIndex = -1
	}

	onMouseClicked: {
	}

	function draw (ctx, transformMatrixArg){
	}

	function getParams(){
		return [];
	}

	function setPoints(pointList){
		points = pointList
	}

	// Model -> shape: takes over the values of the bound SDL item and repaints
	function updateFromModel(){
		if(!shapeModel || !shapeFactory){
			return
		}

		shapeFactory.updateQmlShape(shapeBase, shapeModel)
		if(shapeFactory.updateShapeAttributes !== undefined){
			shapeFactory.updateShapeAttributes(shapeBase, shapeModel)
		}
		shapeChanged()
	}

	// Shape -> model: writes the values changed on the canvas into the bound SDL item (one change notification)
	function updateModel(){
		if(!shapeModel || !shapeFactory){
			return
		}

		// Inside a transaction of the caller the changes are reported with it
		let isOwnTransaction = !shapeModel._internal.isTransaction

		isModelUpdating = true
		if(isOwnTransaction){
			shapeModel.beginChanges()
		}
		shapeFactory.updateShapeModel(shapeBase, shapeModel)
		if(isOwnTransaction){
			shapeModel.endChanges()
		}
		isModelUpdating = false
	}


	function drawComplex(ctx, transformMatrixArg){
		if(isHidden){
			return;
		}
		// The matrix of the layer is shared by all its shapes: the shape matrix goes into an own copy
		let shapeTransformMatrix = transformMatrixArg
		let ownMatrix = getShapeMatrix()
		if(!LinearAlgebra.isIdentityMatrix(ownMatrix)){
			shapeBase.tempMatrix.matrix = LinearAlgebra.multiplyByMatrix3x3(transformMatrixArg.matrix, ownMatrix)
			shapeTransformMatrix = shapeBase.tempMatrix
		}
		draw (ctx, shapeTransformMatrix)
		if(isSelected && viewItem.isEditMode){
			drawBoundingBox(ctx)
		}

		// Shapes with tickers draw their own tickers
		if(!hasTickers && isSelected && (viewItem.isPointsEditMode || viewItem.isPointsAdditionMode || viewItem.isPointsDeletionMode)){
			drawEditPoints(ctx)
		}

		if(showControlPoints){
			drawControlPoints(ctx, shapeTransformMatrix)
		}
	}

	function drawControlPoints(ctx, transformMatrixArg){

	}

	function drawEditPoints(ctx){
		ctx.globalAlpha = 1
		for(let i = 0; i < points.length; i++){
			let point = getScreenPosition(points[i]);
			DesignScheme.drawEditPoint(ctx, point)
		}
	}

	function drawBoundingBox(ctx){}

	// Ticker interface (shapes with hasTickers)

	// What is at the screen position (ITouchable::IsTouched): touchNone, touchInactive, touchTicker, touchDraggable ...
	function getTouchState(screenPosition){
		return touchNone
	}

	// Mouse button on a selected shape that is not dragged as a whole (IMouseActionObserver::OnMouseButton);
	// true if the shape takes the mouse, e.g. a ticker drag starts. button: Qt.LeftButton or Qt.RightButton
	function onTickerMouseButton(screenPosition, isDown, button){
		return false
	}

	// Whether the shape is moved with the selected shapes (IDraggable::IsDraggable)
	function isDraggable(){
		return isEditablePosition
	}

	// Mouse move while the shape has the mouse (IMouseActionObserver::OnMouseMove); true if the shape changed
	function onTickerMouseMove(screenPosition){
		return false
	}

	// Drag of the whole shape (CInteractiveShapeBase::BeginDrag/SetDragPosition) in screen positions
	function beginDrag(screenPosition){
		beginLogDrag(getLogPosition(screenPosition))
	}

	function setDragPosition(screenPosition){
		setLogDragPosition(getLogPosition(screenPosition))
	}

	function endDrag(){
		updateModel()
	}

	// The same in logical positions; reimplemented by the shapes
	function beginLogDrag(logPosition){
	}

	function setLogDragPosition(logPosition){
	}

	function beginTickerDrag(){
		isTickerDragActive = true
	}

	// The ticker drag is finished: the geometry goes into the model with one change notification
	function endTickerDrag(){
		if(isTickerDragActive){
			isTickerDragActive = false
			updateModel()
		}
	}

	// The geometry has changed during an edit (CInteractiveShapeBase::UpdateModelChanges): repaint now,
	// the model is written when the edit ends
	function updateModelChanges(){
		shapeChanged()
	}

	// The keyboard modifiers of the last mouse event of the view (CShapeBase::GetKeysState)
	function getKeysState(){
		return viewItem && viewItem.keyModifiers !== undefined ? viewItem.keyModifiers : 0
	}

	function getEditMode(){
		if(viewItem && viewItem.getEditMode !== undefined){
			return viewItem.getEditMode()
		}

		return editModeNone
	}

	// The line width in logical units within which a line of the shape at the screen position is touched
	// (CShapeBase::GetLocalLineWidth): the screen width divided by the scale of the view, with a calibration
	// multiplied by the local scale of its inverse; 0 where the calibration is not defined
	function getLocalLineWidth(screenPosition){
		let transform = getScreenTransform()
		let matrix = transform.matrix
		let viewScale = getApproxScale(matrix[0][0], matrix[0][1], matrix[1][0], matrix[1][1])
		if(!(viewScale > 0)){
			return 0
		}

		let logWidth = DesignScheme.logicalLineWidth / viewScale
		if(hasCalibration && calibration){
			let viewPosition = LinearAlgebra.transformPoint2d(screenPosition, transform.invertedMatrix)
			let position = calibration.getInvPositionAt(viewPosition)
			let positionX = calibration.getInvPositionAt(Qt.point(viewPosition.x + 1, viewPosition.y))
			let positionY = calibration.getInvPositionAt(Qt.point(viewPosition.x, viewPosition.y + 1))
			if(!position || !positionX || !positionY){
				return 0
			}

			logWidth *= getApproxScale(positionX.x - position.x, positionY.x - position.x, positionX.y - position.y, positionY.y - position.y)
		}

		return logWidth
	}

	// i2d::CMatrix2d::GetApproxScale: the Frobenius norm divided by sqrt(2)
	function getApproxScale(m11, m12, m21, m22){
		return Math.sqrt(m11 * m11 + m12 * m12 + m21 * m21 + m22 * m22) / Math.SQRT2
	}

	// CPolylineShape::DrawOrientationMarker for the screen line lineStart -> lineEnd: a dark triangle on the side of
	// the orthogonal (y, -x), a bright one on the other side; viewScale is the approximate scale of the view
	function drawOrientationMarker(ctx, lineStart, lineEnd, viewScale){
		let deltaX = lineEnd.x - lineStart.x
		let deltaY = lineEnd.y - lineStart.y
		let lineLength = Math.sqrt(deltaX * deltaX + deltaY * deltaY)
		if(lineLength < 1e-6){
			return
		}

		let scale = Math.sqrt(viewScale)
		let markerSizeX = 8 * scale
		let markerSizeY = 30 * scale
		let maxMarkerLength = Math.min(20, lineLength * 0.2)
		if(markerSizeY > maxMarkerLength){
			markerSizeX *= maxMarkerLength / markerSizeY
			markerSizeY = maxMarkerLength
		}

		let centerX = (lineStart.x + lineEnd.x) / 2
		let centerY = (lineStart.y + lineEnd.y) / 2
		let baseXx = deltaX / lineLength * markerSizeX
		let baseXy = deltaY / lineLength * markerSizeX
		let baseYx = deltaY / lineLength * markerSizeY
		let baseYy = -deltaX / lineLength * markerSizeY

		ctx.save()
		ctx.lineWidth = 1
		for(let side = 0; side < 2; side++){
			let sign = side === 0 ? -1 : 1
			ctx.beginPath()
			ctx.moveTo(centerX - baseXx, centerY - baseXy)
			ctx.lineTo(centerX + baseXx, centerY + baseXy)
			ctx.lineTo(centerX + sign * baseYx, centerY + sign * baseYy)
			ctx.closePath()
			ctx.fillStyle = side === 0 ? "#000000" : "#ffffff"
			ctx.strokeStyle = side === 0 ? "rgba(255,255,255,0.25)" : "rgba(0,0,0,0.25)"
			ctx.fill()
			ctx.stroke()
		}
		ctx.restore()
	}

	function drawTicker(ctx, screenPosition, tickerType){
		DesignScheme.drawTicker(ctx, screenPosition, tickerType)
	}

	function isInsideTicker(screenPosition, tickerPosition, tickerType){
		return DesignScheme.isInsideTicker(screenPosition, tickerPosition, tickerType)
	}

	// The translation by origin
	function getOriginMatrix(){
		return [
			[1, 0, origin.x],
			[0, 1, origin.y],
			[0, 0, 1]
		]
	}

	// The own transformation of the shape: the offset of its groups (origin) and the temporary shapeMatrix
	function getShapeMatrix(){
		if(origin.x === 0 && origin.y === 0){
			return shapeMatrix.matrix
		}

		return LinearAlgebra.multiplyByMatrix3x3(getOriginMatrix(), shapeMatrix.matrix)
	}

	// The transformation logical -> screen coordinates (view x layer x shape) and its inverse.
	// Both are computed again only if one of the three matrices has changed (zoom, pan, move of the shape),
	// not for every point.
	property var screenTransformCache: null

	function getScreenTransform(){
		let viewMatrixArg = viewItem.viewMatrix.matrix
		let layerMatrixArg = layer.layerMatrix.matrix
		let shapeMatrixArg = getShapeMatrix()

		let cache = screenTransformCache
		if(cache !== null
				&& LinearAlgebra.isEqualMatrix3x3(cache.viewMatrix, viewMatrixArg)
				&& LinearAlgebra.isEqualMatrix3x3(cache.layerMatrix, layerMatrixArg)
				&& LinearAlgebra.isEqualMatrix3x3(cache.shapeMatrix, shapeMatrixArg)){
			return cache
		}

		let matrix = LinearAlgebra.multiplyByMatrix3x3(viewMatrixArg, layerMatrixArg)
		matrix = LinearAlgebra.multiplyByMatrix3x3(matrix, shapeMatrixArg)

		cache = {
			"viewMatrix": LinearAlgebra.copyMatrix3x3(viewMatrixArg),
			"layerMatrix": LinearAlgebra.copyMatrix3x3(layerMatrixArg),
			"shapeMatrix": LinearAlgebra.copyMatrix3x3(shapeMatrixArg),
			"matrix": matrix,
			"invertedMatrix": LinearAlgebra.getInvertedMatrix3x3(matrix)
		}
		screenTransformCache = cache

		return cache
	}

	function getScreenPosition(logPosition){
		let matrix = getScreenTransform().matrix
		if(hasCalibration){
			logPosition = getCalibratedPosition(logPosition)
		}
		let screenPosition = LinearAlgebra.transformPoint2d(logPosition, matrix)
		return screenPosition
	}

	function getLogPosition(screenPosition){
		let matrix = getScreenTransform().invertedMatrix
		let logPosition = LinearAlgebra.transformPoint2d(screenPosition, matrix)
		if(hasCalibration){
			logPosition = getReverseCalibratedPosition(logPosition)
		}
		return logPosition
	}

	// Logical position -> view position; where the calibration is not defined the position itself (as in ACF)
	function getCalibratedPosition(position){
		let result = calibration ? calibration.getPositionAt(position) : null

		return result ? result : position
	}

	// View position -> logical position; where the calibration is not defined the position itself (as in ACF)
	function getReverseCalibratedPosition(position){
		let result = calibration ? calibration.getInvPositionAt(position) : null

		return result ? result : position
	}

	function findNodeIndex(position){
		let foundIndex = -1
		for(let i = 0; i < points.length; i++){
			let point = getScreenPosition(points[i])
			let pointSize = (DesignScheme.shapePointSize + Style.marginS)

			let dist = AnalyticGeometry.distanceBetweenPoints2d(point, position)

			if(dist <= pointSize){
				//console.log("DIST:: ", dist, i)
				return i
			}
		}
		return foundIndex;
	}



	function setCoordinateShift(deltaX, deltaY){
		//console.log("setCoordinateShift", deltaX, deltaY)
		let pointsListNew = [];

		for(let i = 0; i < points.length; i++){
			let point = points[i];
			let pointNew = Qt.point(0,0);
			let pointScreen = getScreenPosition(point)
			pointNew.x = pointScreen.x + deltaX;
			pointNew.y = pointScreen.y + deltaY;
			pointNew = getLogPosition(pointNew)
			pointsListNew.push(pointNew);
		}
		setPoints(pointsListNew);
	}

	function getPointDescription(pointIndex){
		let obj = ({})
		return obj
	}

	function getShapeDescription(){
		let obj = ({})
		return obj
	}

	function deletePoint(point){
		if(points.length < 3){
			return;
		}
		if(isSelected && viewItem.isPointsDeletionMode){
			let minDistance = Style.marginL
			for(let i = 0; i < points.length; i++){
				let shapePoint = getScreenPosition(points[i]);
				let dist = AnalyticGeometry.distanceBetweenPoints2d(point, shapePoint);
				if(dist <= minDistance){
					points.splice(i, 1);
					updateModel()
					break
				}
			}
		}

	}
	function addPoint(point){
		if(isSelected && viewItem.isPointsAdditionMode){
			let minDistancePointIndex = getNearestPointIndex(point);

			let logPosition = getLogPosition(point)
			if(minDistancePointIndex == points.length -1){
				//points.push(logPosition)
				points.splice(minDistancePointIndex, 0, logPosition);
			}
			else if(minDistancePointIndex == 0){
				//points.splice(0, 0, logPosition);
				points.splice(minDistancePointIndex + 1, 0, logPosition);
			}
			else {
				let prevDist = AnalyticGeometry.distanceBetweenPoints2d(point, getScreenPosition(points[minDistancePointIndex - 1]))
				let nextDist = AnalyticGeometry.distanceBetweenPoints2d(point, getScreenPosition(points[minDistancePointIndex + 1]))
				if(prevDist < nextDist){
					points.splice(minDistancePointIndex, 0, logPosition);
				}
				else {
					points.splice(minDistancePointIndex + 1, 0, logPosition);
				}
			}
			updateModel()
		}
	}

	function getNearestPointIndex(point){
		let minDistance = 1000000
		let minDistancePointIndex = -1;
		for(let i = 0; i < points.length; i++){
			let shapePoint = getScreenPosition(points[i]);
			let dist = AnalyticGeometry.distanceBetweenPoints2d(point, shapePoint);
			if(dist <= minDistance){
				minDistance  = dist;
				minDistancePointIndex = i;

			}
		}
		return minDistancePointIndex
	}

}

