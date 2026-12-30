// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtcontrols 1.0
import imtgui 1.0

/*!
	\qmltype EntityTagsCommand
	\inqmlmodule imttaggui
	\brief Handles the "AssignTags" command of a collection view or a document editor.

	The server side of the command is ImtTagVoce/AssignTagsCommand in the view's command list.
	In a collection view the command works on the selected objects; an editor sets \c entityIds
	to its saved document. A cross on a tag chip in the collection table is handled here too:
	the tag is removed from that row through \c itemTagRemoveRequested of the view. The command is enabled while there is something to tag.

	\code
	EntityTagsCommand {
		view: collectionView
		entityType: "Devices"
	}

	EntityTagsCommand {
		view: deviceEditor
		entityType: "Devices"
		entityIds: deviceEditor.isNewDocument ? [] : [deviceEditor.documentObjectId]
	}
	\endcode
*/
Item {
	id: entityTagsCommandRoot

	property string context: ""
	property string commandId: "AssignTags"
	property string entityType: ""

	//! Opens the dialog like the command button does.
	property string shortcut: "Alt+T"

	//! Collection view or document view whose command bar holds the command.
	property Item view: null

	//! Objects the command works on; a collection view keeps it in sync with its selection.
	property var entityIds: []

	signal tagsChanged(var entityIds)

	onEntityIdsChanged: {
		entityTagsCommandRoot.updateCommandState()
	}

	onViewChanged: {
		entityTagsCommandRoot.updateCommandState()
	}

	function updateCommandState(){
		if (entityTagsCommandRoot.view && entityTagsCommandRoot.view.commandsController){
			entityTagsCommandRoot.view.commandsController.setCommandIsEnabled(entityTagsCommandRoot.commandId, entityTagsCommandRoot.entityIds.length > 0)
		}
	}

	//! The native client passes the selection as a list object that is not a JS array, which GraphQL rejects.
	function toIdList(ids){
		var result = []
		if (ids){
			for (var i = 0; i < ids.length; i++){
				result.push(String(ids[i]))
			}
		}

		return result
	}

	//! A document editor knows its document name, a collection view keeps it in the row of the table.
	function getEntityName(entityId){
		var view = entityTagsCommandRoot.view
		if (!view){
			return ""
		}

		if (view.documentName !== undefined){
			return String(view.documentName)
		}

		var elements = view.table ? view.table.elements : null
		if (!elements){
			return ""
		}

		for (var i = 0; i < elements.getItemsCount(); i++){
			if (String(elements.getData("id", i)) === entityId){
				var name = elements.getData("name", i)
				if (name === undefined || name === null || name === ""){
					name = elements.getData("mainText", i)
				}

				return name ? String(name) : ""
			}
		}

		return ""
	}

	function openDialog(){
		if (entityTagsCommandRoot.entityType === "" || entityTagsCommandRoot.entityIds.length === 0){
			return
		}

		var ids = entityTagsCommandRoot.toIdList(entityTagsCommandRoot.entityIds)
		var names = []
		for (var i = 0; i < ids.length; i++){
			var name = entityTagsCommandRoot.getEntityName(ids[i])
			names.push(name !== "" ? name : ids[i])
		}

		ModalDialogManager.openDialog(entityTagsDialogComp, {
			entityType: entityTagsCommandRoot.entityType,
			entityIds: ids,
			entityNames: names
		})
	}

	Shortcut {
		sequence: entityTagsCommandRoot.shortcut
		enabled: entityTagsCommandRoot.view ? entityTagsCommandRoot.view.visible && entityTagsCommandRoot.entityIds.length > 0 : false
		onActivated: {
			var commandsController = entityTagsCommandRoot.view.commandsController
			if (commandsController && commandsController.commandExists(entityTagsCommandRoot.commandId)){
				entityTagsCommandRoot.openDialog()
			}
		}
	}

	Connections {
		target: entityTagsCommandRoot.view
		ignoreUnknownSignals: true

		function onCommandActivated(commandId){
			if (commandId === entityTagsCommandRoot.commandId){
				entityTagsCommandRoot.openDialog()
			}
		}

		function onItemTagRemoveRequested(entityId, tagId){
			if (entityTagsCommandRoot.entityType !== ""){
				removeTagEditor.removeTags(entityTagsCommandRoot.entityType, [entityId], [tagId])
			}
		}

		function onSelectionChanged(selectedIds, selectedIndexes){
			entityTagsCommandRoot.entityIds = entityTagsCommandRoot.toIdList(selectedIds)
		}
	}

	Connections {
		target: entityTagsCommandRoot.view ? entityTagsCommandRoot.view.commandsController : null

		function onCommandsReceived(typeId, commands){
			entityTagsCommandRoot.updateCommandState()
		}
	}

	EntityTagsEditor {
		id: removeTagEditor
		context: entityTagsCommandRoot.context

		onChanged: {
			if (entityTagsCommandRoot.view && entityTagsCommandRoot.view.refreshMetaInfo){
				entityTagsCommandRoot.view.refreshMetaInfo()
			}
			entityTagsCommandRoot.tagsChanged([])
		}

		onFailed: {
			PopupManager.addErrorMessage(message, true)
		}
	}

	Component {
		id: entityTagsDialogComp

		EntityTagsDialog {
			id: entityTagsDialogItem
			context: entityTagsCommandRoot.context

			onTagsChanged: {
				if (entityTagsCommandRoot.view && entityTagsCommandRoot.view.refreshMetaInfo){
					entityTagsCommandRoot.view.refreshMetaInfo()
				}
				entityTagsCommandRoot.tagsChanged(entityTagsDialogItem.entityIds)
			}
		}
	}
}
