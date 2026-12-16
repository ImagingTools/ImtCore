import QtQuick 2.12
import Acf 1.0

import imtcontrols 1.0


// Overview of the whole content of a GraphicsView with the visible part as a draggable frame, as iview::CPopupNavigator:
// the frame corresponds to the visible area, dragging it or clicking beside it moves the view.
// The overview image comes from the imageShape (TiledImageShape2d.getOverviewImage(): the coarsest pyramid level)
// or from source.
Rectangle {
	id: navigator

	// The GraphicsView
	property Item viewItem: null

	// A shape with getImageRect() and, optional, getOverviewImage(), e.g. TiledImageShape2d
	property var imageShape: null

	// Area of the content in view coordinates; used if there is no imageShape
	property rect contentRect: Qt.rect(0, 0, 0, 0)

	// The overview image; set by refresh() from the imageShape
	property string source: ""

	// Size of the longer edge of the navigator
	property real maxSize: 160

	property string sliderColor: "red"
	property real sliderOpacity: 0.2

	// Pixels of the navigator per view unit
	property real navigatorScale: 0

	// The visible area in navigator coordinates
	property rect sliderRect: Qt.rect(0, 0, 0, 0)

	width: navigatorScale > 0 ? getContentRect().width * navigatorScale : maxSize
	height: navigatorScale > 0 ? getContentRect().height * navigatorScale : maxSize

	clip: true
	color: Style.baseColor
	border.color: Style.borderColor2
	border.width: 1

	function getContentRect(){
		if(imageShape && imageShape.getImageRect){
			return imageShape.getImageRect()
		}

		return contentRect
	}

	// Updates the overview image and the frame of the visible area
	function refresh(){
		let content = getContentRect()
		if(!(content.width > 0) || !(content.height > 0)){
			navigatorScale = 0
			sliderRect = Qt.rect(0, 0, 0, 0)

			return
		}

		navigatorScale = maxSize / Math.max(content.width, content.height)

		if(imageShape && imageShape.getOverviewImage){
			let image = imageShape.getOverviewImage()
			if(image !== ""){
				source = image
			}
		}

		if(viewItem && viewItem.getVisibleViewRect){
			let visible = viewItem.getVisibleViewRect()
			sliderRect = Qt.rect((visible.x - content.x) * navigatorScale, (visible.y - content.y) * navigatorScale,
								 visible.width * navigatorScale, visible.height * navigatorScale)
		}
	}

	// Navigator position -> view position
	function getViewPosition(navigatorPosition){
		let content = getContentRect()

		return Qt.point(content.x + navigatorPosition.x / navigatorScale, content.y + navigatorPosition.y / navigatorScale)
	}

	// Centers the view at the navigator position
	function moveTo(navigatorPosition){
		if(!viewItem || !(navigatorScale > 0)){
			return
		}

		viewItem.centerOn(getViewPosition(navigatorPosition))
		refresh()
	}

	onImageShapeChanged: {
		source = ""
		refresh()
	}

	onContentRectChanged: {
		refresh()
	}

	onMaxSizeChanged: {
		refresh()
	}

	property Connections viewConnections: Connections {
		target: navigator.viewItem
		ignoreUnknownSignals: true
		function onPainted(){
			navigator.refresh()
		}
	}

	Image {
		anchors.fill: parent
		anchors.margins: navigator.border.width
		source: navigator.source
		fillMode: Image.Stretch
		asynchronous: true
	}

	Rectangle {
		id: slider

		x: navigator.sliderRect.x
		y: navigator.sliderRect.y
		width: navigator.sliderRect.width
		height: navigator.sliderRect.height
		color: "transparent"
		border.color: navigator.sliderColor
		border.width: 1

		Rectangle {
			anchors.fill: parent
			color: navigator.sliderColor
			opacity: navigator.sliderOpacity
		}
	}

	MouseArea {
		anchors.fill: parent

		onPressed: {
			navigator.moveTo(Qt.point(mouse.x, mouse.y))
		}

		onPositionChanged: {
			if(pressed){
				navigator.moveTo(Qt.point(mouse.x, mouse.y))
			}
		}
	}
}
