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
	property CanvasMatrix shapeMatrix: CanvasMatrix{};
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
		if(!LinearAlgebra.isIdentityMatrix(shapeMatrix.matrix)){
			shapeBase.tempMatrix.matrix = LinearAlgebra.multiplyByMatrix3x3(transformMatrixArg.matrix, shapeMatrix.matrix)
			shapeTransformMatrix = shapeBase.tempMatrix
		}
		draw (ctx, shapeTransformMatrix)
		if(isSelected && viewItem.isEditMode){
			drawBoundingBox(ctx)
		}

		if(isSelected && (viewItem.isPointsEditMode || viewItem.isPointsAdditionMode || viewItem.isPointsDeletionMode)){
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

	// The transformation logical -> screen coordinates (view x layer x shape) and its inverse.
	// Both are computed again only if one of the three matrices has changed (zoom, pan, move of the shape),
	// not for every point.
	property var screenTransformCache: null

	function getScreenTransform(){
		let viewMatrixArg = viewItem.viewMatrix.matrix
		let layerMatrixArg = layer.layerMatrix.matrix
		let shapeMatrixArg = shapeMatrix.matrix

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

