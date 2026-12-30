import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcontrols 1.0

// The editor of a shape: chooses the parameter editor by the SDL type of the item (__typename), as
// ComposedParamsGui.getEditorComp does for parameters. editorComps adds editors for further types or replaces built-in
// ones (type name -> Component of a ShapeParamsEditorBase).
Item {
	id: shapeParamsEditor

	width: Style.sizeHintM
	height: loader.item ? loader.item.height : 0

	property var shapeModel: null
	property bool readOnly: false
	property var calibration: null
	property var calibrationProvider: null
	property string defaultUnitName: ""
	property int decimals: 4
	property var editorComps: ({})

	readonly property string shapeTypeName: shapeModel && shapeModel.__typename ? shapeModel.__typename : ""
	property alias editorItem: loader.item

	signal shapeModelEdited()

	function getEditorComp(typeName){
		if(typeName === ""){
			return null
		}

		if(editorComps && editorComps[typeName] !== undefined){
			return editorComps[typeName]
		}

		switch(typeName){
		case "Point2dShape":
		case "StarShape":
			return position2dEditorComp
		case "Line2dShape":
			return line2dEditorComp
		case "Rectangle2dShape":
			return rectangle2dEditorComp
		case "CircleShape":
		case "OrientedCircleShape":
			return circleEditorComp
		case "AnnulusShape":
			return annulusEditorComp
		case "AnnulusSegmentShape":
			return annulusSegmentEditorComp
		case "Polygon2dShape":
			return polygonEditorComp
		case "Polyline2dShape":
		case "Spline2dShape":
			return polylineEditorComp
		case "TubePolyline2dShape":
			return tubePolylineEditorComp
		case "Parallelogram2dShape":
			return parallelogramEditorComp
		case "AffineTransformation2dShape":
			return affineTransformationEditorComp
		}

		console.warn("ShapeParamsEditor: there is no editor for the shape type", typeName)

		return null
	}

	Component { id: position2dEditorComp; Position2dParamsEditor {} }
	Component { id: line2dEditorComp; Line2dParamsEditor {} }
	Component { id: rectangle2dEditorComp; Rectangle2dParamsEditor {} }
	Component { id: circleEditorComp; CircleParamsEditor {} }
	Component { id: annulusEditorComp; AnnulusParamsEditor {} }
	Component { id: annulusSegmentEditorComp; AnnulusSegmentParamsEditor {} }
	Component { id: polygonEditorComp; PolygonParamsEditor {} }
	Component { id: polylineEditorComp; PolylineParamsEditor {} }
	Component { id: tubePolylineEditorComp; TubePolylineParamsEditor {} }
	Component { id: parallelogramEditorComp; ParallelogramParamsEditor {} }
	Component { id: affineTransformationEditorComp; AffineTransformationParamsEditor {} }

	Connections {
		target: loader.item
		ignoreUnknownSignals: true
		function onShapeModelEdited(){
			shapeParamsEditor.shapeModelEdited()
		}
	}

	Loader {
		id: loader

		width: shapeParamsEditor.width
		sourceComponent: shapeParamsEditor.getEditorComp(shapeParamsEditor.shapeTypeName)

		onLoaded: {
			item.readOnly = Qt.binding(function(){ return shapeParamsEditor.readOnly })
			item.calibration = Qt.binding(function(){ return shapeParamsEditor.calibration })
			item.calibrationProvider = Qt.binding(function(){ return shapeParamsEditor.calibrationProvider })
			item.defaultUnitName = Qt.binding(function(){ return shapeParamsEditor.defaultUnitName })
			item.decimals = Qt.binding(function(){ return shapeParamsEditor.decimals })
			item.shapeModel = Qt.binding(function(){ return shapeParamsEditor.shapeModel })
		}
	}
}
