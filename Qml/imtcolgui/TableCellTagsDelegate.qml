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

	//! Circle size; the text keeps at least a half of the cell, circles that do not fit are not shown.
	readonly property real chipSize: sizeProbe.height
	readonly property real chipsGap: tagsCellText.implicitWidth > 0 ? Style.spacingS : 0
	readonly property real minTextWidth: Math.min(tagsCellText.implicitWidth, tagsCell.textSpace / 2)
	readonly property int fitCount: tagsCell.hasTags && tagsCell.chipSize > 0 ? Math.max(0, Math.min(tagsCell.cellTags.length, Math.floor((tagsCell.textSpace - tagsCell.minTextWidth - tagsCell.chipsGap + Style.spacingXS) / (tagsCell.chipSize + Style.spacingXS)))) : 0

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
		width: tagsCell.fitCount > 0 ? Math.max(0, Math.min(tagsCellText.implicitWidth, tagsCell.textSpace - tagChipsRow.width - tagsCell.chipsGap)) : tagsCell.textSpace
		rowDelegate: tagsCell.rowDelegate
		columnIndex: tagsCell.columnIndex
	}

	Row {
		id: tagChipsRow

		anchors.left: tagsCellText.right
		anchors.leftMargin: tagsCell.chipsGap
		anchors.verticalCenter: parent.verticalCenter
		spacing: Style.spacingXS
		visible: tagsCell.fitCount > 0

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
	}

	TagChip {
		id: sizeProbe

		visible: false
		tagName: "x"
		collapsible: true
	}
}
