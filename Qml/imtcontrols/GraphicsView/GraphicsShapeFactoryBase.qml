import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0

import imtcontrols 1.0


QtObject {
	id: factoryBase

	property var shapeItem: null
	property string typeName: ""

	property Component qmlShapeComp: null;

	// The layer of the view for the shapes of this factory if the SDL item names none (ShapeAttributes.layer);
	// empty: the layer given to the manager
	property string layerId: ""

	// Creates the QML shape for the SDL item, binds it to the item and adds it to the layer.
	// The shape keeps the item in shapeModel: changes of the item are shown (updateQmlShape),
	// changes made on the canvas are written back into the item (updateShapeModel).
	function createQmlShape(shapeItemArg, layerArg) {
		let shapeObj = createShapeObject(shapeItemArg)
		if(shapeObj && layerArg){
			layerArg.addShape(shapeObj)
		}

		return shapeObj
	}

	// Creates the QML shape for the SDL item and binds it, without adding it to a layer
	function createShapeObject(shapeItemArg){
		let shapeComp = getShapeComp(shapeItemArg)
		if(!shapeComp){
			return null
		}

		let shapeObj = shapeComp.createObject(factoryBase)
		shapeObj.shapeFactory = factoryBase
		shapeObj.shapeModel = shapeItemArg
		updateQmlShape(shapeObj, shapeItemArg)
		updateShapeAttributes(shapeObj, shapeItemArg)

		return shapeObj
	}

	// The component of the QML shape for the SDL item
	function getShapeComp(shapeItemArg){
		return qmlShapeComp
	}

	// Model -> shape: sets the geometry and the painter of the SDL item to the QML shape
	function updateQmlShape(shapeObj, shapeItemArg){
	}

	// The editing flags of ShapeAttributes (iview::CInteractiveShapeBase, CRectControlledShapeBase ...) for the shape;
	// a flag that is missing in the item keeps the default of iview
	function updateShapeAttributes(shapeObj, shapeItemArg){
		let attributes = shapeItemArg ? shapeItemArg.m_attributes : null
		let flagNames = ["isEditablePosition", "isEditableRotation", "isEditableWidth", "isEditableHeight",
					"isEditableAngle", "isProportionalScaled"]
		for(let i = 0; i < flagNames.length; i++){
			let flagName = flagNames[i]
			if(shapeObj[flagName] === undefined){
				continue // the shape has no such flag
			}

			if(shapeObj.defaultAttributeFlags === undefined){
				shapeObj.defaultAttributeFlags = {}
			}

			// The first value of the shape is its default (the default of iview)
			if(shapeObj.defaultAttributeFlags[flagName] === undefined){
				shapeObj.defaultAttributeFlags[flagName] = shapeObj[flagName]
			}

			let value = getAttributeFlag(attributes, flagName)
			shapeObj[flagName] = value !== null ? value : shapeObj.defaultAttributeFlags[flagName]
		}
	}

	// The flag of ShapeAttributes, null if it is missing (a missing Bool is false in a QML SDL object)
	function getAttributeFlag(attributes, flagName){
		if(!attributes){
			return null
		}

		let key = "m_" + flagName
		if(attributes._internal && attributes._internal.containsInRemoved && attributes._internal.containsInRemoved(key)){
			return null
		}

		let value = attributes[key]
		if(value === undefined || value === null){
			return null
		}

		return value ? true : false
	}

	// Shape -> model: writes the geometry of the QML shape into the SDL item.
	// Values that did not change are assigned unchanged and therefore do not report a change.
	function updateShapeModel(shapeObj, shapeItemArg){
	}

	// Helpers for the SDL types of imt2d (Geometry.sdl, PaintPrimitives.sdl, PaintSystem.sdl)

	function getPoint(sdlPoint){
		if(!sdlPoint){
			return Qt.point(0, 0)
		}

		return Qt.point(sdlPoint.m_x, sdlPoint.m_y)
	}

	function getPointList(sdlPointModel){
		let pointList = []
		if(!sdlPointModel){
			return pointList
		}

		for(let i = 0; i < sdlPointModel.count; i++){
			pointList.push(getPoint(sdlPointModel.get(i).item))
		}

		return pointList
	}

	// The stroke (Pen) of the painter of a shape, or null
	function getPen(shapeItemArg){
		if(!shapeItemArg.m_painter){
			return null
		}

		return shapeItemArg.m_painter.m_stroke
	}

	// The fill (Brush) of the painter of a shape, or null
	function getBrush(shapeItemArg){
		if(!shapeItemArg.m_painter){
			return null
		}

		return shapeItemArg.m_painter.m_fill
	}

	// The color of a Pen or a Brush, defaultColor if it has none
	function getColor(paintItem, defaultColor){
		if(!paintItem || !paintItem.m_color || !paintItem.m_color.m_color){
			return defaultColor
		}

		return paintItem.m_color.m_color
	}

	// Whether the optional field of the SDL object is set: a field that was not set keeps the default value
	// of its QML type (e.g. 0) and is listed as removed
	function hasValue(sdlObject, propertyName){
		if(sdlObject[propertyName] === undefined || sdlObject[propertyName] === null){
			return false
		}

		if(sdlObject._internal && sdlObject._internal.containsInRemoved(propertyName)){
			return false
		}

		return true
	}

	// The opacity (0..1) of a Pen or a Brush: alpha 0..255, 0 for NO_PEN and NO_BRUSH, defaultAlpha if it has none
	function getAlpha(paintItem, defaultAlpha){
		if(!paintItem){
			return defaultAlpha
		}

		if(paintItem.m_style === "NO_PEN" || paintItem.m_style === "NO_BRUSH"){
			return 0
		}

		if(!hasValue(paintItem, "m_alpha")){
			return 1
		}

		return paintItem.m_alpha / 255
	}

	// The width of a Pen: widthF, else width, else defaultWidth
	function getPenWidth(pen, defaultWidth){
		if(!pen){
			return defaultWidth
		}

		if(pen.m_widthF !== undefined && pen.m_widthF !== null && pen.m_widthF > 0){
			return pen.m_widthF
		}

		if(pen.m_width !== undefined && pen.m_width !== null && pen.m_width > 0){
			return pen.m_width
		}

		return defaultWidth
	}

	// Writes the point into the SDL point (Geometry.sdl Point2d)
	function setPoint(sdlPoint, point){
		if(!sdlPoint){
			return
		}

		sdlPoint.m_x = point.x
		sdlPoint.m_y = point.y
	}

	// Writes the point list into the SDL point array: the existing elements are changed,
	// missing elements are added (created through the owner of the array), surplus elements removed
	function setPointList(sdlOwner, sdlPointModel, pointList){
		if(!sdlPointModel){
			return
		}

		let count = Math.min(sdlPointModel.count, pointList.length)
		for(let i = 0; i < count; i++){
			setPoint(sdlPointModel.get(i).item, pointList[i])
		}

		while(sdlPointModel.count > pointList.length){
			sdlPointModel.removeElement(sdlPointModel.count - 1)
		}

		for(let i = sdlPointModel.count; i < pointList.length; i++){
			let sdlPoint = sdlOwner.createPointsArrayElement()
			sdlPoint.m_x = pointList[i].x
			sdlPoint.m_y = pointList[i].y
			sdlPointModel.appendElement(sdlPoint)
		}
	}

	// An angle of the QML shapes (degrees) as an angle of i2d (radians)
	function getRadians(degrees){
		return degrees * Math.PI / 180
	}

	// An angle of i2d (radians) as an angle of the QML shapes (degrees, 0..360)
	function getDegrees(radians){
		let degrees = (radians * 180 / Math.PI) % 360
		if(degrees < 0){
			degrees += 360
		}

		return degrees
	}
}
