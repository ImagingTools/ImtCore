import QtQuick 2.12
import QtTest 1.12
import imtgui 1.0
import imtcontrols 1.0
import imtguigql 1.0
import imtauthgui 1.0
import imtqmltest 1.0

TestCase {
	id: testCase

	name: "TenantRepresentationController"
	when: windowShown

	Component {
		id: controllerComp

		TenantRepresentationController {
			collectionId: "Tenants"
		}
	}

	Component {
		id: spyComp

		SignalSpy {
		}
	}

	Component {
		id: serviceComp

		GqlBasedCollectionDocumentService {
			property var calls: []

			saveDocumentOverride: function(documentId, documentName){
				calls.push(["save", documentId])
			}
		}
	}

	Component {
		id: viewComp

		ViewBase {
			width: 10
			height: 10

			commandsController: CommandsController {}
		}
	}

	function init(){
		GqlTestTransport.reset()
	}

	function createController(){
		let controller = createTemporaryObject(controllerComp, testCase)
		controller.documentId = "doc"
		controller.representationModel.m_name = "Typed"

		return controller
	}

	function requestCount(commandId){
		let commands = GqlTestTransport.requestedCommands()
		let count = 0
		for (let i = 0; i < commands.length; i++){
			if (commands[i] === commandId){
				count++
			}
		}

		return count
	}

	function storedRepresentation(){
		return JSON.stringify({"data": {"GetTenantRepresentation": {"id": "tenant-id", "name": "Stored"}}})
	}

	// A refused save reports the reason of the server and shows the organization as stored
	function test_refusedUpdateIsReportedAndReloaded_data(){
		return [
			{
				tag: "error",
				response: {"errors": [{"message": "Permission '/SensorManagement/Bind' is not available to the parent organization", "extensions": {"type": "Warning"}}]},
				message: "Permission '/SensorManagement/Bind' is not available to the parent organization"
			},
			{
				tag: "status with message",
				response: {"data": {"UpdateTenantFromRepresentation": {"status": "Failed", "message": "Organization name must be unique"}}},
				message: "Organization name must be unique"
			},
			{
				tag: "status without message",
				response: {"data": {"UpdateTenantFromRepresentation": {"status": "InvalidDocumentId"}}},
				message: "The organization could not be saved"
			}
		]
	}

	function test_refusedUpdateIsReportedAndReloaded(data){
		let controller = createController()
		let failedSpy = createTemporaryObject(spyComp, testCase, {target: controller, signalName: "updateDocumentFailed"})
		let updatedSpy = createTemporaryObject(spyComp, testCase, {target: controller, signalName: "documentUpdated"})

		GqlTestTransport.queueResponse("UpdateTenantFromRepresentation", JSON.stringify(data.response))
		GqlTestTransport.queueResponse("GetTenantRepresentation", storedRepresentation())

		controller.updateDocumentFromRepresentation()

		tryCompare(failedSpy, "count", 1, 5000)
		compare(failedSpy.signalArguments[0][0], "doc")
		compare(failedSpy.signalArguments[0][1], data.message)
		compare(updatedSpy.count, 0, "A refused save is no saved document")

		tryVerify(function(){ return controller.representationModel.m_name === "Stored" }, 5000, "The editor shows the stored organization again")

		// Reading the stored organization again sends nothing more
		wait(300)
		compare(requestCount("UpdateTenantFromRepresentation"), 1, "The refused change is sent once")
		compare(requestCount("GetTenantRepresentation"), 1, "The organization is read again once")
		compare(failedSpy.count, 1)
	}

	// The editor of a new organization shows its parent and limits the scope to the parent's before the first save
	function test_newOrganizationReadsItsParent(){
		let controller = createController()
		verify(controller.requestRepresentationOnCreate, "A new organization reads its representation")

		GqlTestTransport.queueResponse("GetTenantRepresentation", JSON.stringify({"data": {"GetTenantRepresentation": {
			"id": "", "name": "", "isActive": true, "parentTenantId": "parent-id",
			"canEditTenantPermissions": true, "parentTenantPermissions": ["/Sensors/View", "/Sensors/Edit"]}}}))

		controller.updateRepresentationFromDocument()

		tryVerify(function(){ return controller.representationModel.m_parentTenantId === "parent-id" }, 5000)
		compare(controller.representationModel.m_parentTenantPermissions.length, 2)
		compare(String(controller.representationModel.m_parentTenantPermissions[0]), "/Sensors/View")

		wait(300)
		compare(requestCount("GetTenantRepresentation"), 1, "The new organization is read once")
		compare(requestCount("UpdateTenantFromRepresentation"), 0, "Reading it sends no change")
	}

	function test_savedUpdateIsNotReloaded(){
		let controller = createController()
		let failedSpy = createTemporaryObject(spyComp, testCase, {target: controller, signalName: "updateDocumentFailed"})
		let updatedSpy = createTemporaryObject(spyComp, testCase, {target: controller, signalName: "documentUpdated"})

		GqlTestTransport.queueResponse("UpdateTenantFromRepresentation", JSON.stringify({"data": {"UpdateTenantFromRepresentation": {"status": "Success"}}}))

		controller.updateDocumentFromRepresentation()

		tryCompare(updatedSpy, "count", 1, 5000)
		compare(failedSpy.count, 0)
		compare(GqlTestTransport.requestedCommands().indexOf("GetTenantRepresentation"), -1, "A saved organization is not read again")
		compare(requestCount("UpdateTenantFromRepresentation"), 1, "The change is sent once")
		compare(controller.representationModel.m_name, "Typed")
	}

	// The organization is saved only after the server has taken the last change: a change still on its way when a new
	// organization is saved reaches the server after the save, which refuses it, and the change is lost
	function test_theSaveWaitsForTheChangeOnItsWay(){
		let service = createTemporaryObject(serviceComp, testCase)
		service.registerDocumentViewData("Tenant", "TenantView", viewComp, controllerComp)
		service.handleDocumentOpened("doc", "", "Tenant", "", true, true)

		GqlTestTransport.queueResponse("GetTenantRepresentation", storedRepresentation())
		let view = createTemporaryObject(viewComp, testCase.parent)
		service.onViewInstanceCreated("doc", view, "TenantView")
		service.setDocumentIsLoading("doc", false)

		let index = service.getDocumentIndexByDocumentId("doc")
		let controller = service.__internal.openedDocuments[index].documentDecorator.registeredRepresentation[0]
		tryVerify(function(){ return controller.representationModel.m_name === "Stored" }, 5000)

		let updatedSpy = createTemporaryObject(spyComp, testCase, {target: controller, signalName: "documentUpdated"})
		// The save commits the form once more: both changes are answered
		let saved = JSON.stringify({"data": {"UpdateTenantFromRepresentation": {"status": "Success"}}})
		GqlTestTransport.queueResponse("UpdateTenantFromRepresentation", saved)
		GqlTestTransport.queueResponse("UpdateTenantFromRepresentation", saved)
		controller.representationModel.m_description = "Typed description"
		controller.updateDocumentFromRepresentation()
		service.saveDocument("doc", "")

		compare(service.calls, [], "The save is not sent while the change is on its way")
		tryCompare(updatedSpy, "count", requestCount("UpdateTenantFromRepresentation"), 5000)
		tryCompare(service.calls, "length", 1, 5000)
		compare(service.calls[0], ["save", "doc"])
	}

	// The organization is read without its members and invitations, which the members page reads a portion at a time
	function test_theOrganizationIsReadWithoutItsMembers(){
		let controller = createController()
		GqlTestTransport.queueResponse("GetTenantRepresentation", storedRepresentation())

		controller.updateRepresentationFromDocument()

		tryVerify(function(){ return controller.representationModel.m_name === "Stored" }, 5000)
		let request = GqlTestTransport.parseRequest(GqlTestTransport.requests()[0].body)
		verify(request.parsed, "server-side parser rejected the request")
		compare(request.commandId, "GetTenantRepresentation")
		verify(request.fields.members === undefined, "No members are asked")
		verify(request.fields.pendingInvitations === undefined, "No invitations are asked")
		verify(request.fields.name === true)
		verify(request.fields.ownerId === true)
		verify(request.fields.currentUserOrganizationPermissions === true)
		verify(request.fields.parentTenantPermissions === true)
		compare(Object.keys(request.fields).length, controller.tenantFieldIds.length)
	}

	// A save of the organization carries no members, so the server leaves them as they are
	function test_theSavedOrganizationCarriesNoMembers(){
		let controller = createController()
		GqlTestTransport.queueResponse("UpdateTenantFromRepresentation", JSON.stringify({"data": {"UpdateTenantFromRepresentation": {"status": "Success"}}}))

		controller.updateDocumentFromRepresentation()

		tryCompare(GqlTestTransport, "requestCount", 1, 5000)
		let request = GqlTestTransport.parseLastRequest()
		verify(request.parsed, "server-side parser rejected the request")
		verify(request.params.input.tenant !== undefined)
		compare(request.params.input.tenant.name, "Typed")
		verify(request.params.input.tenant.members === undefined, "No members are sent")
		verify(request.params.input.tenant.pendingInvitations === undefined, "No invitations are sent")
	}
}
