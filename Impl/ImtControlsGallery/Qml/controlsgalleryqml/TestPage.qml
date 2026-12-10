import QtQuick 2.12

import Acf 1.0
import imtcontrols 1.0
import imttaggui 1.0


Rectangle {
	id: testPage

	anchors.fill: parent
	clip: true
	color: Style.baseColor

	property var sampleTags: [
		{"id": "1", "name": "bug", "color": "d73a4a", "isSystem": true},
		{"id": "2", "name": "documentation", "color": "0075ca", "isSystem": true},
		{"id": "3", "name": "enhancement", "color": "a2eeef", "isSystem": true},
		{"id": "4", "name": "my tag", "color": "7057ff", "isSystem": false}
	]

	property var removableTags: testPage.sampleTags

	function removeTag(tagId){
		let tags = []
		for (let i = 0; i < testPage.removableTags.length; i++){
			if (testPage.removableTags[i].id !== tagId){
				tags.push(testPage.removableTags[i])
			}
		}

		testPage.removableTags = tags
	}

	function resetTags(){
		testPage.removableTags = testPage.sampleTags
	}

	Column {
		id: content

		anchors.top: parent.top
		anchors.topMargin: Style.marginXL
		anchors.left: parent.left
		anchors.leftMargin: Style.marginXL
		width: Math.min(parent.width - 2 * Style.marginXL, 700)
		spacing: Style.marginXL

		Text {
			id: chipsTitle

			width: parent.width
			font.pixelSize: Style.fontSizeL
			color: Style.textColor
			text: qsTr("Tag chips")
		}

		TagChipRow {
			id: chipsRow

			width: parent.width
			tags: testPage.sampleTags
		}

		Text {
			id: removableTitle

			width: parent.width
			font.pixelSize: Style.fontSizeL
			color: Style.textColor
			text: qsTr("Removable tag chips")
		}

		TagChipRow {
			id: removableRow

			width: parent.width
			tags: testPage.removableTags
			removable: true

			onTagRemoveRequested: {
				testPage.removeTag(tagId)
			}
		}

		Button {
			id: resetButton

			width: Style.buttonWidthXL
			height: Style.controlHeightM
			text: qsTr("Restore")

			onClicked: {
				testPage.resetTags()
			}
		}
	}
}
