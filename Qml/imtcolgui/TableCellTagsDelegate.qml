import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtcontrols 1.0

/*!
	\qmltype TableCellTagsDelegate
	\inqmlmodule imtcolgui
	\brief Text cell that shows the tags of its row as chips after the text, like GitHub
	shows labels right after an issue title.

	Reads the \c tags list ({ id, name, color, isSystem }) that a collection controller with a
	\c TagInfoProvider adds to every list item. A row without tags looks exactly like
	TableCellTextDelegate. CollectionView puts it into its first column.
*/
TableCellDelegateBase {
	id: tagsCell

	clip: true

	//! Emitted when the cross of a chip is clicked.
	signal tagRemoveRequested(string entityId, string tagId)

	property var cellTags: []

	//! Circle size; the text keeps at least a half of the cell. Circles that do not fit are not shown, a pill with dots and the number stands for them.
	readonly property real chipSize: sizeProbe.height
	readonly property real chipsGap: tagsCellText.implicitWidth > 0 ? Style.spacingS : 0
	readonly property real minTextWidth: Math.min(tagsCellText.implicitWidth, tagsCell.textSpace / 2)
	// Three dots and the number; measured with the largest possible number so the pill does not change the fit.
	readonly property real morePillWidth: Math.max(tagsCell.chipSize * 2, 3 * 4 + 3 * Style.spacingXS + moreCountProbe.width + Style.spacingS * 2)
	readonly property real chipsSpace: tagsCell.textSpace - tagsCell.minTextWidth - tagsCell.chipsGap
	readonly property int allFitCount: tagsCell.chipSize > 0 ? Math.max(0, Math.floor((tagsCell.chipsSpace + Style.spacingXS) / (tagsCell.chipSize + Style.spacingXS))) : 0
	readonly property int partFitCount: tagsCell.chipSize > 0 ? Math.max(0, Math.floor((tagsCell.chipsSpace - tagsCell.morePillWidth) / (tagsCell.chipSize + Style.spacingXS))) : 0
	readonly property int fitCount: tagsCell.allFitCount >= tagsCell.cellTags.length ? tagsCell.cellTags.length : tagsCell.partFitCount
	readonly property int hiddenCount: tagsCell.cellTags.length - tagsCell.fitCount

	property var tooltipTags: []
	property bool moreHovered: false
	property bool tooltipHovered: false

	readonly property bool hasTags: tagsCell.cellTags.length > 0
	readonly property int textLeftMargin: tagsCell.rowDelegate ? tagsCell.rowDelegate.textLeftMargin : 0
	readonly property int textRightMargin: tagsCell.rowDelegate ? tagsCell.rowDelegate.textRightMargin : 0
	readonly property real textSpace: Math.max(0, tagsCell.width - tagsCell.textLeftMargin - tagsCell.textRightMargin)

	//! The cell value is the nested tags model when the column is "tags", which is not text.
	function cellTextValue(){
		var value = tagsCell.getValue()
		return (value === undefined || value === null || typeof value === "object") ? "" : String(value)
	}

	function removeTag(tagId){
		if (tagId === "" || !tagsCell.table || !tagsCell.table.elements){
			return
		}

		var entityId = String(tagsCell.table.elements.getData("id", tagsCell.rowIndex) || "")
		if (entityId === ""){
			return
		}

		tagsCell.tagRemoveRequested(entityId, tagId)
	}

	function openMoreTooltip(){
		if (moreTooltip.openST){
			return
		}

		var hidden = []
		for (var i = tagsCell.fitCount; i < tagsCell.cellTags.length; i++){
			hidden.push(tagsCell.cellTags[i])
		}

		tagsCell.tooltipTags = hidden

		// Same size as the tooltip content: up to 8 circles in a row, centered over "+N", right above it.
		var columns = Math.max(1, Math.min(hidden.length, 8))
		var rows = Math.ceil(hidden.length / columns)
		var tooltipWidth = columns * (tagsCell.chipSize + Style.spacingXS) - Style.spacingXS + Style.marginS * 2
		var tooltipHeight = rows * (tagsCell.chipSize + Style.spacingXS) - Style.spacingXS + Style.marginS * 2

		var point = moreText.mapToItem(null, moreText.width / 2 - tooltipWidth / 2, -tooltipHeight - Style.spacingXS)
		point.x = Math.max(0, point.x)
		point.y = Math.max(0, point.y)
		moreTooltip.open(point.x, point.y)
	}

	function readTags(){
		var tags = []
		if (tagsCell.table && tagsCell.table.elements && tagsCell.rowIndex >= 0){
			// The native client returns a nested list only through getTreeItemModel(), getData() gives
			// no model there. JQML returns the nested model from getData(), so it is the fallback.
			var elements = tagsCell.table.elements
			var tagsModel = null
			if (elements.getTreeItemModel){
				tagsModel = elements.getTreeItemModel("tags", tagsCell.rowIndex)
			}
			if (!tagsModel){
				tagsModel = elements.getData("tags", tagsCell.rowIndex)
			}
			var count = tagsModel && tagsModel.getItemsCount ? tagsModel.getItemsCount() : 0
			for (var i = 0; i < count; i++){
				tags.push({
					id: String(tagsModel.getData("id", i) || ""),
					name: String(tagsModel.getData("name", i) || ""),
					color: String(tagsModel.getData("color", i) || "ededed"),
					isSystem: tagsModel.getData("isSystem", i) === true
				})
			}
		}

		tagsCell.cellTags = tags
	}

	// The base delegate emits reused() only when "ok" changes. The native client can create the cell
	// with "ok" already true, so the tags are also read on creation and when the row or table changes.
	Component.onCompleted: {
		tagsCellText.text = tagsCell.cellTextValue()
		tagsCell.readTags()
	}

	onRowIndexChanged: {
		tagsCellText.text = tagsCell.cellTextValue()
		tagsCell.readTags()
	}

	onReused: {
		tagsCellText.text = tagsCell.cellTextValue()
		tagsCell.readTags()
	}

	TableCellText {
		id: tagsCellText

		anchors.left: parent.left
		anchors.leftMargin: tagsCell.textLeftMargin
		anchors.verticalCenter: parent.verticalCenter
		width: tagsCell.hasTags ? Math.max(0, Math.min(tagsCellText.implicitWidth, tagsCell.textSpace - tagChipsRow.width - tagsCell.chipsGap)) : tagsCell.textSpace
		rowDelegate: tagsCell.rowDelegate
		columnIndex: tagsCell.columnIndex
	}

	Row {
		id: tagChipsRow

		anchors.left: tagsCellText.right
		anchors.leftMargin: tagsCell.chipsGap
		anchors.verticalCenter: parent.verticalCenter
		spacing: Style.spacingXS
		visible: tagsCell.hasTags

		Repeater {
			model: tagsCell.cellTags

			delegate: TagChip {
				anchors.verticalCenter: parent.verticalCenter
				visible: index < tagsCell.fitCount
				tagName: String(modelData.name)
				tagColor: String(modelData.color)
				isSystem: modelData.isSystem === true
				collapsible: true
				expandOnHover: false
				removable: true

				onRemoveClicked: {
					tagsCell.removeTag(String(modelData.id))
				}
			}
		}

		Rectangle {
			id: moreText

			anchors.verticalCenter: parent.verticalCenter
			visible: tagsCell.hiddenCount > 0
			width: tagsCell.morePillWidth
			height: tagsCell.chipSize
			radius: height / 2
			color: Style.borderColor

			Row {
				anchors.centerIn: parent
				spacing: Style.spacingXS

				Repeater {
					model: 3

					delegate: Rectangle {
						width: 4
						height: 4
						radius: 2
						color: Style.inactiveTextColor
					}
				}

				BaseText {
					anchors.verticalCenter: parent.verticalCenter
					text: String(tagsCell.hiddenCount)
					font.pixelSize: Style.fontSizeXS
					color: Style.inactiveTextColor
				}
			}

			MouseArea {
				id: moreMouseArea

				anchors.fill: parent
				anchors.margins: -2
				hoverEnabled: true
				acceptedButtons: Qt.NoButton

				onContainsMouseChanged: {
					tagsCell.moreHovered = moreMouseArea.containsMouse
					if (moreMouseArea.containsMouse){
						tagsCell.openMoreTooltip()
					}
					else{
						tooltipCloseTimer.restart()
					}
				}
			}
		}
	}

	BaseText {
		id: moreCountProbe

		visible: false
		text: String(tagsCell.cellTags.length)
		font.pixelSize: Style.fontSizeXS
	}

	Timer {
		id: tooltipCloseTimer

		interval: 250
		repeat: false

		onTriggered: {
			if (!tagsCell.moreHovered && !tagsCell.tooltipHovered){
				moreTooltip.closeTooltip()
			}
		}
	}

	CustomTooltip {
		id: moreTooltip

		tooltipContentComp: Component {
			Rectangle {
				id: moreTooltipContent

				property bool forceFocus: false
				readonly property int columns: Math.max(1, Math.min(tagsCell.tooltipTags.length, 8))

				width: moreTooltipFlow.width + Style.marginS * 2
				height: moreTooltipFlow.height + Style.marginS * 2
				color: Style.baseColor
				border.width: 1
				border.color: Style.borderColor
				radius: Style.radiusM

				MouseArea {
					id: moreTooltipMouseArea

					anchors.fill: parent
					hoverEnabled: true
					acceptedButtons: Qt.NoButton

					onContainsMouseChanged: {
						tagsCell.tooltipHovered = moreTooltipMouseArea.containsMouse
						if (!moreTooltipMouseArea.containsMouse){
							tooltipCloseTimer.restart()
						}
					}
				}

				Flow {
					id: moreTooltipFlow

					x: Style.marginS
					y: Style.marginS
					width: moreTooltipContent.columns * (tagsCell.chipSize + Style.spacingXS) - Style.spacingXS
					spacing: Style.spacingXS

					Repeater {
						model: tagsCell.tooltipTags

						delegate: TagChip {
							tagName: String(modelData.name)
							tagColor: String(modelData.color)
							isSystem: modelData.isSystem === true
							collapsible: true
							expandOnHover: false
							removable: true

							onRemoveClicked: {
								moreTooltip.closeTooltip()
								tagsCell.removeTag(String(modelData.id))
							}
						}
					}
				}
			}
		}
	}

	TagChip {
		id: sizeProbe

		visible: false
		tagName: "x"
		collapsible: true
	}
}
