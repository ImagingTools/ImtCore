// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtcolgui 1.0

/*!
	\qmltype TagChipRow
	\inqmlmodule imttaggui
	\brief Wrapping row of tag chips, e.g. for a collection cell.

	Chips have a cross by default (\c removable). Set \c entityType and \c entityId to let the row remove
	the tag on the server itself, then refresh the panel on \c tagRemoved().

	\c tags is an array of objects with \c id, \c name, \c color and \c isSystem,
	as produced by EntityTagsProvider.getTags().
*/
Flow {
	id: tagChipRowRoot
	objectName: "TagChipRow"

	property var tags: []

	property string context: ""

	//! With both set, a click on a cross removes the tag from the entity on the server.
	property string entityType: ""
	property string entityId: ""

	//! Shows a cross at every chip.
	property bool removable: true

	//! Emitted on a click on a cross, and also after the server removed the tag if entityType and entityId are set.
	signal tagRemoveRequested(string tagId)
	signal tagRemoved()

	function removeTag(tagId){
		tagChipRowRoot.tagRemoveRequested(tagId)

		if (tagChipRowRoot.entityType !== "" && tagChipRowRoot.entityId !== ""){
			tagsEditor.removeTags(tagChipRowRoot.entityType, [tagChipRowRoot.entityId], [tagId])
		}
	}

	EntityTagsEditor {
		id: tagsEditor
		visible: false
		context: tagChipRowRoot.context

		onChanged: {
			tagChipRowRoot.tagRemoved()
		}
	}

	spacing: Style.spacingS

	Repeater {
		model: tagChipRowRoot.tags

		delegate: TagChip {
			tagName: String(modelData.name)
			tagColor: String(modelData.color)
			isSystem: modelData.isSystem === true
			removable: tagChipRowRoot.removable

			onRemoveClicked: {
				tagChipRowRoot.removeTag(String(modelData.id))
			}
		}
	}
}
