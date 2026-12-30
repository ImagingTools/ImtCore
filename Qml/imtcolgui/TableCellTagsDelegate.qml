import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcontrols 1.0

/*!
	\qmltype TableCellTagsDelegate
	\inqmlmodule imtcolgui
	\brief Text cell that shows the tags of its row as chips after the text, like GitHub
	shows labels right after an issue title.

	Reads the \c tags list ({ id, name, color, isSystem }) that a collection controller with a
	\c TagInfoProvider adds to every list item. A row without tags looks exactly like
	TableCellTextDelegate. CollectionView puts it into the "tags" column, or into its first
	text column when there is none.

	A system document (the field \c isSystem of the row) gets the system icon before the text.
*/
TableCellDelegateBase {
	id: tagsCell

	clip: true

	//! Emitted when the cross of a chip is clicked.
	signal tagRemoveRequested(string entityId, string tagId)

	ItemTagsReader {
		id: itemTagsReader
	}

	property var cellTags: []
	//! The row is a system document: everyone reads it, only the superuser changes it.
	property bool isSystemRow: false
	//! The user may change the system document of the row (the superuser).
	property bool systemRowEditable: false
	property bool tagsRemovable: true

	//! Chips are shown as full pills with names; false shows collapsed circles with "+N".
	property bool tagsExpanded: false
	property int expandedFitCount: 0

	onCellTagsChanged: tagsCell.updateExpandedFit()
	onChipsSpaceChanged: tagsCell.updateExpandedFit()
	onMoreIndicatorWidthChanged: tagsCell.updateExpandedFit()

	function updateExpandedFit(){
		var total = tagsCell.cellTags.length
		var widths = []
		var allWidth = 0
		for (var i = 0; i < total; i++){
			var probeItem = probeRepeater.itemAt(i)
			var itemWidth = probeItem ? probeItem.width : 0
			widths.push(itemWidth)
			allWidth += itemWidth + (i > 0 ? Style.spacingXS : 0)
		}

		var count = 0
		if (allWidth <= tagsCell.chipsSpace){
			count = total
		}
		else{
			var limit = tagsCell.chipsSpace - tagsCell.moreIndicatorWidth - Style.spacingXS
			var used = 0
			for (var j = 0; j < total; j++){
				var next = used + (j > 0 ? Style.spacingXS : 0) + widths[j]
				if (next > limit){
					break
				}
				used = next
				count++
			}
		}

		tagsCell.expandedFitCount = count
	}

	//! Circle size; the text keeps at least a half of the cell. Circles that do not fit are not shown, a pill with dots and the number stands for them.
	readonly property real chipSize: sizeProbe.height
	readonly property real chipsGap: tagsCellText.implicitWidth > 0 ? Style.spacingS : 0
	readonly property real minTextWidth: Math.min(tagsCellText.implicitWidth, tagsCell.textSpace / 2)
	// Three dots and the number; measured with the largest possible number so the pill does not change the fit.
	readonly property real morePillWidth: Math.max(tagsCell.chipSize * 2, 3 * 4 + 2 * 2 + Style.spacingXS + moreCountProbe.width + Style.spacingS * 2)
	readonly property real chipsSpace: tagsCell.textSpace - tagsCell.minTextWidth - tagsCell.chipsGap
	// Too little room even for the full pill: fall back to a dots-only circle the size of a chip.
	readonly property bool moreCompact: tagsCell.chipsSpace < tagsCell.morePillWidth
	readonly property real moreIndicatorWidth: tagsCell.moreCompact ? tagsCell.chipSize : tagsCell.morePillWidth
	readonly property int allFitCount: tagsCell.chipSize > 0 ? Math.max(0, Math.floor((tagsCell.chipsSpace + Style.spacingXS) / (tagsCell.chipSize + Style.spacingXS))) : 0
	readonly property int partFitCount: tagsCell.chipSize > 0 ? Math.max(0, Math.floor((tagsCell.chipsSpace - tagsCell.moreIndicatorWidth) / (tagsCell.chipSize + Style.spacingXS))) : 0
	readonly property int fitCount: tagsCell.tagsExpanded ? Math.min(tagsCell.expandedFitCount, tagsCell.cellTags.length) : (tagsCell.allFitCount >= tagsCell.cellTags.length ? tagsCell.cellTags.length : tagsCell.partFitCount)
	readonly property int hiddenCount: tagsCell.cellTags.length - tagsCell.fitCount

	property var tooltipTags: []
	property string tooltipEntityId: ""
	property bool moreHovered: false
	property bool tooltipChipHovered: false
	property real tooltipAnchorX: 0
	property real tooltipAnchorY: 0
	property bool tooltipHovered: false

	readonly property bool hasTags: tagsCell.cellTags.length > 0
	readonly property int textLeftMargin: tagsCell.rowDelegate ? tagsCell.rowDelegate.textLeftMargin : 0
	readonly property int textRightMargin: tagsCell.rowDelegate ? tagsCell.rowDelegate.textRightMargin : 0
	readonly property real systemMarkWidth: tagsCell.isSystemRow ? Style.iconSizeS + Style.spacingS : 0
	readonly property real textSpace: Math.max(0, tagsCell.width - tagsCell.textLeftMargin - tagsCell.textRightMargin - tagsCell.systemMarkWidth)

	//! The cell value is the nested tags model when the column is "tags", which is not text.
	function cellTextValue(){
		var value = tagsCell.getValue()
		return (value === undefined || value === null || typeof value === "object") ? "" : String(value)
	}

	function currentRowEntityId(){
		if (!tagsCell.table || !tagsCell.table.elements){
			return ""
		}

		return String(tagsCell.table.elements.getData("id", tagsCell.rowIndex) || "")
	}

	function removeTag(tagId){
		if (tagId === ""){
			return
		}

		var entityId = tagsCell.currentRowEntityId()
		if (entityId === ""){
			return
		}

		tagsCell.tagRemoveRequested(entityId, tagId)
	}

	//! Same as removeTag(), but for a chip in the overflow tooltip: it targets the entity the
	//! tooltip was opened for, not the cell's current row, which may have been reused meanwhile.
	function removeTooltipTag(tagId){
		if (tagId === "" || tagsCell.tooltipEntityId === ""){
			return
		}

		tagsCell.tagRemoveRequested(tagsCell.tooltipEntityId, tagId)
	}

	function hideMoreTooltip(){
		tagsCell.moreHovered = false
		tagsCell.tooltipHovered = false
		tagsCell.tooltipChipHovered = false
		tooltipCloseTimer.stop()
		moreTooltip.closeTooltip()
	}

	function openMoreTooltip(){
		if (moreTooltip.openST){
			return
		}

		TagTooltipRegistry.activate(tagsCell)

		var hidden = []
		for (var i = tagsCell.fitCount; i < tagsCell.cellTags.length; i++){
			hidden.push(tagsCell.cellTags[i])
		}

		tagsCell.tooltipTags = hidden
		tagsCell.tooltipEntityId = tagsCell.currentRowEntityId()

		// Same size as the tooltip content: up to 8 circles in a row, centered over "+N", right above it.
		var columns = Math.max(1, Math.min(hidden.length, 8))
		var rows = Math.ceil(hidden.length / columns)
		var tooltipWidth = columns * (tagsCell.chipSize + Style.spacingXS) - Style.spacingXS + Style.marginS * 2
		var tooltipHeight = rows * (tagsCell.chipSize + Style.spacingXS) - Style.spacingXS + Style.marginS * 2

		var origin = moreText.mapToItem(null, 0, 0)
		tagsCell.tooltipAnchorX = Number(origin.x) + moreText.width / 2
		tagsCell.tooltipAnchorY = Number(origin.y)
		var posX = tagsCell.tooltipAnchorX - tooltipWidth / 2
		var posY = Number(origin.y) - tooltipHeight - Style.spacingXS
		if (!isFinite(posY) || posY < 0){
			posY = Number(origin.y) + moreText.height + Style.spacingXS
		}
		if (!isFinite(posX)){
			posX = 0
		}
		moreTooltip.open(Math.max(0, posX), Math.max(0, posY))
	}

	function readTags(){
		// The cell is reused for a different row; any open overflow tooltip was built for the
		// previous row's entity and must not be left pointing at it.
		if (moreTooltip.openST){
			moreTooltip.closeTooltip()
		}

		tagsCell.cellTags = tagsCell.table ? itemTagsReader.readTags(tagsCell.table.elements, tagsCell.rowIndex) : []
		tagsCell.readSystemMark()
	}

	function readSystemMark(){
		let elements = tagsCell.table ? tagsCell.table.elements : null
		let isSystem = elements && elements.containsKey("isSystem", tagsCell.rowIndex) ? elements.getData("isSystem", tagsCell.rowIndex) : false
		let accessLevel = elements && elements.containsKey("sharingAccess", tagsCell.rowIndex) ? String(elements.getData("sharingAccess", tagsCell.rowIndex)) : ""

		systemTooltipLoader.active = false
		tagsCell.isSystemRow = isSystem === true || isSystem === "true"
		tagsCell.systemRowEditable = accessLevel === "Owner"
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

	Image {
		id: systemIcon

		objectName: "SystemDocumentIcon"
		anchors.left: parent.left
		anchors.leftMargin: tagsCell.textLeftMargin
		anchors.verticalCenter: parent.verticalCenter
		visible: tagsCell.isSystemRow
		width: Style.iconSizeS
		height: width
		sourceSize.width: width
		sourceSize.height: height
		source: tagsCell.isSystemRow ? "qrc:/" + Style.getIconPath("Icons/System", Icon.State.On, Icon.Mode.Normal) : ""

		MouseArea {
			anchors.fill: parent
			hoverEnabled: true
			acceptedButtons: Qt.NoButton

			onEntered: {
				systemTooltipLoader.active = true
				systemTooltipLoader.item.show(mouseX, mouseY)
			}

			onExited: {
				if (systemTooltipLoader.item){
					systemTooltipLoader.item.hide()
				}
			}
		}

		// Created on the first hover: a tooltip per row is a large part of building a long table.
		Loader {
			id: systemTooltipLoader

			anchors.fill: parent
			active: false

			sourceComponent: Component {
				CustomTooltip {
					text: tagsCell.systemRowEditable ? qsTr("System document") : qsTr("System document: only the superuser can change it")
					componentWidth: Style.sizeHintXS
				}
			}
		}
	}

	TableCellText {
		id: tagsCellText

		anchors.left: parent.left
		anchors.leftMargin: tagsCell.textLeftMargin + tagsCell.systemMarkWidth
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
				collapsible: !tagsCell.tagsExpanded
				expandOnHover: false
				removable: tagsCell.tagsRemovable

				onRemoveClicked: {
					tagsCell.removeTag(String(modelData.id))
				}
			}
		}

		Rectangle {
			id: moreText

			anchors.verticalCenter: parent.verticalCenter
			visible: tagsCell.hiddenCount > 0
			width: tagsCell.moreIndicatorWidth
			height: tagsCell.chipSize
			radius: height / 2
			color: Style.baseColor
			border.width: 1
			border.color: Style.borderColor

			Row {
				anchors.centerIn: parent
				spacing: Style.spacingXS

				Row {
					anchors.verticalCenter: parent.verticalCenter
					spacing: 2

					Repeater {
						model: 3

						delegate: Rectangle {
							width: Style.spacingXS
							height: Style.spacingXS
							radius: width / 2
							color: Style.inactiveTextColor
						}
					}
				}

				BaseText {
					anchors.verticalCenter: parent.verticalCenter
					visible: !tagsCell.moreCompact
					text: String(tagsCell.hiddenCount)
					font.pixelSize: Style.fontSizeXS
					color: Style.inactiveTextColor
				}
			}

			MouseArea {
				id: moreMouseArea

				anchors.fill: parent
				anchors.margins: -Style.spacingXXS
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

	Repeater {
		id: probeRepeater

		model: tagsCell.cellTags

		delegate: TagChip {
			visible: false
			tagName: String(modelData.name)
			isSystem: modelData.isSystem === true
			collapsible: !tagsCell.tagsExpanded
			removable: tagsCell.tagsRemovable
			onWidthChanged: tagsCell.updateExpandedFit()
		}

		onItemAdded: tagsCell.updateExpandedFit()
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
			if (!tagsCell.moreHovered && !tagsCell.tooltipHovered && !tagsCell.tooltipChipHovered){
				moreTooltip.closeTooltip()
			}
		}
	}

	CustomTooltip {
		id: moreTooltip

		tooltipContentComp: Component {
			Rectangle {
				id: moreTooltipContent

				property Item root: null
				property bool forceFocus: false
				readonly property int columns: Math.max(1, Math.min(tagsCell.tooltipTags.length, 8))

				width: moreTooltipFlow.width + Style.marginS * 2
				height: moreTooltipFlow.height + Style.marginS * 2
				color: Style.baseColor
				border.width: 1
				border.color: Style.borderColor
				radius: Style.radiusM

				//! Centers the tooltip horizontally over the "..." chip and puts it right above it.
				//! The position is mapped from the chip into the tooltip's own parent, so it does not
				//! depend on the tooltip width or on the coordinate space of the dialog host.
				function place(){
					var anchorX = tagsCell.tooltipAnchorX
					var anchorY = tagsCell.tooltipAnchorY
					var chipHeight = Style.controlHeightS
					if (parent && moreText){
						var p = parent.mapFromItem(moreText, moreText.width / 2, 0)
						if (isFinite(Number(p.x)) && isFinite(Number(p.y))){
							anchorX = Number(p.x)
							anchorY = Number(p.y)
							chipHeight = moreText.height
						}
					}

					var newY = anchorY - height - Style.spacingXS
					if (newY < 0){
						newY = anchorY + chipHeight + Style.spacingXS
					}
					x = Math.max(0, anchorX - width / 2)
					y = newY
				}

				onHeightChanged: place()
				onWidthChanged: place()
				onParentChanged: place()
				Component.onCompleted: {
					place()
					placeTimer.restart()
				}

				//! The dialog manager applies the x/y it was opened with after the content is created,
				//! so the position is corrected once more right after that.
				Timer {
					id: placeTimer

					interval: 0
					repeat: false

					onTriggered: moreTooltipContent.place()
				}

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
					width: tagsCell.tagsExpanded ? Style.sizeHintXXS : moreTooltipContent.columns * (tagsCell.chipSize + Style.spacingXS) - Style.spacingXS
					spacing: Style.spacingXS

					Repeater {
						model: tagsCell.tooltipTags

						delegate: TagChip {
							tagName: String(modelData.name)
							tagColor: String(modelData.color)
							isSystem: modelData.isSystem === true
							collapsible: !tagsCell.tagsExpanded
							expandOnHover: false
							removable: tagsCell.tagsRemovable

							onHoveredChanged: {
								tagsCell.tooltipChipHovered = hovered
								if (!hovered){
									tooltipCloseTimer.restart()
								}
							}

							onRemoveClicked: {
								tagsCell.tooltipChipHovered = false
								moreTooltip.closeTooltip()
								tagsCell.removeTooltipTag(String(modelData.id))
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
