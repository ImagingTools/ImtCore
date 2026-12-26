import QtQuick 2.15
import Acf 1.0
import imtcontrols 1.0

Item{
	id: chart

	property var bars: [] // [{ label: "29 Oct", segments: [{label:"Trial", value:10, color:"#4CAF50"}, ...]}]
	property color axisColor: Style.borderColor2
	property color gridColor: Style.borderColor
	property color textColor: Style.textColor
	property real barWidth: 28
	property bool showValues: false
	property bool showLegend: true
	property bool legendHorizontal: true
	property int ySteps: 1
	property string xLabel: "Date"
	property string yLabel: "Count"

	property var legendItems: []

	property var segmentsRects: []

	property bool legendClickable: false
	signal legendClicked(string id, string label, string color, int value)

	onBarsChanged:{
		buildLegend()
		canvas.requestPaint()
	}

	function buildLegend() {
		let map = {}   // label -> { color, totalValue }
	
		for (let bar of bars) {
			for (let seg of bar.segments || []) {
				if (!map[seg.label]) {
					map[seg.label] = {
						id: seg.id || "",
						color: seg.color || Style.neutralSubtleColor,
						total: 0
					}
				}
				map[seg.label].total += seg.value || 0
			}
		}
	
		let result = []
		for (let key in map) {
			result.push({
				id: map[key].id,
				label: key,
				total: map[key].total,
				color: map[key].color
			})
		}

		result.sort(function(a, b){ return b.total - a.total} )

		legendItems = result
	}
	

	Rectangle{
		id: tooltip
		width: tooltipText.width + 2*Style.marginS
		height: tooltipText.height + 2*Style.marginXS
		color:  Style.baseColor
		radius: Style.radiusS
		visible: false
		z: 99999
		border.width: Style.buttonBorderWidth
		border.color: Style.borderColor

		Text{
			id: tooltipText
			anchors.centerIn: parent
			color: Style.textColor
			font.family: Style.fontFamily
			font.pixelSize: Style.fontSizeM
		}
	}

	Canvas{
		id: canvas
		anchors.top: parent.top
		anchors.left: parent.left
		anchors.right: parent.right
		anchors.bottom: legend.top
		anchors.bottomMargin: Style.marginM
		antialiasing: true

		property string highlightedLegendId

		onPaint:{
			let ctx = getContext("2d")
			ctx.reset()

			chart.segmentsRects = []

			if (!chart.bars || chart.bars.length === 0)
				return

			let totalBars = chart.bars.length
			let availableWidth = chart.width
			let offsetBottom = 35
			let offsetLeft = 45
			let availableHeight = canvas.height - offsetBottom - 15
			let baseY = canvas.height - offsetBottom
			let contentWidth = availableWidth - offsetLeft - 10

			let globalMax = 0
			for (let b of chart.bars){
				let total = 0
				for (let s of b.segments)
					total += s.value
				globalMax = Math.max(globalMax, total)
			}
			if (globalMax <= 0)
				globalMax = 1

			let stepValue = chart.ySteps || 1
			let axisMax = Math.ceil(globalMax / stepValue) * stepValue
			let ySteps = axisMax / stepValue

			let spacingRatio = 0.4
			let barWidth = contentWidth / (totalBars * (1 + spacingRatio) + spacingRatio)
			let spacing = barWidth * spacingRatio
			let offsetX = offsetLeft + spacing

			ctx.strokeStyle = chart.axisColor
			ctx.lineWidth = 1
			ctx.beginPath()
			ctx.moveTo(offsetLeft, baseY)
			ctx.lineTo(offsetLeft, baseY - availableHeight)
			ctx.moveTo(offsetLeft, baseY)
			ctx.lineTo(availableWidth - 10, baseY)
			ctx.stroke()

			ctx.font =  Style.fontSizeXS + "px " + Style.fontFamily
			ctx.fillStyle = chart.textColor
			ctx.textAlign = "right"
			ctx.textBaseline = "middle"
			ctx.strokeStyle = chart.gridColor
			ctx.lineWidth = 0.5

			for (let value = 0; value <= axisMax; value += stepValue){
				let y = baseY - (value / axisMax) * availableHeight

				ctx.beginPath()
				ctx.moveTo(offsetLeft, y)
				ctx.lineTo(availableWidth - 10, y)
				ctx.stroke()

				ctx.fillText(value.toString(), offsetLeft - 6, y)
			}

			let maxLabelWidth = 0
			for (let i = 0; i < totalBars; i++){
				maxLabelWidth = Math.max(maxLabelWidth, ctx.measureText(chart.bars[i].label).width)
			}
			let labelStep = Math.max(1, Math.ceil((maxLabelWidth + 6) / (barWidth + spacing)))

			for (let i = 0; i < totalBars; i++){
				let bar = chart.bars[i]
				let x = offsetX + i * (barWidth + spacing)
				let y = baseY

				for (let seg of bar.segments){
					let segHeight = (seg.value / axisMax) * availableHeight
					y -= segHeight

					let isHighlighted = (seg.label === canvas.highlightedLegendId);
					if (isHighlighted){
						ctx.fillStyle = Functions.darkenColor(seg.color,1.4)
					} else{
						ctx.fillStyle = seg.color || Style.neutralSubtleColor
					}

					ctx.fillRect(x, y, barWidth, segHeight)

					chart.segmentsRects.push({
						seg: seg,
						x: x,
						y: y,
						w: barWidth,
						h: segHeight
					})

					if (chart.showValues && seg.value > 0){
						ctx.fillStyle = chart.textColor
						ctx.font = Style.fontSizeXS + "px " + Style.fontFamily
						ctx.textAlign = "center"
						ctx.textBaseline = "middle"
						ctx.fillText(seg.value, x + barWidth / 2, y + segHeight / 2)
					}
				}

				ctx.fillStyle = chart.textColor
				ctx.font = Style.fontSizeXS + "px " + Style.fontFamily
				ctx.textAlign = "center"
				ctx.textBaseline = "top"
				if (i % labelStep === 0){
					ctx.fillText(bar.label, x + barWidth / 2, baseY + 6)
				}
			}

			ctx.save()
			ctx.translate(10, baseY - availableHeight / 2)
			ctx.rotate(-Math.PI / 2)
			ctx.textAlign = "center"
			ctx.textBaseline = "middle"
			ctx.font = (Style.fontSizeXS + 2) + "px " + Style.fontFamily
			ctx.fillStyle = chart.textColor
			ctx.fillText(chart.yLabel, 0, -3)
			ctx.restore()

			ctx.font = (Style.fontSizeXS + 2) + "px " + Style.fontFamily
			ctx.textAlign = "center"
			ctx.textBaseline = "top"
			ctx.fillStyle = chart.textColor
			let xLabelMargin = 23
			ctx.fillText(chart.xLabel, offsetLeft + contentWidth / 2, baseY + xLabelMargin)
		}
	}

	Flow{
		id: legend
		width: parent.width
		spacing: Style.spacingL
		anchors.bottom: parent.bottom
		anchors.horizontalCenter: parent.horizontalCenter
		visible: chart.showLegend

		Repeater{
			model: chart.legendItems

			delegate: Row{
				spacing: Style.marginM
				Rectangle{
					width: Style.fontSizeXS
					height: Style.fontSizeXS
					radius: Style.radiusS
					color: modelData.color
					anchors.verticalCenter: parent.verticalCenter
				}

				Text{
					id: labelText
					textFormat: Text.PlainText
					text: modelData.label + " (" + modelData.total + ")"
					color: chart.legendClickable ? Style.linkColor:chart.textColor
					font.pixelSize: Style.fontSizeS
					anchors.verticalCenter: parent.verticalCenter

					ClickArea{
						id: legendMouse
						anchors.fill: labelText
						visible: chart.legendClickable
					
						onContainsMouseChanged:{
							if (legendMouse.containsMouse){
								canvas.highlightedLegendId = modelData.label
								canvas.requestPaint()
							}
							else if (!ma.containsMouse){
								canvas.highlightedLegendId = ""
								canvas.requestPaint()
							}
						}

						onClicked:{
							chart.legendClicked(modelData.id, modelData.label, modelData.color, modelData.value)
						}
					}
				}
			}
		}
	}

	MouseArea{
		id: ma
		anchors.fill: canvas
		hoverEnabled: true
		preventStealing: true

		onPositionChanged:{
			let mX = mouse.x
			let mY = mouse.y

			let hovered = null

			for (let r of chart.segmentsRects){
				if (mX >= r.x && mX <= r.x + r.w &&
					mY >= r.y && mY <= r.y + r.h){
					hovered = r.seg
					break
				}
			}

			canvas.highlightedLegendId = ""
			if (hovered !== null){
				canvas.highlightedLegendId = hovered.label
			}
			
			canvas.requestPaint()
			
			if (hovered){
				tooltipText.text = hovered.label + ": " + hovered.value
			
				let padding = 10
				let x = mouse.x + padding
				let y = mouse.y + padding
			
				if (x + tooltip.width > canvas.width)
					x = canvas.width - tooltip.width
			
				if (y + tooltip.height > canvas.height)
					y = canvas.height - tooltip.height

				tooltip.x = x
				tooltip.y = y
				tooltip.visible = true
			}
			else{
				tooltip.visible = false
			}
		}

		onExited:{
			tooltip.visible = false
			canvas.highlightedLegendId = ""
			canvas.requestPaint()
		}
	}

	onWidthChanged: canvas.requestPaint()
	onHeightChanged: canvas.requestPaint()
	// A canvas keeps its pixels, so a theme switch repaints it explicitly.
	onTextColorChanged: canvas.requestPaint()
	onAxisColorChanged: canvas.requestPaint()
	onGridColorChanged: canvas.requestPaint()
}
