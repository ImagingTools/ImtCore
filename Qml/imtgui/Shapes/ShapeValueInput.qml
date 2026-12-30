import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcontrols 1.0

// One value of a shape (a spin box of iqt2d): shows sdlObject[key] in the display units of the editor and writes the
// edited value back into the model
DoubleInputElementView {
	id: shapeValueInput

	// The ShapeParamsEditorBase the input belongs to
	property var editor: null
	property var sdlObject: null
	property string key: ""
	// "length": logical coordinate or length (display factor of the unit), "angle": radians shown in degrees,
	// "value": shown as it is
	property string valueKind: "length"
	property string label: ""
	// false: the owner writes the value itself (e.g. several values as a whole)
	property bool writesModel: true

	width: editor ? editor.width : 0
	name: label + (editor ? editor.getUnitSuffix(valueKind) : "")
	readOnly: editor ? editor.readOnly : true
	decimalPlaces: editor ? editor.decimals : 4

	// Shows the value of the model
	function refresh(){
		if(!editor || !sdlObject || key === "" || sdlObject[key] === undefined){
			return
		}

		let displayValue = editor.roundValue(editor.getDisplayValue(sdlObject[key], valueKind))
		value = displayValue
		text = editor.formatValue(displayValue)
	}

	onEditingFinished: {
		if(!editor || !sdlObject || readOnly){
			return
		}

		if(!acceptableInput){
			refresh()

			return
		}

		if(writesModel){
			editor.setModelValue(sdlObject, key, value, valueKind)
		}
	}

	onSdlObjectChanged: {
		refresh()
	}

	onKeyChanged: {
		refresh()
	}

	Connections {
		target: shapeValueInput.editor
		ignoreUnknownSignals: true
		function onModelRevisionChanged(){
			shapeValueInput.refresh()
		}
	}

	Component.onCompleted: {
		refresh()
	}
}
