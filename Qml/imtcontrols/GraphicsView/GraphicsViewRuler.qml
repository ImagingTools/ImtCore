import QtQuick 2.12
import Acf 1.0

import imtcontrols 1.0


// A ruler at the top or left edge of GraphicsView, the model as iview::IRuler:
// marks on several levels (level 0 is the most important), each mark a pair of the relative position on the ruler in
// the range [0, 1] and its value. The calibration shape of the view fills the marks while drawing
// (CalibrationGridShape.updateRulers, as icalibgui::CAffiniteCalibrationShape::Draw).
Canvas {
	id: ruler

	// Qt.Horizontal: the ruler above the view, Qt.Vertical: the ruler left of the view
	property int orientation: Qt.Horizontal

	// Length of the view part of the ruler in pixels; the marks are relative to it
	property real rulerLength: orientation === Qt.Horizontal ? width : height

	// Offset of the view on the ruler, e.g. the thickness of the other ruler
	property real rulerOffset: 0

	// Shown value = mark value * displayFactor (imath::IUnitInfo::GetDisplayMultiplicationFactor)
	property real displayFactor: 1
	property string unitName: ""

	// Relative position of the mouse on the ruler or -1
	property real cursorPosition: -1

	property string backgroundColor: Style.baseColor
	property string lineColor: Style.textColor
	property string textColor: Style.textColor
	property string cursorColor: "red"
	property int fontPixelSize: 9

	// Length of the ticks of each level relative to the thickness
	property var tickLengths: [0.7, 0.45, 0.25]

	property int levelsCount: 0
	property var marks: [] // marks[level] = [[position, value], ...]

	signal rulerChanged()

	onRulerChanged: {
		requestPaint()
	}

	onCursorPositionChanged: {
		requestPaint()
	}

	onRulerLengthChanged: {
		requestPaint()
	}

	// iview::IRuler

	function reset(){
		levelsCount = 0
		marks = []
		rulerChanged()
	}

	function clear(){
		let newMarks = []
		for(let i = 0; i < levelsCount; i++){
			newMarks.push([])
		}
		marks = newMarks
	}

	function getLevelsCount(){
		return levelsCount
	}

	function setLevelsCount(count){
		levelsCount = count
		clear()
	}

	// The pixel range of the ruler in the coordinates of the view (relative position 0 to 1)
	function getScreenLine(){
		if(orientation === Qt.Horizontal){
			return {"point1": Qt.point(0, 0), "point2": Qt.point(rulerLength, 0)}
		}

		return {"point1": Qt.point(0, 0), "point2": Qt.point(0, rulerLength)}
	}

	function getMarksCount(levelIndex){
		return levelIndex >= 0 && levelIndex < marks.length ? marks[levelIndex].length : 0
	}

	function getMark(markIndex, levelIndex){
		return marks[levelIndex][markIndex]
	}

	function insertMark(levelIndex, mark){
		if(levelIndex >= 0 && levelIndex < marks.length){
			marks[levelIndex].push(mark)
		}
	}

	// The text of a value: as few digits as the distance of the marks on level 0 needs
	function getValueText(value){
		let shown = value * displayFactor
		let decimals = getDecimals()
		let text = shown.toFixed(decimals)
		if(Number(text) === 0){
			text = (0).toFixed(decimals) // no "-0"
		}

		return text
	}

	function getDecimals(){
		let step = 0
		for(let level = 0; level < marks.length && step === 0; level++){
			let levelMarks = marks[level]
			for(let i = 1; i < levelMarks.length; i++){
				let distance = Math.abs(levelMarks[i][1] - levelMarks[i - 1][1]) * Math.abs(displayFactor)
				if(distance > 0 && (step === 0 || distance < step)){
					step = distance
				}
			}
		}

		if(!(step > 0) || step >= 1){
			return 0
		}

		return Math.min(6, Math.ceil(-Math.log(step) / Math.LN10 - 1e-9))
	}

	onPaint: {
		let ctx = getContext('2d')
		ctx.reset()

		let isHorizontal = orientation === Qt.Horizontal
		let thickness = isHorizontal ? height : width

		ctx.fillStyle = backgroundColor
		ctx.fillRect(0, 0, width, height)

		ctx.strokeStyle = lineColor
		ctx.lineWidth = 1
		ctx.beginPath()
		if(isHorizontal){
			ctx.moveTo(0, height - 0.5)
			ctx.lineTo(width, height - 0.5)
		}
		else{
			ctx.moveTo(width - 0.5, 0)
			ctx.lineTo(width - 0.5, height)
		}
		ctx.stroke()

		ctx.beginPath()
		for(let level = 0; level < marks.length; level++){
			let tickLength = thickness * (level < tickLengths.length ? tickLengths[level] : tickLengths[tickLengths.length - 1])
			let levelMarks = marks[level]
			for(let i = 0; i < levelMarks.length; i++){
				let position = Math.round(rulerOffset + levelMarks[i][0] * rulerLength) + 0.5
				if(isHorizontal){
					ctx.moveTo(position, height)
					ctx.lineTo(position, height - tickLength)
				}
				else{
					ctx.moveTo(width, position)
					ctx.lineTo(width - tickLength, position)
				}
			}
		}
		ctx.stroke()

		// Values of the marks on level 0
		if(marks.length > 0){
			ctx.fillStyle = textColor
			ctx.font = fontPixelSize + "px sans-serif"
			ctx.textBaseline = "top"
			let levelMarks = marks[0]
			for(let i = 0; i < levelMarks.length; i++){
				let position = rulerOffset + levelMarks[i][0] * rulerLength
				let text = getValueText(levelMarks[i][1])
				if(isHorizontal){
					ctx.fillText(text, position + 2, 1)
				}
				else{
					ctx.save()
					ctx.translate(1, position - 2)
					ctx.rotate(-Math.PI / 2)
					ctx.fillText(text, 0, 0)
					ctx.restore()
				}
			}
		}

		if(cursorPosition >= 0 && cursorPosition <= 1){
			let position = Math.round(rulerOffset + cursorPosition * rulerLength) + 0.5
			ctx.strokeStyle = cursorColor
			ctx.beginPath()
			if(isHorizontal){
				ctx.moveTo(position, 0)
				ctx.lineTo(position, height)
			}
			else{
				ctx.moveTo(0, position)
				ctx.lineTo(width, position)
			}
			ctx.stroke()
		}
	}
}
