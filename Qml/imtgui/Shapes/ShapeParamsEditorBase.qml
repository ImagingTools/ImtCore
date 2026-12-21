import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcontrols 1.0

// Base of the shape parameter editors (iqt2d::TShapeParamsGuiCompBase): edits the SDL item of a shape (imt2d
// GraphicsShape) in place. The canvas (GraphicsView) and the editor change the same SDL object, so both show every
// change of the other without further code. The values of the model are logical coordinates of the calibration of the
// shape, as in ACF; only the display factor of its unit (UnitInfo.displayMultiplicationFactor) is applied for display.
Item {
	id: shapeParamsEditorBase

	width: Style.sizeHintM
	height: loader.item ? loader.item.height : 0

	// The SDL item of the shape (e.g. CircleShape)
	property var shapeModel: null
	property bool readOnly: false
	property string name

	// The calibration of the shape (GraphicsCalibration2d): set directly, or found by ShapeAttributes.calibrationId through
	// calibrationProvider (anything with getCalibration(id), e.g. GraphicsShapeFactoryManager)
	property var calibration: null
	property var calibrationProvider: null
	property var shapeCalibration: null
	// The unit if the calibration names none (DefaultUnitInfo of iqt2d)
	property string defaultUnitName: ""
	readonly property string unitName: shapeCalibration && shapeCalibration.argumentUnitName ? shapeCalibration.argumentUnitName : defaultUnitName
	readonly property real unitFactor: shapeCalibration && shapeCalibration.argumentUnitFactor ? shapeCalibration.argumentUnitFactor : 1

	// Decimal places of the inputs; a value is written only if it differs from the model in these places
	property int decimals: 4

	// Increased on every change of the model (or of its unit): the inputs show the model again
	property int modelRevision: 0

	property alias sourceComp: loader.sourceComponent
	property alias sourceItem: loader.item

	// The editor has written into the model
	signal shapeModelEdited()

	onShapeModelChanged: {
		updateCalibration()
		modelRevision++
	}

	onCalibrationChanged: {
		updateCalibration()
	}

	onCalibrationProviderChanged: {
		updateCalibration()
	}

	onUnitFactorChanged: {
		modelRevision++
	}

	Connections {
		target: shapeParamsEditorBase.shapeModel
		ignoreUnknownSignals: true
		function onModelChanged(changeSet){
			shapeParamsEditorBase.updateCalibration()
			shapeParamsEditorBase.modelRevision++
		}
	}

	function updateCalibration(){
		let calibrationArg = calibration
		if(!calibrationArg && calibrationProvider && calibrationProvider.getCalibration){
			let calibrationId = getCalibrationId()
			calibrationArg = calibrationId !== "" ? calibrationProvider.getCalibration(calibrationId) : null
		}

		if(shapeCalibration !== calibrationArg){
			shapeCalibration = calibrationArg
		}
	}

	// ShapeAttributes.calibrationId of the shape, "" if it names none
	function getCalibrationId(){
		let attributes = shapeModel ? shapeModel.m_attributes : null
		if(attributes && attributes.m_calibrationId){
			return attributes.m_calibrationId
		}

		return ""
	}

	// " [unit]" behind the label of a value; valueKind: "length" (coordinate or length), "angle" (degrees) or "value"
	function getUnitSuffix(valueKind){
		if(valueKind === "angle"){
			return " [°]"
		}

		if(valueKind === "length" && unitName !== ""){
			return " [" + unitName + "]"
		}

		return ""
	}

	// Model value -> displayed value: lengths times the display factor of the unit, angles (radians) in degrees
	function getDisplayValue(modelValue, valueKind){
		let value = Number(modelValue)
		if(isNaN(value)){
			value = 0
		}

		if(valueKind === "angle"){
			return value * 180 / Math.PI
		}

		if(valueKind === "length" || valueKind === undefined){
			return value * unitFactor
		}

		return value
	}

	// Displayed value -> model value
	function getModelValue(displayValue, valueKind){
		if(valueKind === "angle"){
			return displayValue * Math.PI / 180
		}

		if((valueKind === "length" || valueKind === undefined) && unitFactor !== 0){
			return displayValue / unitFactor
		}

		return displayValue
	}

	function roundValue(value){
		let factor = Math.pow(10, decimals)

		return Math.round(value * factor) / factor
	}

	// The text of a displayed value (rounded to the decimal places, decimal point of the locale)
	function formatValue(displayValue){
		return String(roundValue(displayValue)).replace(".", Qt.locale().decimalPoint)
	}

	// Whether the displayed value differs from the model value in the shown decimal places
	// (as iqt2d::CAnnulusSegmentParamsGuiComp compares the angles)
	function isValueChanged(sdlObject, key, displayValue, valueKind){
		let currentValue = getDisplayValue(sdlObject[key], valueKind)

		return Math.abs(roundValue(currentValue) - displayValue) > Math.pow(0.1, decimals + 1)
	}

	// Writes the displayed value into the model; a value that did not change is not written (no change notification)
	function setModelValue(sdlObject, key, displayValue, valueKind){
		if(readOnly || !sdlObject || !isValueChanged(sdlObject, key, displayValue, valueKind)){
			return false
		}

		sdlObject[key] = getModelValue(displayValue, valueKind)
		shapeModelEdited()

		return true
	}

	// Several changes of the model as one change (one notification of the shape)
	function beginModelChanges(){
		if(shapeModel && shapeModel.beginChanges){
			shapeModel.beginChanges()
		}
	}

	function endModelChanges(){
		if(shapeModel && shapeModel.endChanges){
			shapeModel.endChanges()
		}

		shapeModelEdited()
	}

	Loader {
		id: loader

		width: shapeParamsEditorBase.width
	}
}
