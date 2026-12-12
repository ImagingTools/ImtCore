import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0

import imtcontrols 1.0


QtObject {
	property var shapeItem: null
	property string typeName: ""

	property Component qmlShapeComp: null;

	function createQmlShape(shapeItemArg, layerArg) {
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

	// The opacity (0..1) of a Pen or a Brush: alpha 0..255, 0 for NO_PEN and NO_BRUSH, defaultAlpha if it has none
	function getAlpha(paintItem, defaultAlpha){
		if(!paintItem){
			return defaultAlpha
		}

		if(paintItem.m_style === "NO_PEN" || paintItem.m_style === "NO_BRUSH"){
			return 0
		}

		if(paintItem.m_alpha === undefined || paintItem.m_alpha === null){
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

	// An angle of i2d (radians) as an angle of the QML shapes (degrees, 0..360)
	function getDegrees(radians){
		let degrees = (radians * 180 / Math.PI) % 360
		if(degrees < 0){
			degrees += 360
		}

		return degrees
	}
}
