import QtQuick 2.12
import QtTest 1.12
import imtauthgui 1.0
import imtqmltest 1.0

TestCase {
	id: testCase

	name: "GqlBasedUserAdministrationApiClient"
	when: windowShown

	Component {
		id: clientComp

		GqlBasedUserAdministrationApiClient {
		}
	}

	function init(){
		GqlTestTransport.reset()
	}

	// The representation of each editor is sent and read under the ID of the collection element, so the
	// server stores the object under that ID and the History tab finds its revisions.
	function editors_data(){
		return [
			{tag: "Role", typeId: "Role", input: "role", update: "UpdateRoleFromRepresentation", get: "GetRoleRepresentation"},
			{tag: "Group", typeId: "Group", input: "group", update: "UpdateGroupFromRepresentation", get: "GetGroupRepresentation"},
			{tag: "User", typeId: "User", input: "user", update: "UpdateUserFromRepresentation", get: "GetUserRepresentation"}
		]
	}

	function editorParts(client, typeId){
		if (typeId === "Role"){
			return {service: client.roleDocumentManager, controllerComp: client.__roleControllerComp}
		}
		if (typeId === "Group"){
			return {service: client.groupDocumentManager, controllerComp: client.__groupControllerComp}
		}

		return {service: client.userDocumentManager, controllerComp: client.__userControllerComp}
	}

	function test_newDocumentIsSavedUnderTheProposedId_data(){
		return editors_data()
	}

	function test_newDocumentIsSavedUnderTheProposedId(data){
		let client = createTemporaryObject(clientComp, testCase)
		let parts = editorParts(client, data.typeId)

		// The NewDocumentCreated notification may arrive before the CreateNewDocument response.
		parts.service.handleDocumentCreated("doc", data.typeId, "", true, "", true, true)
		let controller = createTemporaryObject(parts.controllerComp, testCase)
		controller.documentId = "doc"

		parts.service.handleDocumentCreated("doc", data.typeId, "", true, "proposed-id", true, true)
		controller.updateDocumentFromRepresentation()

		tryVerify(function(){ return GqlTestTransport.requestedCommands().indexOf(data.update) >= 0 }, 5000)
		let request = GqlTestTransport.parseLastRequest()
		verify(request.parsed, "server-side parser rejected: " + GqlTestTransport.lastRequestBody)
		compare(request.params.input[data.input].id, "proposed-id", "The representation is sent under the proposed element ID")
	}

	// The next new user is an external user once: his document does not make him a member, the following one does
	function test_anExternalUserIsNoMember(){
		let client = createTemporaryObject(clientComp, testCase)
		client.tenantId = "tenant"
		client.nextUserIsExternal = true

		client.userDocumentManager.handleDocumentCreated("external", "User", "", true, "external-id", true, true)
		verify(!client.nextUserIsExternal, "Taken by the new document")
		client.userDocumentManager.handleDocumentCreated("member", "User", "", true, "member-id", true, true)

		let external = createTemporaryObject(client.__userControllerComp, testCase)
		external.documentId = "external"
		external.updateDocumentFromRepresentation()
		tryVerify(function(){ return GqlTestTransport.requestedCommands().indexOf("UpdateUserFromRepresentation") >= 0 }, 5000)
		let request = GqlTestTransport.parseLastRequest()
		verify(request.parsed, "server-side parser rejected: " + GqlTestTransport.lastRequestBody)
		compare(request.params.input.membership, false, "The external user does not join")
		compare(request.params.input.tenantId, "tenant")

		GqlTestTransport.reset()
		let member = createTemporaryObject(client.__userControllerComp, testCase)
		member.documentId = "member"
		member.updateDocumentFromRepresentation()
		tryVerify(function(){ return GqlTestTransport.requestedCommands().indexOf("UpdateUserFromRepresentation") >= 0 }, 5000)
		compare(GqlTestTransport.parseLastRequest().params.input.membership, true, "A user created afterwards joins")

		// A closed document is forgotten
		client.userDocumentManager.documentClosed("external")
		compare(client.__externalUserDocumentIds, [])
	}

	Component {
		id: spyComp

		SignalSpy {
		}
	}

	// A save the server refuses by its status is reported and the editor shows the stored document again
	function test_refusedStatusIsReportedAndReloaded_data(){
		return editors_data()
	}

	function test_refusedStatusIsReportedAndReloaded(data){
		let client = createTemporaryObject(clientComp, testCase)
		let parts = editorParts(client, data.typeId)

		parts.service.handleDocumentOpened("doc", "element-id", data.typeId, "Name", true, false)
		let controller = createTemporaryObject(parts.controllerComp, testCase)
		controller.documentId = "doc"
		let failedSpy = createTemporaryObject(spyComp, testCase, {target: controller, signalName: "updateDocumentFailed"})

		let status = {}
		status[data.update] = {"status": "Failed", "message": "Refused by the server"}
		GqlTestTransport.queueResponse(data.update, JSON.stringify({"data": status}))
		let representation = {}
		representation[data.get] = {"id": "element-id", "name": "Stored"}
		GqlTestTransport.queueResponse(data.get, JSON.stringify({"data": representation}))

		controller.updateDocumentFromRepresentation()

		tryCompare(failedSpy, "count", 1, 5000)
		compare(failedSpy.signalArguments[0][1], "Refused by the server")
		tryVerify(function(){ return controller.representationModel.m_name === "Stored" }, 5000, "The stored document is shown again")

		wait(300)
		let commands = GqlTestTransport.requestedCommands()
		compare(commands.filter(function(command){ return command === data.update }).length, 1, "The refused change is sent once")
		compare(commands.filter(function(command){ return command === data.get }).length, 1, "The document is read again once")
	}

	function test_storedDocumentKeepsTheElementId_data(){
		return editors_data()
	}

	function test_storedDocumentKeepsTheElementId(data){
		let client = createTemporaryObject(clientComp, testCase)
		let parts = editorParts(client, data.typeId)

		parts.service.handleDocumentOpened("doc", "element-id", data.typeId, "Name", true, false)
		let controller = createTemporaryObject(parts.controllerComp, testCase)
		controller.documentId = "doc"

		let representation = {}
		representation[data.get] = {"id": "editor-id", "name": "Name"}
		GqlTestTransport.queueResponse(data.get, JSON.stringify({"data": representation}))

		controller.updateRepresentationFromDocument()

		tryVerify(function(){ return controller.representationModel.m_name === "Name" }, 5000, "The representation is read")
		compare(controller.representationModel.m_id, "element-id", "An object stored under another UUID is shown under its element ID")
	}
}
