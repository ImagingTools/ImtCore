import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0

import imtcontrols 1.0


QtObject {
	id: factoryManager

	property Item graphicsViewItem: null
	property var sdlShapeModel: null

	property Component textShapeComp: Component{TextShape{}}
	property Component imageShapeComp: Component{ImageShape2d{}}
	property Component rectangleShapeComp: Component{RectangleShape{}}
	property Component polygonShapeComp: Component{PolygonShape{}}
	property Component polyLineShapeComp: Component{PolyLineShape{}}
	property Component segmentShapeComp: Component{SegmentShape{}}
	property Component diskSegmentShapeComp: Component{DiskSegmentShape{}}
	property Component circleShapeComp: Component{CircleShape{}}
	property Component pointShapeComp: Component{PointShape{}}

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
	}

	onSdlShapeModelChanged: {
		if(!graphicsViewItem || !sdlShapeModel){
			return;
		}
		let activeLayer = graphicsViewItem.getActiveLayer()
		activeLayer.clear()
		createShapeList(activeLayer)
	}

	function createShapeList(layerArg){
		layerArg.clear()
		for(let i = 0; i < sdlShapeModel.count; i++){
			let shapeItem = sdlShapeModel.get(i).item
			createShape(shapeItem, layerArg);
		}
		sdlShapesCreated()
	}

	// originArg: optional offset of the shape (the summed origins of the ShapeGroup items the shape is in)
	function createShape(shapeItem, layerArg, originArg) {
		let sdlShapeType = shapeItem.__typename;
		if(sdlShapeType == "ShapeGroup"){
			createShapeGroup(shapeItem, layerArg, originArg)

			return true
		}

		for(let i = 0; i < factoryList.length; i++){
			let factory = factoryList[i]
			let factoryType = factory.typeName

			if(sdlShapeType == factoryType){
				let firstShapeIndex = layerArg.shapeModel.length
				factory.createQmlShape(shapeItem, layerArg)
				if(originArg !== undefined){
					translateShapes(layerArg, firstShapeIndex, originArg)
				}

				return true
			}
		}

		console.warn("GraphicsShapeFactoryManager: there is no factory for the shape type", sdlShapeType)

		return false
	}

	function createShapeGroup(groupItem, layerArg, originArg){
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
			createShape(shapes.get(i).item, layerArg, origin)
		}
	}

	// Moves the shapes of the layer from firstShapeIndex on by the offset, through their shape matrix
	function translateShapes(layerArg, firstShapeIndex, offset){
		if(offset.x == 0 && offset.y == 0){
			return
		}

		let translationMatrix = [
				[1, 0, offset.x],
				[0, 1, offset.y],
				[0, 0, 1]
			]

		for(let i = firstShapeIndex; i < layerArg.shapeModel.length; i++){
			let shape = layerArg.shapeModel[i]
			shape.shapeMatrix.matrix = LinearAlgebra.multiplyByMatrix3x3(translationMatrix, shape.shapeMatrix.matrix)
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
		let activeLayer = graphicsViewItem.getActiveLayer()
		activeLayer.clear()
		let inactiveLayer = graphicsViewItem.getInactiveLayer()
		inactiveLayer.clear()
		let backgroundLayer = graphicsViewItem.getBackgroundLayer()
		backgroundLayer.clear()
		let toolsLayer = graphicsViewItem.getToolsLayer()
		toolsLayer.clear()
	}


	//factories
	property Component textShapeSdlComp: Component{
		GraphicsShapeFactoryBase{
			typeName: "TextLabelShape"
			qmlShapeComp: factoryManager.textShapeComp

			function createQmlShape(shapeItemArg, layerArg) {
				let textObj = qmlShapeComp.createObject(factoryManager)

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
				layerArg.addShape(textObj)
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

			function createQmlShape(shapeItemArg, layerArg) {
				let imageObj = qmlShapeComp.createObject(factoryManager)

				let rectangle2d = shapeItemArg.m_rect
				let point1 = getPoint(rectangle2d.m_topLeft)
				let point2 = getPoint(rectangle2d.m_bottomRight)

				imageObj.points = [point1]
				imageObj.width = point2.x - point1.x
				imageObj.height = point2.y - point1.y
				imageObj.imageSource = "data:" + getMimeType(shapeItemArg.m_imageFormat) + ";base64," + shapeItemArg.m_imageData

				layerArg.addShape(imageObj)
			}
		}
	}
	property Component rectangleShapeSdlComp: Component{
		GraphicsShapeFactoryBase{
			typeName: "Rectangle2dShape"
			qmlShapeComp: factoryManager.rectangleShapeComp

			function createQmlShape(shapeItemArg, layerArg) {
				let recObj = qmlShapeComp.createObject(factoryManager)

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
				layerArg.addShape(recObj)
			}
		}
	}
	property Component polygonShapeSdlComp: Component{
		GraphicsShapeFactoryBase{
			typeName: "Polygon2dShape"
			qmlShapeComp: factoryManager.polygonShapeComp

			function createQmlShape(shapeItemArg, layerArg) {
				let polygon2d = shapeItemArg.m_polygon2d
				let pen = getPen(shapeItemArg)
				let brush = getBrush(shapeItemArg)

				// An open polygon is drawn as a polyline
				if(polygon2d.m_isClosed === false){
					let lineObj = factoryManager.polyLineShapeComp.createObject(factoryManager)

					lineObj.points = getPointList(polygon2d.m_points)
					lineObj.color = getColor(pen, lineObj.color)
					lineObj.penAlpha = getAlpha(pen, lineObj.penAlpha)
					lineObj.lineWidth = getPenWidth(pen, lineObj.lineWidth)
					layerArg.addShape(lineObj)

					return
				}

				let polyObj = qmlShapeComp.createObject(factoryManager)

				polyObj.points = getPointList(polygon2d.m_points)
				polyObj.color = getColor(brush, polyObj.color)
				polyObj.borderColor = getColor(pen, polyObj.borderColor)
				polyObj.penAlpha = getAlpha(pen, polyObj.penAlpha)
				polyObj.brashAlpha = getAlpha(brush, polyObj.brashAlpha)
				polyObj.lineWidth = getPenWidth(pen, polyObj.lineWidth)

				layerArg.addShape(polyObj)
			}
		}
	}
	property Component polyLineShapeSdlComp: Component{
		GraphicsShapeFactoryBase{
			typeName: "Polyline2dShape"
			qmlShapeComp: factoryManager.polyLineShapeComp

			function createQmlShape(shapeItemArg, layerArg) {
				let lineObj = qmlShapeComp.createObject(factoryManager)
				let pen = getPen(shapeItemArg)

				lineObj.points = getPointList(shapeItemArg.m_polyline2d.m_points)
				lineObj.color = getColor(pen, "black")
				lineObj.penAlpha = getAlpha(pen, 1)
				lineObj.lineWidth = getPenWidth(pen, 1)
				layerArg.addShape(lineObj)
			}
		}
	}
	property Component lineShapeSdlComp: Component{
		GraphicsShapeFactoryBase{
			typeName: "Line2dShape"
			qmlShapeComp: factoryManager.polyLineShapeComp

			function createQmlShape(shapeItemArg, layerArg) {
				let lineObj = qmlShapeComp.createObject(factoryManager)
				let line = shapeItemArg.m_line
				let pen = getPen(shapeItemArg)

				lineObj.points = [getPoint(line.m_point1), getPoint(line.m_point2)]
				lineObj.color = getColor(pen, "black")
				lineObj.penAlpha = getAlpha(pen, 1)
				lineObj.lineWidth = getPenWidth(pen, 1)
				layerArg.addShape(lineObj)
			}
		}
	}
	property Component annulusShapeSdlComp: Component{
		GraphicsShapeFactoryBase{
			typeName: "AnnulusShape"
			qmlShapeComp: factoryManager.diskSegmentShapeComp

			function createQmlShape(shapeItemArg, layerArg) {
				let annulusObj = qmlShapeComp.createObject(factoryManager)
				let annulus = shapeItemArg.m_annulus
				let pen = getPen(shapeItemArg)
				let brush = getBrush(shapeItemArg)

				annulusObj.center = getPoint(annulus.m_center)
				annulusObj.innerRadius = annulus.m_innerRadius
				annulusObj.outerRadius = annulus.m_outerRadius

				// Equal angles: the whole ring
				annulusObj.startAngle = 0
				annulusObj.endAngle = 0

				annulusObj.color = getColor(brush, annulusObj.color)
				annulusObj.borderColor = getColor(pen, annulusObj.borderColor)
				annulusObj.borderWidth = getPenWidth(pen, annulusObj.borderWidth)
				annulusObj.penAlpha = getAlpha(pen, annulusObj.penAlpha)
				annulusObj.brashAlpha = getAlpha(brush, annulusObj.brashAlpha)
				layerArg.addShape(annulusObj)
			}
		}
	}
	property Component annulusSegmentShapeSdlComp: Component{
		GraphicsShapeFactoryBase{
			typeName: "AnnulusSegmentShape"
			qmlShapeComp: factoryManager.diskSegmentShapeComp

			function createQmlShape(shapeItemArg, layerArg) {
				let segmentObj = qmlShapeComp.createObject(factoryManager)
				let segment = shapeItemArg.m_annulusSegment
				let pen = getPen(shapeItemArg)
				let brush = getBrush(shapeItemArg)

				segmentObj.center = getPoint(segment.m_center)
				segmentObj.innerRadius = segment.m_innerRadius
				segmentObj.outerRadius = segment.m_outerRadius

				// i2d::CAnnulusSegment covers the angles from beginAngle to endAngle (radians, increasing);
				// DiskSegmentShape covers the angles from endAngle to startAngle (degrees, increasing)
				segmentObj.startAngle = getDegrees(segment.m_endAngle)
				segmentObj.endAngle = getDegrees(segment.m_beginAngle)

				segmentObj.color = getColor(brush, segmentObj.color)
				segmentObj.borderColor = getColor(pen, segmentObj.borderColor)
				segmentObj.borderWidth = getPenWidth(pen, segmentObj.borderWidth)
				segmentObj.penAlpha = getAlpha(pen, segmentObj.penAlpha)
				segmentObj.brashAlpha = getAlpha(brush, segmentObj.brashAlpha)
				layerArg.addShape(segmentObj)
			}
		}
	}
	property Component circleShapeSdlComp: Component{
		GraphicsShapeFactoryBase{
			typeName: "CircleShape"
			qmlShapeComp: factoryManager.circleShapeComp

			function createQmlShape(shapeItemArg, layerArg) {
				let circleObj = qmlShapeComp.createObject(factoryManager)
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
				layerArg.addShape(circleObj)
			}
		}
	}
	property Component pointShapeSdlComp: Component{
		GraphicsShapeFactoryBase{
			typeName: "Point2dShape"
			qmlShapeComp: factoryManager.pointShapeComp

			function createQmlShape(shapeItemArg, layerArg) {
				let pointObj = qmlShapeComp.createObject(factoryManager)
				let pen = getPen(shapeItemArg)
				let brush = getBrush(shapeItemArg)

				pointObj.center = getPoint(shapeItemArg.m_point)
				pointObj.color = getColor(brush, getColor(pen, pointObj.color))
				pointObj.borderColor = getColor(pen, pointObj.borderColor)
				pointObj.penAlpha = getAlpha(pen, pointObj.penAlpha)
				pointObj.brashAlpha = getAlpha(brush, pointObj.brashAlpha)
				layerArg.addShape(pointObj)
			}
		}
	}
}
