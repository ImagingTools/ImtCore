import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0

import imtcontrols 1.0


QtObject {
	id: factoryManager

	property Item graphicsViewItem: null
	property var sdlShapeModel: null

	// The shapes are placed in the scene background (iqt2d::TViewExtenderCompBase::AddItemsToScene with SF_BACKGROUND):
	// a shape that is not a background shape goes into the inactive layer
	property bool isBackground: false
	// The layers a shape of the model can be connected to (iview::CViewBase::ConnectShape)
	readonly property var connectableLayerIds: ["background", "inactive", "active"]
	// The GraphicsModel given to setGraphicsModel
	property var sdlGraphicsModel: null
	// Whether this manager sets the calibration of the view (displayCalibrationId). A GraphicsModel added to a view with
	// GraphicsView.addShapeModel brings its shapes and calibrations, the view keeps its own display calibration.
	property bool isDisplayCalibrationOwner: true

	// Loads the tiles of a TiledImageShape without urlTemplate (e.g. GqlImageTileLoader), see TiledImageShape2d.tileLoader
	property var tileLoader: null

	// The calibrations of the GraphicsModel (m_calibrations) as GraphicsCalibration2d. A shape gets the calibration
	// named by ShapeAttributes.calibrationId (or by its ShapeGroup); the view gets the one of displayCalibrationId.
	property var sdlCalibrationModel: null
	property string displayCalibrationId: ""
	property var calibrations: []
	property Component calibrationComp: Component{GraphicsCalibration2d{}}

	property Component textShapeComp: Component{TextShape{}}
	property Component imageShapeComp: Component{ImageShape2d{}}
	property Component rectangleShapeComp: Component{RectangleShape{}}
	property Component polygonShapeComp: Component{PolygonShape{}}
	property Component polyLineShapeComp: Component{PolyLineShape{}}
	property Component segmentShapeComp: Component{SegmentShape{}}
	property Component diskSegmentShapeComp: Component{DiskSegmentShape{}}
	property Component circleShapeComp: Component{CircleShape{}}
	property Component annulusShapeComp: Component{AnnulusShape{}}
	property Component pointShapeComp: Component{PointShape{}}
	property Component tiledImageShapeComp: Component{TiledImageShape2d{}}
	property Component starShapeComp: Component{StarShape{}}
	property Component parallelogramShapeComp: Component{ParallelogramShape{}}
	property Component affineTransformationShapeComp: Component{AffineTransformationShape{}}
	property Component splineShapeComp: Component{SplineShape{}}
	property Component tubePolylineShapeComp: Component{TubePolylineShape{}}

	property var factoryList: []

	signal sdlShapesCreated();

	Component.onCompleted: {
		factoryList.push(textShapeSdlComp.createObject(factoryManager))
		factoryList.push(imageShapeSdlComp.createObject(factoryManager))
		factoryList.push(rectangleShapeSdlComp.createObject(factoryManager))
		factoryList.push(polygonShapeSdlComp.createObject(factoryManager))
		factoryList.push(polyLineShapeSdlComp.createObject(factoryManager))
		factoryList.push(lineShapeSdlComp.createObject(factoryManager))
		factoryList.push(annulusShapeSdlComp.createObject(factoryManager))
		factoryList.push(annulusSegmentShapeSdlComp.createObject(factoryManager))
		factoryList.push(circleShapeSdlComp.createObject(factoryManager))
		factoryList.push(pointShapeSdlComp.createObject(factoryManager))
		factoryList.push(tiledImageShapeSdlComp.createObject(factoryManager))
		factoryList.push(orientedCircleShapeSdlComp.createObject(factoryManager))
		factoryList.push(starShapeSdlComp.createObject(factoryManager))
		factoryList.push(parallelogramShapeSdlComp.createObject(factoryManager))
		factoryList.push(affineTransformationShapeSdlComp.createObject(factoryManager))
		factoryList.push(splineShapeSdlComp.createObject(factoryManager))
		factoryList.push(tubePolylineShapeSdlComp.createObject(factoryManager))
	}

	onSdlShapeModelChanged: {
		updateShapes()
	}

	onSdlCalibrationModelChanged: {
		updateCalibrations()
	}

	onDisplayCalibrationIdChanged: {
		updateDisplayCalibration()
	}

	property Connections sdlCalibrationModelConnections: Connections {
		target: factoryManager.sdlCalibrationModel
		enabled: factoryManager.sdlCalibrationModel !== null && factoryManager.sdlCalibrationModel !== undefined
		ignoreUnknownSignals: true
		function onCountChanged(){
			Qt.callLater(factoryManager.updateCalibrations)
		}
	}

	// Takes the calibrations, the display calibration and the shapes of the SDL GraphicsModel
	function setGraphicsModel(graphicsModel){
		sdlGraphicsModel = graphicsModel ? graphicsModel : null
		sdlCalibrationModel = graphicsModel && graphicsModel.m_calibrations ? graphicsModel.m_calibrations : null
		displayCalibrationId = graphicsModel && graphicsModel.m_displayCalibrationId ? graphicsModel.m_displayCalibrationId : ""
		sdlShapeModel = graphicsModel ? graphicsModel.m_shapes : null
	}

	function getCalibration(calibrationId){
		if(calibrationId === undefined || calibrationId === null || calibrationId === ""){
			return null
		}

		for(let i = 0; i < calibrations.length; i++){
			if(calibrations[i].calibrationId === calibrationId){
				return calibrations[i]
			}
		}

		return null
	}

	// Creates the calibrations of sdlCalibrationModel; one with an ID that is already there is updated in place
	function updateCalibrations(){
		let previous = calibrations
		let current = []
		let count = sdlCalibrationModel ? sdlCalibrationModel.count : 0
		for(let i = 0; i < count; i++){
			let sdlCalibration = sdlCalibrationModel.get(i).item
			let calibration = null
			for(let j = 0; j < previous.length; j++){
				if(previous[j].calibrationId === sdlCalibration.m_id && current.indexOf(previous[j]) < 0){
					calibration = previous[j]
					break
				}
			}

			if(!calibration){
				calibration = calibrationComp.createObject(factoryManager)
			}

			calibration.setFromSdl(sdlCalibration)
			current.push(calibration)
		}

		calibrations = current

		assignCalibrations()
		updateDisplayCalibration()

		for(let i = 0; i < previous.length; i++){
			if(current.indexOf(previous[i]) < 0){
				previous[i].destroy()
			}
		}

		if(graphicsViewItem){
			graphicsViewItem.requestPaint()
		}
	}

	// The shapes of this manager get the calibration of their calibrationId again
	function assignCalibrations(){
		if(!graphicsViewItem){
			return
		}

		let layerList = graphicsViewItem.layerModel
		for(let i = 0; i < layerList.length; i++){
			let shapes = layerList[i].shapeModel
			for(let j = 0; j < shapes.length; j++){
				if(isOwnShape(shapes[j])){
					shapes[j].calibration = getCalibration(shapes[j].calibrationId)
				}
			}
		}
	}

	function updateDisplayCalibration(){
		if(isDisplayCalibrationOwner && graphicsViewItem && graphicsViewItem.displayCalibration !== undefined){
			graphicsViewItem.displayCalibration = getCalibration(displayCalibrationId)
		}
	}

	// The calibration ID of the item (ShapeAttributes.calibrationId), "" if it names none
	function getItemCalibrationId(shapeItem){
		let attributes = shapeItem.m_attributes
		if(attributes && attributes.m_calibrationId){
			return attributes.m_calibrationId
		}

		return ""
	}

	// Shapes added to or removed from the model: the shapes are created anew.
	// Changes inside a shape item are taken over by the shape itself (GraphicsShapeBase.shapeModel).
	property Connections sdlShapeModelConnections: Connections {
		target: factoryManager.sdlShapeModel
		enabled: factoryManager.sdlShapeModel !== null && factoryManager.sdlShapeModel !== undefined
		ignoreUnknownSignals: true
		function onCountChanged(){
			// Several changes in a row (e.g. while the model is filled) create the shapes only once
			if(!factoryManager.isShapesUpdateRequested){
				factoryManager.isShapesUpdateRequested = true
				Qt.callLater(factoryManager.updateRequestedShapes)
			}
		}
	}

	property bool isShapesUpdateRequested: false

	function updateRequestedShapes(){
		if(isShapesUpdateRequested){
			updateShapes()
		}
	}

	// Creates the shapes of sdlShapeModel anew in the view, each in the layer of its layer type (getConnectLayer). Only the
	// shapes of this manager are replaced: shapes of other managers (other GraphicsModel of the view) and shapes added to
	// the layers directly stay.
	function updateShapes(){
		isShapesUpdateRequested = false
		if(!graphicsViewItem){
			return;
		}

		removeOwnShapes()
		if(!sdlShapeModel){
			graphicsViewItem.requestPaint()

			return
		}

		createShapeList(null)
	}

	// Removes the shapes of this manager from all layers of the view
	function removeOwnShapes(){
		if(!graphicsViewItem){
			return
		}

		let layerList = graphicsViewItem.layerModel
		for(let i = 0; i < layerList.length; i++){
			removeBoundShapes(layerList[i])
		}
	}

	// layerArg: the layer for all shapes without a layer type; null: every shape in the layer of its type
	function createShapeList(layerArg){
		if(layerArg){
			removeBoundShapes(layerArg)
		}

		for(let i = 0; i < sdlShapeModel.count; i++){
			let shapeItem = sdlShapeModel.get(i).item
			createShape(shapeItem, layerArg);
		}
		sdlShapesCreated()
	}

	// The layer type of the item (iview::IShape::GetLayerType): ShapeAttributes.layer, else the one of its ShapeGroup
	// (defaultLayerType), else "" (the default of the shape)
	function getShapeLayerType(shapeItem, defaultLayerType){
		let attributes = shapeItem.m_attributes
		if(attributes && attributes.m_layer){
			return attributes.m_layer
		}

		return defaultLayerType !== undefined && defaultLayerType !== null ? defaultLayerType : ""
	}

	// A shape the user can edit (iview::IInteractiveShape): a shape with tickers
	function isInteractiveShape(shape){
		return shape.hasTickers === true
	}

	// The layer of the view for the shape, as iview::CViewBase::ConnectShape. A shape without a layer type has the default
	// of its iview class: an interactive shape (CInteractiveShapeBase) is active, any other inactive (CShapeBase).
	// A shape of a model added as background that is not a background shape is inactive (TViewExtenderCompBase).
	// A shape that is not interactive is never connected to the active layer, but to the inactive one. Only the
	// background, inactive and active layers take shapes: for any other layer type null.
	function getConnectLayer(shape, layerType){
		let type = layerType
		if(type === undefined || type === null || type === ""){
			type = isInteractiveShape(shape) ? "active" : "inactive"
		}

		if(isBackground && type !== "background"){
			type = "inactive"
		}

		if(type === "active" && !isInteractiveShape(shape)){
			type = "inactive"
		}

		if(connectableLayerIds.indexOf(type) < 0){
			console.warn("GraphicsShapeFactoryManager: a shape cannot be connected to the layer", type)

			return null
		}

		return graphicsViewItem.getLayer(type)
	}

	// Creates the QML shape of the SDL item and connects it to the view.
	// layerArg: the layer for a shape without a layer type (connected to it directly, as IViewLayer::ConnectShape);
	// null or missing: the layer of its type (getConnectLayer). Without a view the shape goes into layerArg.
	// originArg: optional offset of the shape (the summed origins of the ShapeGroup items the shape is in)
	// calibrationIdArg: optional calibration of the ShapeGroup the shape is in; its own calibrationId has priority
	// layerTypeArg: optional layer type of the ShapeGroup the shape is in; its own ShapeAttributes.layer has priority
	// Returns false if there is no factory for the type or the shape cannot be connected.
	function createShape(shapeItem, layerArg, originArg, calibrationIdArg, layerTypeArg) {
		let calibrationId = getItemCalibrationId(shapeItem)
		if(calibrationId === "" && calibrationIdArg !== undefined){
			calibrationId = calibrationIdArg
		}

		let layerType = getShapeLayerType(shapeItem, layerTypeArg)

		let sdlShapeType = shapeItem.__typename;
		if(sdlShapeType == "ShapeGroup"){
			createShapeGroup(shapeItem, layerArg, originArg, calibrationId, layerType)

			return true
		}

		for(let i = 0; i < factoryList.length; i++){
			let factory = factoryList[i]
			let factoryType = factory.typeName

			if(sdlShapeType == factoryType){
				let shape = factory.createShapeObject(shapeItem)
				if(!shape){
					return false
				}

				// The layer the shape type is assigned to (as iqt2d::CImageViewComp assigns its image to the background)
				if(layerType === ""){
					layerType = factory.layerId
				}

				let layer = null
				if(!graphicsViewItem || (layerType === "" && layerArg)){
					layer = layerArg
				}
				else{
					layer = getConnectLayer(shape, layerType)
				}

				if(!layer){
					shape.shapeModel = null
					shape.destroy()

					return false
				}

				if(originArg !== undefined && shape.origin !== undefined){
					shape.origin = Qt.point(originArg.x, originArg.y)
				}

				layer.addShape(shape)
				if(shape.calibrationId !== undefined){
					shape.calibrationId = calibrationId
					shape.calibration = getCalibration(calibrationId)
				}

				return true
			}
		}

		console.warn("GraphicsShapeFactoryManager: there is no factory for the shape type", sdlShapeType)

		return false
	}

	function createShapeGroup(groupItem, layerArg, originArg, calibrationIdArg, layerTypeArg){
		let origin = Qt.point(0, 0)
		if(groupItem.m_origin){
			origin = Qt.point(groupItem.m_origin.m_x, groupItem.m_origin.m_y)
		}
		if(originArg !== undefined){
			origin = Qt.point(origin.x + originArg.x, origin.y + originArg.y)
		}

		let shapes = groupItem.m_shapes
		if(!shapes){
			return
		}

		for(let i = 0; i < shapes.count; i++){
			createShape(shapes.get(i).item, layerArg, origin, calibrationIdArg, layerTypeArg)
		}
	}

	// Moves the shapes of the layer from firstShapeIndex on by the offset (ShapeGroup.origin): the offset is the origin of
	// the shape, the geometry in the model stays local
	function translateShapes(layerArg, firstShapeIndex, offset){
		if(offset.x == 0 && offset.y == 0){
			return
		}

		for(let i = firstShapeIndex; i < layerArg.shapeModel.length; i++){
			let shape = layerArg.shapeModel[i]
			if(shape.origin !== undefined){
				shape.origin = Qt.point(shape.origin.x + offset.x, shape.origin.y + offset.y)
			}
		}
	}

	function addFactory(factorySdlComp, shapeComp){
		let obj = factorySdlComp.createObject(factoryManager)
		if(shapeComp !==undefined){
			obj.qmlShapeComp = shapeComp
		}

		factoryList.push(obj)
	}

	function clearShapes(){
		releaseShapes(graphicsViewItem.getActiveLayer())
		releaseShapes(graphicsViewItem.getInactiveLayer())
		releaseShapes(graphicsViewItem.getBackgroundLayer())
		releaseShapes(graphicsViewItem.getToolsLayer())
	}

	function isOwnShape(shape){
		return shape.shapeFactory !== undefined && factoryList.indexOf(shape.shapeFactory) >= 0
	}

	// Removes all shapes from the layer; the shapes created by this manager are unbound from their SDL items
	function releaseShapes(layerArg){
		for(let i = 0; i < layerArg.shapeModel.length; i++){
			let shape = layerArg.shapeModel[i]
			if(isOwnShape(shape)){
				shape.shapeModel = null
			}
		}

		layerArg.clear()
	}

	// Removes only the shapes created by this manager from the layer and unbinds them
	function removeBoundShapes(layerArg){
		let shapeList = []
		for(let i = 0; i < layerArg.shapeModel.length; i++){
			let shape = layerArg.shapeModel[i]
			if(isOwnShape(shape)){
				shape.shapeModel = null
			}
			else{
				shapeList.push(shape)
			}
		}

		layerArg.shapeModel = shapeList
	}


	//factories
	property Component textShapeSdlComp: Component{
		GraphicsShapeFactoryBase{
			typeName: "TextLabelShape"
			qmlShapeComp: factoryManager.textShapeComp

			function updateQmlShape(textObj, shapeItemArg) {
				let rectangle2d = shapeItemArg.m_rect

				let fontFamily = shapeItemArg.m_fontName
				let fontSize = shapeItemArg.m_fontSize

				if(fontFamily == undefined || fontFamily == ""){
					fontFamily = Style.fontFamily
				}
				if(fontSize == undefined || fontSize <= 0){
					fontSize = Style.fontSizeM
				}

				textObj.points = [getPoint(rectangle2d.m_topLeft), getPoint(rectangle2d.m_bottomRight)]
				textObj.fontFamily = fontFamily
				textObj.fontSize = fontSize
				textObj.fillColor = getColor(getBrush(shapeItemArg), Style.textColor)
				textObj.strokeColor = getColor(getPen(shapeItemArg), Style.textColor)
				textObj.text = shapeItemArg.m_text
			}

			function updateShapeModel(textObj, shapeItemArg) {
				if(textObj.points.length < 2){
					return
				}

				setPoint(shapeItemArg.m_rect.m_topLeft, textObj.points[0])
				setPoint(shapeItemArg.m_rect.m_bottomRight, textObj.points[1])
			}
		}
	}
	property Component imageShapeSdlComp: Component{
		GraphicsShapeFactoryBase{
			typeName: "ImageShape"
			qmlShapeComp: factoryManager.imageShapeComp

			function getMimeType(imageFormat){
				if(imageFormat == "JPEG"){
					return "image/jpeg"
				}
				if(imageFormat == "SVG"){
					return "image/svg+xml"
				}

				return "image/png"
			}

			function updateQmlShape(imageObj, shapeItemArg) {
				let rectangle2d = shapeItemArg.m_rect
				let point1 = getPoint(rectangle2d.m_topLeft)
				let point2 = getPoint(rectangle2d.m_bottomRight)

				imageObj.points = [point1]
				imageObj.width = point2.x - point1.x
				imageObj.height = point2.y - point1.y
				imageObj.imageSource = "data:" + getMimeType(shapeItemArg.m_imageFormat) + ";base64," + shapeItemArg.m_imageData
			}

			function updateShapeModel(imageObj, shapeItemArg) {
				if(imageObj.points.length < 1){
					return
				}

				let topLeft = imageObj.points[0]
				setPoint(shapeItemArg.m_rect.m_topLeft, topLeft)
				setPoint(shapeItemArg.m_rect.m_bottomRight, Qt.point(topLeft.x + imageObj.width, topLeft.y + imageObj.height))
			}
		}
	}
	property Component rectangleShapeSdlComp: Component{
		GraphicsShapeFactoryBase{
			typeName: "Rectangle2dShape"
			qmlShapeComp: factoryManager.rectangleShapeComp

			function updateQmlShape(recObj, shapeItemArg) {
				let rectangle2d = shapeItemArg.m_rectangle2d
				let topLeft = getPoint(rectangle2d.m_topLeft)
				let bottomRight = getPoint(rectangle2d.m_bottomRight)

				recObj.points = [topLeft]
				recObj.width = bottomRight.x - topLeft.x
				recObj.height = bottomRight.y - topLeft.y

				let pen = getPen(shapeItemArg)
				let brush = getBrush(shapeItemArg)
				recObj.color = getColor(brush, recObj.color)
				recObj.borderColor = getColor(pen, recObj.borderColor)
				recObj.penAlpha = getAlpha(pen, recObj.penAlpha)
				recObj.brashAlpha = getAlpha(brush, recObj.brashAlpha)
			}

			function updateShapeModel(recObj, shapeItemArg) {
				if(recObj.points.length < 1){
					return
				}

				let topLeft = recObj.points[0]
				setPoint(shapeItemArg.m_rectangle2d.m_topLeft, topLeft)
				setPoint(shapeItemArg.m_rectangle2d.m_bottomRight, Qt.point(topLeft.x + recObj.width, topLeft.y + recObj.height))
			}
		}
	}
	property Component polygonShapeSdlComp: Component{
		GraphicsShapeFactoryBase{
			typeName: "Polygon2dShape"
			qmlShapeComp: factoryManager.polygonShapeComp

			// A closed polygon as iview::CPolygonShape, an open one as iview::CPolylineShape
			function updateQmlShape(shapeObj, shapeItemArg) {
				let polygon2d = shapeItemArg.m_polygon2d
				let pen = getPen(shapeItemArg)
				let brush = getBrush(shapeItemArg)
				let isPolyline = polygon2d.m_isClosed === false

				shapeObj.isPolyline = isPolyline
				shapeObj.isClosed = !isPolyline
				shapeObj.points = getPointList(polygon2d.m_points)
				shapeObj.penAlpha = getAlpha(pen, shapeObj.penAlpha)
				shapeObj.lineWidth = getPenWidth(pen, shapeObj.lineWidth)

				if(isPolyline){
					shapeObj.color = getColor(pen, "black")

					return
				}

				shapeObj.color = getColor(brush, shapeObj.color)
				shapeObj.borderColor = getColor(pen, shapeObj.borderColor)
				shapeObj.brashAlpha = getAlpha(brush, shapeObj.brashAlpha)
			}

			function updateShapeModel(shapeObj, shapeItemArg) {
				let polygon2d = shapeItemArg.m_polygon2d
				setPointList(polygon2d, polygon2d.m_points, shapeObj.points)

				// A closed polyline can be opened at a node (edit mode remove, right button)
				if(shapeObj.isPolyline && polygon2d.m_isClosed !== shapeObj.isClosed){
					polygon2d.m_isClosed = shapeObj.isClosed
				}
			}
		}
	}
	property Component polyLineShapeSdlComp: Component{
		GraphicsShapeFactoryBase{
			typeName: "Polyline2dShape"
			qmlShapeComp: factoryManager.polygonShapeComp

			// As iview::CPolylineShape, always open
			function updateQmlShape(lineObj, shapeItemArg) {
				let pen = getPen(shapeItemArg)

				lineObj.isPolyline = true
				lineObj.isClosed = false
				lineObj.points = getPointList(shapeItemArg.m_polyline2d.m_points)
				lineObj.color = getColor(pen, "black")
				lineObj.penAlpha = getAlpha(pen, 1)
				lineObj.lineWidth = getPenWidth(pen, 1)
			}

			function updateShapeModel(lineObj, shapeItemArg) {
				let polyline2d = shapeItemArg.m_polyline2d
				setPointList(polyline2d, polyline2d.m_points, lineObj.points)
			}
		}
	}
	property Component lineShapeSdlComp: Component{
		GraphicsShapeFactoryBase{
			typeName: "Line2dShape"
			qmlShapeComp: factoryManager.polyLineShapeComp

			function updateQmlShape(lineObj, shapeItemArg) {
				let line = shapeItemArg.m_line
				let pen = getPen(shapeItemArg)

				lineObj.points = [getPoint(line.m_point1), getPoint(line.m_point2)]
				lineObj.color = getColor(pen, "black")
				lineObj.penAlpha = getAlpha(pen, 1)
				lineObj.lineWidth = getPenWidth(pen, 1)
			}

			function updateShapeModel(lineObj, shapeItemArg) {
				if(lineObj.points.length < 2){
					return
				}

				setPoint(shapeItemArg.m_line.m_point1, lineObj.points[0])
				setPoint(shapeItemArg.m_line.m_point2, lineObj.points[1])
			}
		}
	}
	property Component annulusShapeSdlComp: Component{
		GraphicsShapeFactoryBase{
			typeName: "AnnulusShape"
			qmlShapeComp: factoryManager.annulusShapeComp

			// As iview::CAnnulusShape
			function updateQmlShape(annulusObj, shapeItemArg) {
				let annulus = shapeItemArg.m_annulus
				let pen = getPen(shapeItemArg)
				let brush = getBrush(shapeItemArg)

				annulusObj.isSegment = false
				annulusObj.center = getPoint(annulus.m_center)
				annulusObj.innerRadius = annulus.m_innerRadius
				annulusObj.outerRadius = annulus.m_outerRadius

				annulusObj.color = getColor(brush, annulusObj.color)
				annulusObj.borderColor = getColor(pen, annulusObj.borderColor)
				annulusObj.borderWidth = getPenWidth(pen, annulusObj.borderWidth)
				annulusObj.penAlpha = getAlpha(pen, annulusObj.penAlpha)
				annulusObj.brashAlpha = getAlpha(brush, annulusObj.brashAlpha)
			}

			function updateShapeModel(annulusObj, shapeItemArg) {
				let annulus = shapeItemArg.m_annulus
				setPoint(annulus.m_center, annulusObj.center)
				annulus.m_innerRadius = annulusObj.innerRadius
				annulus.m_outerRadius = annulusObj.outerRadius
			}
		}
	}
	property Component annulusSegmentShapeSdlComp: Component{
		GraphicsShapeFactoryBase{
			typeName: "AnnulusSegmentShape"
			qmlShapeComp: factoryManager.annulusShapeComp

			// As iview::CAnnulusSegmentShape, with the angles of i2d::CAnnulusSegment (radians, from beginAngle to endAngle)
			function updateQmlShape(segmentObj, shapeItemArg) {
				let segment = shapeItemArg.m_annulusSegment
				let pen = getPen(shapeItemArg)
				let brush = getBrush(shapeItemArg)

				segmentObj.isSegment = true
				segmentObj.center = getPoint(segment.m_center)
				segmentObj.innerRadius = segment.m_innerRadius
				segmentObj.outerRadius = segment.m_outerRadius
				segmentObj.beginAngle = segment.m_beginAngle
				segmentObj.endAngle = segment.m_endAngle

				segmentObj.color = getColor(brush, segmentObj.color)
				segmentObj.borderColor = getColor(pen, segmentObj.borderColor)
				segmentObj.borderWidth = getPenWidth(pen, segmentObj.borderWidth)
				segmentObj.penAlpha = getAlpha(pen, segmentObj.penAlpha)
				segmentObj.brashAlpha = getAlpha(brush, segmentObj.brashAlpha)
			}

			function updateShapeModel(segmentObj, shapeItemArg) {
				let segment = shapeItemArg.m_annulusSegment
				setPoint(segment.m_center, segmentObj.center)
				segment.m_innerRadius = segmentObj.innerRadius
				segment.m_outerRadius = segmentObj.outerRadius
				segment.m_beginAngle = segmentObj.beginAngle
				segment.m_endAngle = segmentObj.endAngle
			}
		}
	}
	property Component circleShapeSdlComp: Component{
		GraphicsShapeFactoryBase{
			typeName: "CircleShape"
			qmlShapeComp: factoryManager.circleShapeComp

			function updateQmlShape(circleObj, shapeItemArg) {
				let circle = shapeItemArg.m_circle
				let pen = getPen(shapeItemArg)
				let brush = getBrush(shapeItemArg)

				circleObj.center = getPoint(circle.m_center)
				circleObj.radius = circle.m_radius

				circleObj.color = getColor(brush, circleObj.color)
				circleObj.borderColor = getColor(pen, circleObj.borderColor)
				circleObj.borderWidth = getPenWidth(pen, circleObj.borderWidth)
				circleObj.penAlpha = getAlpha(pen, circleObj.penAlpha)
				circleObj.brashAlpha = getAlpha(brush, circleObj.brashAlpha)
			}

			function updateShapeModel(circleObj, shapeItemArg) {
				setPoint(shapeItemArg.m_circle.m_center, circleObj.center)
				shapeItemArg.m_circle.m_radius = circleObj.radius
			}
		}
	}
	property Component pointShapeSdlComp: Component{
		GraphicsShapeFactoryBase{
			typeName: "Point2dShape"
			qmlShapeComp: factoryManager.pointShapeComp

			function updateQmlShape(pointObj, shapeItemArg) {
				let pen = getPen(shapeItemArg)
				let brush = getBrush(shapeItemArg)

				pointObj.center = getPoint(shapeItemArg.m_point)
				pointObj.color = getColor(brush, getColor(pen, pointObj.color))
				pointObj.borderColor = getColor(pen, pointObj.borderColor)
				pointObj.penAlpha = getAlpha(pen, pointObj.penAlpha)
				pointObj.brashAlpha = getAlpha(brush, pointObj.brashAlpha)
			}

			function updateShapeModel(pointObj, shapeItemArg) {
				setPoint(shapeItemArg.m_point, pointObj.center)
			}
		}
	}
	property Component orientedCircleShapeSdlComp: Component{
		GraphicsShapeFactoryBase{
			typeName: "OrientedCircleShape"
			qmlShapeComp: factoryManager.circleShapeComp

			// As iview::COrientedCircleShape
			function updateQmlShape(circleObj, shapeItemArg) {
				let circle = shapeItemArg.m_orientedCircle
				let pen = getPen(shapeItemArg)
				let brush = getBrush(shapeItemArg)

				circleObj.isOrientationVisible = true
				circleObj.isOrientedOutside = circle.m_isOrientedOutside ? true : false
				circleObj.center = getPoint(circle.m_center)
				circleObj.radius = circle.m_radius

				circleObj.color = getColor(brush, "transparent")
				circleObj.borderColor = getColor(pen, circleObj.borderColor)
				circleObj.borderWidth = getPenWidth(pen, circleObj.borderWidth)
				circleObj.penAlpha = getAlpha(pen, circleObj.penAlpha)
				circleObj.brashAlpha = getAlpha(brush, circleObj.brashAlpha)
			}

			function updateShapeModel(circleObj, shapeItemArg) {
				setPoint(shapeItemArg.m_orientedCircle.m_center, circleObj.center)
				shapeItemArg.m_orientedCircle.m_radius = circleObj.radius
			}
		}
	}
	property Component starShapeSdlComp: Component{
		GraphicsShapeFactoryBase{
			typeName: "StarShape"
			qmlShapeComp: factoryManager.starShapeComp

			function updateQmlShape(starObj, shapeItemArg) {
				starObj.center = getPoint(shapeItemArg.m_point)
				starObj.color = getColor(getPen(shapeItemArg), starObj.color)
			}

			function updateShapeModel(starObj, shapeItemArg) {
				setPoint(shapeItemArg.m_point, starObj.center)
			}
		}
	}
	property Component parallelogramShapeSdlComp: Component{
		GraphicsShapeFactoryBase{
			typeName: "Parallelogram2dShape"
			qmlShapeComp: factoryManager.parallelogramShapeComp

			// As iview::CParallelogramShape
			function updateQmlShape(shapeObj, shapeItemArg) {
				let parallelogram = shapeItemArg.m_parallelogram
				let pen = getPen(shapeItemArg)
				let brush = getBrush(shapeItemArg)

				shapeObj.translation = getPoint(parallelogram.m_translation)
				shapeObj.axisX = getPoint(parallelogram.m_axisX)
				shapeObj.axisY = getPoint(parallelogram.m_axisY)

				shapeObj.color = getColor(brush, shapeObj.color)
				shapeObj.borderColor = getColor(pen, shapeObj.borderColor)
				shapeObj.lineWidth = getPenWidth(pen, shapeObj.lineWidth)
				shapeObj.penAlpha = getAlpha(pen, shapeObj.penAlpha)
				shapeObj.brashAlpha = getAlpha(brush, shapeObj.brashAlpha)
			}

			function updateShapeModel(shapeObj, shapeItemArg) {
				let parallelogram = shapeItemArg.m_parallelogram
				setPoint(parallelogram.m_translation, shapeObj.translation)
				setPoint(parallelogram.m_axisX, shapeObj.axisX)
				setPoint(parallelogram.m_axisY, shapeObj.axisY)
			}
		}
	}
	property Component affineTransformationShapeSdlComp: Component{
		GraphicsShapeFactoryBase{
			typeName: "AffineTransformation2dShape"
			qmlShapeComp: factoryManager.affineTransformationShapeComp

			// As iview::CAffineTransformation2dShape
			function updateQmlShape(shapeObj, shapeItemArg) {
				let transformation = shapeItemArg.m_transformation

				shapeObj.translation = getPoint(transformation.m_translation)
				shapeObj.axisX = getPoint(transformation.m_axisX)
				shapeObj.axisY = getPoint(transformation.m_axisY)
				shapeObj.activeControlPoints = hasValue(shapeItemArg, "m_activeControlPoints")
							? shapeItemArg.m_activeControlPoints : shapeObj.allPoints
			}

			function updateShapeModel(shapeObj, shapeItemArg) {
				let transformation = shapeItemArg.m_transformation
				setPoint(transformation.m_translation, shapeObj.translation)
				setPoint(transformation.m_axisX, shapeObj.axisX)
				setPoint(transformation.m_axisY, shapeObj.axisY)
			}
		}
	}
	property Component splineShapeSdlComp: Component{
		GraphicsShapeFactoryBase{
			typeName: "Spline2dShape"
			qmlShapeComp: factoryManager.splineShapeComp

			// As iview::CSplineShape
			function updateQmlShape(splineObj, shapeItemArg) {
				let pen = getPen(shapeItemArg)

				splineObj.points = getPointList(shapeItemArg.m_spline2d.m_points)
				splineObj.color = getColor(pen, "black")
				splineObj.penAlpha = getAlpha(pen, 1)
				splineObj.lineWidth = getPenWidth(pen, 1)
			}

			function updateShapeModel(splineObj, shapeItemArg) {
				let spline2d = shapeItemArg.m_spline2d
				setPointList(spline2d, spline2d.m_points, splineObj.points)
			}
		}
	}
	property Component tubePolylineShapeSdlComp: Component{
		GraphicsShapeFactoryBase{
			typeName: "TubePolyline2dShape"
			qmlShapeComp: factoryManager.tubePolylineShapeComp

			// As iview::CTubePolylineShape: the nodes with their tube ranges
			function updateQmlShape(tubeObj, shapeItemArg) {
				let polyline = shapeItemArg.m_tubePolyline2d
				let pen = getPen(shapeItemArg)
				let points = []
				let ranges = []
				let nodes = polyline.m_nodes
				for(let i = 0; nodes && i < nodes.count; i++){
					let node = nodes.get(i).item
					points.push(getPoint(node.m_point))
					ranges.push({"min": node.m_tubeMin, "max": node.m_tubeMax})
				}

				tubeObj.isClosed = polyline.m_isClosed ? true : false
				tubeObj.tubeRanges = ranges
				tubeObj.points = points
				tubeObj.color = getColor(pen, "black")
				tubeObj.penAlpha = getAlpha(pen, 1)
				tubeObj.lineWidth = getPenWidth(pen, 1)
			}

			function updateShapeModel(tubeObj, shapeItemArg) {
				let polyline = shapeItemArg.m_tubePolyline2d
				let nodes = polyline.m_nodes
				if(!nodes){
					return
				}

				let points = tubeObj.points
				let ranges = tubeObj.getCompleteTubeRanges()
				let count = Math.min(nodes.count, points.length)
				for(let i = 0; i < count; i++){
					let node = nodes.get(i).item
					setPoint(node.m_point, points[i])
					node.m_tubeMin = ranges[i].min
					node.m_tubeMax = ranges[i].max
				}

				while(nodes.count > points.length){
					nodes.removeElement(nodes.count - 1)
				}

				for(let i = nodes.count; i < points.length; i++){
					let node = polyline.createNodesArrayElement()
					node.emplacePoint()
					node.m_point.m_x = points[i].x
					node.m_point.m_y = points[i].y
					node.m_tubeMin = ranges[i].min
					node.m_tubeMax = ranges[i].max
					nodes.appendElement(node)
				}

				if(polyline.m_isClosed !== tubeObj.isClosed){
					polyline.m_isClosed = tubeObj.isClosed
				}
			}
		}
	}
	property Component tiledImageShapeSdlComp: Component{
		GraphicsShapeFactoryBase{
			typeName: "TiledImageShape"
			qmlShapeComp: factoryManager.tiledImageShapeComp
			layerId: "background"

			function updateQmlShape(imageObj, shapeItemArg) {
				let source = shapeItemArg.m_source
				let topLeft = getPoint(shapeItemArg.m_rect.m_topLeft)
				let bottomRight = getPoint(shapeItemArg.m_rect.m_bottomRight)

				imageObj.imageRect = Qt.rect(topLeft.x, topLeft.y, bottomRight.x - topLeft.x, bottomRight.y - topLeft.y)
				imageObj.imageId = source.m_imageId
				imageObj.imageWidth = source.m_imageSize.m_x
				imageObj.imageHeight = source.m_imageSize.m_y
				imageObj.tileSize = source.m_tileSize
				imageObj.levelCount = source.m_levelCount
				imageObj.urlTemplate = source.m_urlTemplate ? source.m_urlTemplate : ""
				imageObj.tileLoader = imageObj.urlTemplate === "" ? factoryManager.tileLoader : null
				imageObj.windowId = source.m_window ? source.m_window : ""
				imageObj.lutId = source.m_lut ? source.m_lut : ""
			}
		}
	}
}
