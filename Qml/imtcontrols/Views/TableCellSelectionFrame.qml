import QtQuick 2.12
import Acf 1.0

/*!
	\qmltype TableCellSelectionFrame
	\inqmlmodule imtcontrols
	\brief Marks the picked cells of one row: a light fill, a frame around neighbouring cells and the cursor cell.
*/
Item {
	id: root

	property var selectionManager: null
	property int rowIndex: -1

	property int revision: root.selectionManager ? root.selectionManager.revision : 0
	property var segments: []
	property string segmentsText: ""

	Component.onCompleted: {
		root.updateSegments()
	}

	onRevisionChanged: {
		root.updateSegments()
	}

	onRowIndexChanged: {
		root.updateSegments()
	}

	// The rectangles are made anew only for a row whose cells changed: a drag changes the picked cells all the time
	function updateSegments(){
		let segments = root.selectionManager ? root.selectionManager.getRowSegments(root.rowIndex) : []
		let segmentsText = JSON.stringify(segments)
		if (segmentsText !== root.segmentsText){
			root.segmentsText = segmentsText
			root.segments = segments
		}
	}

	Repeater {
		model: root.segments

		delegate: Item {
			id: segment

			x: modelData.left
			width: modelData.width
			height: root.height

			// Over the cells, whose own background would hide it; light enough to keep the text readable
			Rectangle {
				anchors.fill: parent
				color: Style.focusRingColor
				opacity: 0.12
			}

			Rectangle {
				anchors.left: parent.left
				width: 1
				height: parent.height
				visible: modelData.hasLeftEdge
				color: Style.focusRingColor
			}

			Rectangle {
				anchors.right: parent.right
				width: 1
				height: parent.height
				visible: modelData.hasRightEdge
				color: Style.focusRingColor
			}

			Rectangle {
				anchors.top: parent.top
				width: parent.width
				height: 1
				visible: modelData.hasTopEdge
				color: Style.focusRingColor
			}

			Rectangle {
				anchors.bottom: parent.bottom
				width: parent.width
				height: 1
				visible: modelData.hasBottomEdge
				color: Style.focusRingColor
			}
		}
	}

	// The cell the keyboard works from; with Ctrl it leaves the picked cells
	Rectangle {
		x: root.selectionManager ? root.selectionManager.cursorLeft : 0
		width: root.selectionManager ? root.selectionManager.cursorWidth : 0
		height: root.height
		visible: root.selectionManager && root.rowIndex === root.selectionManager.cursorRow
		color: "transparent"
		border.width: 2
		border.color: Style.focusRingColor
	}
}
