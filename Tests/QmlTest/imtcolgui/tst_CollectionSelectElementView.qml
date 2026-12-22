// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import QtTest 1.12
import Acf 1.0
import imtcolgui 1.0
import imtcontrols 1.0
import imtqmltest 1.0

TestCase {
	id: testCase

	name: "CollectionSelectElementView"
	when: windowShown

	Component {
		id: dialogViewComp

		DialogManagerView {
			width: 800
			height: 600
		}
	}

	Component {
		id: viewComp

		CollectionSelectElementView {
			width: 400
			commandId: "AccountsList"
			fields: ["m_email"]
			titleField: "m_name"
			descriptionField: "m_description"
		}
	}

	// The rows are made of the id, title and description fields: they are asked for even if the host names others only
	function test_requestedFieldsCarryTheRowFields(){
		GqlTestTransport.reset()
		GqlTestTransport.queueResponse("AccountsList", JSON.stringify({"data": {"AccountsList": {"items": []}}}))
		let dialogView = createTemporaryObject(dialogViewComp, testCase.parent)
		let view = createTemporaryObject(viewComp, dialogView)
		compare(view.requestedFields(), ["m_email", "id", "m_name", "m_description"])

		// The popup uses the internal provider. Check the selection sent to the server.
		try {
			view.openPopup()
			tryVerify(function(){ return GqlTestTransport.requestedCommands().indexOf("AccountsList") >= 0 })
			let request = GqlTestTransport.parseLastRequest()
			verify(request.parsed)
			compare(request.commandId, "AccountsList")
			compare(request.fields.items, {"m_email": true, "id": true, "m_name": true, "m_description": true})
		}
		finally {
			ModalDialogManager.closeAllDialogs()
			GqlTestTransport.reset()
		}
	}

	// A field named by the host is not asked for twice
	function test_requestedFieldsHaveNoRepeats(){
		let view = createTemporaryObject(viewComp, testCase, {"fields": ["m_name", "id"]})
		compare(view.requestedFields(), ["m_name", "id", "m_description"])
	}

	// The chosen row shows its title field, not the title the provider made of another field
	function test_itemTextTakesTheTitleField(){
		let view = createTemporaryObject(viewComp, testCase)
		compare(view.itemText({"id": "a1", "title": "a1", "values": {"m_name": "Alpha"}}, "a1"), "Alpha")
	}

	// Without the title field the title of the provider is shown, without any title the id
	function test_itemTextFallsBack(){
		let view = createTemporaryObject(viewComp, testCase)
		compare(view.itemText({"id": "a1", "title": "Alpha", "values": {}}, "a1"), "Alpha")
		compare(view.itemText({"id": "a1", "title": "", "values": {}}, "a1"), "a1")
		compare(view.itemText(null, "a1"), "a1")
	}
}
