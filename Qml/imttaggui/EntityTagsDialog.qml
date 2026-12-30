// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtcontrols 1.0
import imtgui 1.0

/*!
	\qmltype EntityTagsDialog
	\inqmlmodule imttaggui
	\brief Picks the tags of one or several entities.

	Tags every entity has are ticked, tags only some of the entities have are shown partially
	ticked. On Apply only the difference is sent: ticked tags are added to all entities,
	unticked ones removed from all of them; a tag left partially ticked is not touched.
*/
Dialog {
	id: entityTagsDialog

	property string context: ""
	property string entityType: ""
	property var entityIds: []

	//! Names of the documents the dialog is opened for, in the order of entityIds.
	property var entityNames: []

	//! Tags every entity has.
	property var initialTagIds: []
	//! Tags only some of the entities have.
	property var initialPartialTagIds: []
	property bool tagsLoaded: false
	property int pendingRequestCount: 0

	signal tagsChanged()

	title: entityTagsDialog.entityIds.length > 1 ? qsTr("Tags of %1 objects").arg(entityTagsDialog.entityIds.length) : qsTr("Tags")
	width: Style.sizeHintM
	notClosingButtons: Enums.apply

	Component.onCompleted: {
		addButton(Enums.apply, qsTr("Apply"), false)
		addButton(Enums.cancel, qsTr("Cancel"), true)
	}

	// The dialog manager assigns entityIds after creation, just before started().
	onStarted: {
		entityTagsProvider.load(entityTagsDialog.entityIds)
	}

	onFinished: {
		if (buttonId == Enums.apply){
			entityTagsDialog.apply()
		}
	}

	//! Ticked and partially ticked tags as select items, so the "Selected" group shows their names.
	function initialTags(){
		var items = []
		var addedIds = {}
		for (var e = 0; e < entityTagsDialog.entityIds.length; e++){
			var tags = entityTagsProvider.getTags(entityTagsDialog.entityIds[e])
			for (var i = 0; i < tags.length; i++){
				if (addedIds[tags[i].id] === true){
					continue
				}

				addedIds[tags[i].id] = true
				items.push({id: tags[i].id, title: tags[i].name, description: tags[i].description, color: tags[i].color, parameters: []})
			}
		}

		return items
	}

	function headerText(){
		if (entityTagsDialog.entityIds.length > 1){
			return qsTr("%1 documents selected").arg(entityTagsDialog.entityIds.length)
		}

		return entityTagsDialog.entityNames.length > 0 ? String(entityTagsDialog.entityNames[0]) : ""
	}

	function namesText(){
		return entityTagsDialog.entityNames.join("\n")
	}

	function commonTagIds(){
		var common = entityTagsProvider.getTagIds(entityTagsDialog.entityIds[0])
		for (var i = 1; i < entityTagsDialog.entityIds.length; i++){
			var entityTagIds = entityTagsProvider.getTagIds(entityTagsDialog.entityIds[i])
			var remaining = []
			for (var j = 0; j < common.length; j++){
				if (entityTagIds.indexOf(common[j]) >= 0){
					remaining.push(common[j])
				}
			}

			common = remaining
		}

		return common
	}

	//! Tags some of the entities have, but not all of them.
	function partialTagIds(){
		var common = entityTagsDialog.commonTagIds()
		var partial = []
		for (var i = 0; i < entityTagsDialog.entityIds.length; i++){
			var entityTagIds = entityTagsProvider.getTagIds(entityTagsDialog.entityIds[i])
			for (var j = 0; j < entityTagIds.length; j++){
				if (common.indexOf(entityTagIds[j]) < 0 && partial.indexOf(entityTagIds[j]) < 0){
					partial.push(entityTagIds[j])
				}
			}
		}

		return partial
	}

	function apply(){
		var selectedIds = entityTagsDialog.initialTagIds.concat(entityTagsDialog.initialPartialTagIds)
		var partialIds = entityTagsDialog.initialPartialTagIds
		if (entityTagsDialog.contentItem){
			selectedIds = entityTagsDialog.contentItem.getSelectedIds()
			partialIds = entityTagsDialog.contentItem.getPartialIds()
		}

		// A tag that is still partially ticked stays as it is
		var addedIds = []
		for (var i = 0; i < selectedIds.length; i++){
			if (partialIds.indexOf(selectedIds[i]) < 0 && entityTagsDialog.initialTagIds.indexOf(selectedIds[i]) < 0){
				addedIds.push(selectedIds[i])
			}
		}

		var removedIds = []
		var initialIds = entityTagsDialog.initialTagIds.concat(entityTagsDialog.initialPartialTagIds)
		for (var j = 0; j < initialIds.length; j++){
			if (selectedIds.indexOf(initialIds[j]) < 0){
				removedIds.push(initialIds[j])
			}
		}

		entityTagsDialog.pendingRequestCount = (addedIds.length > 0 ? 1 : 0) + (removedIds.length > 0 ? 1 : 0)
		if (entityTagsDialog.pendingRequestCount === 0){
			entityTagsDialog.root.closeDialog()

			return
		}

		entityTagsDialog.setButtonEnabled(Enums.apply, false)

		if (addedIds.length > 0){
			entityTagsEditor.addTags(entityTagsDialog.entityType, entityTagsDialog.entityIds, addedIds)
		}

		if (removedIds.length > 0){
			entityTagsEditor.removeTags(entityTagsDialog.entityType, entityTagsDialog.entityIds, removedIds)
		}
	}

	function handleRequestDone(){
		entityTagsDialog.pendingRequestCount--
		if (entityTagsDialog.pendingRequestCount <= 0){
			entityTagsDialog.tagsChanged()
			entityTagsDialog.root.closeDialog()
		}
	}

	EntityTagsProvider {
		id: entityTagsProvider
		context: entityTagsDialog.context
		entityType: entityTagsDialog.entityType

		onLoaded: {
			entityTagsDialog.initialTagIds = entityTagsDialog.commonTagIds()
			entityTagsDialog.initialPartialTagIds = entityTagsDialog.partialTagIds()
			entityTagsDialog.tagsLoaded = true
			entityTagsDialog.setButtonEnabled(Enums.apply, true)

			if (entityTagsDialog.contentItem){
				entityTagsDialog.contentItem.setSelectedIds(entityTagsDialog.initialTagIds, entityTagsDialog.initialPartialTagIds)
			}
		}

		onFailed: {
			PopupManager.addErrorMessage(message, true)
		}
	}

	EntityTagsEditor {
		id: entityTagsEditor
		context: entityTagsDialog.context

		onChanged: {
			entityTagsDialog.handleRequestDone()
		}

		onFailed: {
			PopupManager.addErrorMessage(message, true)
			entityTagsDialog.handleRequestDone()
		}
	}

	Shortcut {
		sequence: "Ctrl+Return"
		onActivated: {
			if (entityTagsDialog.tagsLoaded && entityTagsDialog.pendingRequestCount === 0){
				entityTagsDialog.apply()
			}
		}
	}

	Shortcut {
		sequence: "Ctrl+Enter"
		onActivated: {
			if (entityTagsDialog.tagsLoaded && entityTagsDialog.pendingRequestCount === 0){
				entityTagsDialog.apply()
			}
		}
	}

	contentComp: Component {
		Item {
			id: tagsContent
			width: entityTagsDialog.width
			height: captionText.height + nameText.height + tagSelectPopup.height + hintText.height + 2 * Style.marginL + 2 * Style.marginS

			function getSelectedIds(){
				return tagSelectPopup.dataProvider.getSelectedIds()
			}

			function getPartialIds(){
				return tagSelectPopup.dataProvider.getPartialIds()
			}

			function setSelectedIds(tagIds, partialTagIds){
				var knownTags = entityTagsDialog.initialTags()
				for (var i = 0; i < knownTags.length; i++){
					tagSelectPopup.dataProvider.addKnownItem(knownTags[i].id, knownTags[i])
				}

				tagSelectPopup.dataProvider.setPreselectedIds(tagIds, partialTagIds)
			}

			Component.onCompleted: {
				tagSelectPopup.started()

				if (entityTagsDialog.tagsLoaded){
					tagsContent.setSelectedIds(entityTagsDialog.initialTagIds, entityTagsDialog.initialPartialTagIds)
				}
			}

			BaseText {
				id: captionText
				anchors.top: parent.top
				anchors.topMargin: Style.marginL
				anchors.left: parent.left
				anchors.leftMargin: Style.marginL
				text: qsTr("Documents:")
				font.pixelSize: Style.fontSizeXS
				color: Style.inactiveTextColor
			}

			BaseText {
				id: nameText
				anchors.top: captionText.bottom
				anchors.topMargin: Style.marginS
				anchors.left: parent.left
				anchors.leftMargin: Style.marginL
				anchors.right: parent.right
				anchors.rightMargin: Style.marginL
				text: entityTagsDialog.headerText()
				textFormat: Text.PlainText
				elide: Text.ElideRight

				MouseArea {
					id: namesMouseArea
					anchors.fill: parent
					hoverEnabled: true
					acceptedButtons: Qt.NoButton

					onEntered: {
						if (entityTagsDialog.entityIds.length > 1){
							namesTooltip.show(namesMouseArea.mouseX, namesMouseArea.mouseY)
						}
					}

					onExited: {
						namesTooltip.hide()
					}

					onCanceled: {
						namesTooltip.hide()
					}
				}

				CustomTooltip {
					id: namesTooltip
					targetItem: nameText
					text: entityTagsDialog.namesText()
					fitToTextWidth: true
				}
			}

			TagSelectPopup {
				id: tagSelectPopup
				anchors.top: nameText.bottom
				anchors.topMargin: Style.marginS
				anchors.left: parent.left
				anchors.leftMargin: Style.marginL
				anchors.right: parent.right
				anchors.rightMargin: Style.marginL
				embedded: true
				showSelectedGroup: true
				itemWidth: tagsContent.width - 2 * Style.marginL
				enabled: entityTagsDialog.tagsLoaded

				dataProvider: TagSelectDataProvider {
				}
			}

			BaseText {
				id: hintText
				anchors.top: tagSelectPopup.bottom
				anchors.topMargin: Style.marginS
				anchors.left: tagSelectPopup.left
				anchors.right: tagSelectPopup.right
				text: qsTr("Space toggles a tag, Ctrl+Enter applies, Esc cancels")
				font.pixelSize: Style.fontSizeXS
				color: Style.inactiveTextColor
				elide: Text.ElideRight
			}
		}
	}
}
