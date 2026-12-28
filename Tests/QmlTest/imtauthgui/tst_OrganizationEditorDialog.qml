import QtQuick 2.12
import QtTest 1.12
import Acf 1.0
import imtcontrols 1.0
import imtgui 1.0
import imtauthgui 1.0
import imtqmltest 1.0

TestCase {
	id: testCase

	name: "OrganizationEditorDialog"
	when: windowShown

	// The transport of the dialog: it answers the leave and the removal at once, as told
	Component {
		id: apiClientComp

		TenantManagementApiClient {
			property var calls: []
			property string errorText: ""

			function leaveOrganization(tenantId, callback) {
				calls = calls.concat(["leave:" + tenantId])
				callback(errorText)
			}

			function removeOrganization(tenantId, callback) {
				calls = calls.concat(["remove:" + tenantId])
				callback(errorText)
			}
		}
	}

	Component {
		id: contractsClientComp

		ContractsApiClient {}
	}

	Component {
		id: dialogComp

		OrganizationEditorDialog {}
	}

	Component {
		id: spyComp

		SignalSpy {}
	}

	property string previousTenantId: ""

	Component {
		id: dialogViewComp

		DialogManagerView {
			width: 1000
			height: 800
		}
	}

	Component {
		id: dialogDecoratorComp

		DialogDecorator {}
	}

	Component {
		id: buttonDecoratorComp

		ButtonDecorator {}
	}

	property var previousDialogDecorator: null
	property var previousButtonDecorator: null

	function init(){
		previousDialogDecorator = Style.dialogDecorator
		previousButtonDecorator = Style.buttonDecorator
		Style.dialogDecorator = dialogDecoratorComp
		Style.buttonDecorator = buttonDecoratorComp
		// The dialogs are shown by a manager view, as in the application
		createTemporaryObject(dialogViewComp, testCase.parent)
		GqlTestTransport.reset()
		previousTenantId = AuthorizationController.currentTenantId
		AuthorizationController.currentTenantId = "tenant-id"
	}

	function cleanup(){
		while (ModalDialogManager.count > 0)
			ModalDialogManager.closeDialog()
		AuthorizationController.currentTenantId = previousTenantId
		Style.dialogDecorator = previousDialogDecorator
		Style.buttonDecorator = previousButtonDecorator
	}

	function openDialog(parameters){
		let apiClient = createTemporaryObject(apiClientComp, testCase)
		let params = {"apiClient": apiClient, "contractsApiClient": createTemporaryObject(contractsClientComp, testCase)}
		for (let key in parameters)
			params[key] = parameters[key]
		ModalDialogManager.openDialog(dialogComp, params)
		tryVerify(function(){ return ModalDialogManager.topItem !== null && ModalDialogManager.topItem.objectName === "OrganizationEditorDialog" }, 3000)
		let dialog = ModalDialogManager.topItem
		tryVerify(function(){ return dialog.__shell !== null }, 3000, "The editor shell is built")
		return dialog
	}

	// The current organization is opened as it is; an empty one is created
	function test_theDialogEditsTheOrganizationItIsGiven(){
		let dialog = openDialog({"tenantId": "tenant-id", "tenantName": "Alpha", "relationScope": "Member"})
		compare(dialog.title, "Alpha")
		compare(dialog.__shell.objectTypeId, "Tenant")
		compare(dialog.__shell.objectId, "tenant-id")
		verify(!dialog.__shell.createNew)
		ModalDialogManager.closeDialog()

		dialog = openDialog({"tenantId": ""})
		verify(dialog.__shell.createNew, "No organization: a new one")
		verify(dialog.__shell.generateNewId)
		verify(dialog.title !== "")
	}

	// Another member renames the organization: the message names it, nothing is read again
	function test_theTitleFollowsTheName(){
		let dialog = openDialog({"tenantId": "tenant-id", "tenantName": "Alpha", "relationScope": "Member"})
		let previousName = AuthorizationController.currentTenantName
		let message = function(values){
			return {"containsKey": function(key){ return key in values }, "getData": function(key){ return values[key] }}
		}

		AuthorizationController.__organizationMembersSubscription.messageReceived(message({"tenantId": "tenant-id", "tenantName": "Alpha Works"}))
		compare(dialog.title, "Alpha Works")
		compare(AuthorizationController.currentTenantName, "Alpha Works")

		AuthorizationController.__organizationMembersSubscription.messageReceived(message({"tenantId": "tenant-id"}))
		compare(dialog.title, "Alpha Works", "A change of the members has no name")
		AuthorizationController.currentTenantName = previousName
	}

	// A member leaves, the owner removes; a new organization offers neither
	function test_leaveAndRemoveFollowTheRelation_data(){
		return [
			{"tag": "member", "tenantId": "tenant-id", "scope": "Member", "leave": true, "remove": false},
			{"tag": "owner", "tenantId": "tenant-id", "scope": "Owner", "leave": false, "remove": true},
			{"tag": "creator", "tenantId": "tenant-id", "scope": "Creator", "leave": false, "remove": false},
			{"tag": "unknown", "tenantId": "tenant-id", "scope": "", "leave": false, "remove": false},
			{"tag": "new", "tenantId": "", "scope": "Owner", "leave": false, "remove": false}
		]
	}

	function test_leaveAndRemoveFollowTheRelation(data){
		let dialog = openDialog({"tenantId": data.tenantId, "relationScope": data.scope})
		// The profile shows what the dialog allows, under Dangerous actions
		compare(dialog.canLeave(), data.leave)
		compare(dialog.canRemove(), data.remove)

		dialog.leave()
		dialog.remove()
		let expected = []
		if (data.leave)
			expected.push("leave:tenant-id")
		if (data.remove)
			expected.push("remove:tenant-id")
		compare(dialog.apiClient.calls, expected, "Nothing is asked of the server that the user may not do")
	}

	// Leaving and removing are asked first; the answer No asks nothing of the server
	function test_leavingIsConfirmed_data(){
		return [
			{"tag": "leave", "scope": "Member", "action": "confirmLeave"},
			{"tag": "remove", "scope": "Owner", "action": "confirmRemove"}
		]
	}

	function test_leavingIsConfirmed(data){
		let dialog = openDialog({"tenantId": "tenant-id", "relationScope": data.scope})
		dialog[data.action]()
		tryVerify(function(){ return ModalDialogManager.topItem !== dialog }, 3000, "The question is asked")
		let question = ModalDialogManager.topItem
		verify(question.message !== "", "The question says what happens")
		question.finished(Enums.no)
		tryCompare(ModalDialogManager, "count", 1, 3000, "No keeps the dialog")
		compare(dialog.apiClient.calls, [], "No: nothing is asked of the server")
	}

	// Done, the dialog says so and closes; refused, it stays with the reason
	function test_leavingClosesTheDialog_data(){
		return [
			{"tag": "leave", "scope": "Member", "action": "leave"},
			{"tag": "remove", "scope": "Owner", "action": "remove"}
		]
	}

	function test_leavingClosesTheDialog(data){
		let dialog = openDialog({"tenantId": "tenant-id", "relationScope": data.scope})
		let spy = createTemporaryObject(spyComp, testCase, {"target": dialog, "signalName": "organizationLeft"})
		dialog.apiClient.errorText = "Refused"
		dialog[data.action]()
		compare(spy.count, 0)
		compare(ModalDialogManager.topItem, dialog, "A refusal keeps the dialog")
		verify(!dialog.__busy, "The user may try again")
		compare(AuthorizationController.organizationClosedByUser, "", "Refused, the organization stays")

		dialog.apiClient.errorText = ""
		dialog[data.action]()
		compare(spy.count, 1)
		compare(spy.signalArguments[0][0], "tenant-id")
		compare(AuthorizationController.organizationClosedByUser, "tenant-id", "Its notification is not told again")
		AuthorizationController.setOrganizationClosedByUser("")
		tryCompare(ModalDialogManager, "count", 0, 3000)
	}

	// The editor asked about its unsaved changes: the dialog waits for the answer and stays when they are kept
	Component {
		id: fakeShellComp

		Item {
			property alias shellView: fakeShellView

			Item {
				id: fakeShellView

				property var pendingCallback: null

				function requestClose(callback){
					fakeShellView.pendingCallback = callback
				}
			}
		}
	}

	function test_theCloseAsksTheEditor(){
		let dialog = openDialog({"tenantId": "tenant-id", "relationScope": "Member"})
		let fakeShell = createTemporaryObject(fakeShellComp, testCase)
		dialog.__shell = fakeShell

		dialog.finished(Enums.cancel)
		verify(fakeShell.shellView.pendingCallback !== null, "The editor is asked")
		compare(ModalDialogManager.topItem, dialog, "The dialog waits for the answer")
		fakeShell.shellView.pendingCallback(false)
		wait(50)
		compare(ModalDialogManager.topItem, dialog, "The changes are kept: the dialog stays")

		fakeShell.shellView.pendingCallback = null
		dialog.finished(Enums.cancel)
		fakeShell.shellView.pendingCallback(true)
		tryCompare(ModalDialogManager, "count", 0, 3000)
	}

	// The editors of the sections (a member, a role, a group) hold documents of their own
	Component {
		id: fakeEditorComp

		Item {
			id: fakeEditor

			property bool isNewTenant: false
			property bool unsaved: true
			property var pendingCallback: null

			function requestLeave(callback){
				fakeEditor.pendingCallback = callback
			}

			function hasUnsavedEditors(){
				return fakeEditor.unsaved
			}
		}
	}

	function test_theCloseAsksTheEditorsOfTheSectionsFirst(){
		let dialog = openDialog({"tenantId": "tenant-id", "relationScope": "Member"})
		let fakeShell = createTemporaryObject(fakeShellComp, testCase)
		let fakeEditor = createTemporaryObject(fakeEditorComp, testCase)
		dialog.__shell = fakeShell
		dialog.__editor = fakeEditor

		dialog.finished(Enums.cancel)
		verify(fakeEditor.pendingCallback !== null, "The editors of the sections are asked")
		compare(fakeShell.shellView.pendingCallback, null, "The organization is not closed before the answer")
		fakeEditor.pendingCallback(false)
		wait(50)
		compare(ModalDialogManager.topItem, dialog, "The changes are kept: the dialog stays")
		compare(fakeShell.shellView.pendingCallback, null)

		dialog.finished(Enums.cancel)
		fakeEditor.pendingCallback(true)
		verify(fakeShell.shellView.pendingCallback !== null, "Then the organization is closed")
		fakeShell.shellView.pendingCallback(true)
		tryCompare(ModalDialogManager, "count", 0, 3000)
	}

	function test_unsavedEditorsOfTheSectionsBlockTheImplicitSwitch(){
		let dialog = openDialog({"tenantId": "tenant-id", "relationScope": "Member"})
		let fakeEditor = createTemporaryObject(fakeEditorComp, testCase)
		dialog.__editor = fakeEditor

		let request = {"blocked": false}
		AuthorizationController.checkImplicitTenantSwitch(request)
		verify(request.blocked, "An unsaved member, role or group is not lost by the switch")

		fakeEditor.unsaved = false
		request = {"blocked": false}
		AuthorizationController.checkImplicitTenantSwitch(request)
		verify(!request.blocked)
	}

	// A dialog opened to create an organization is done with its first save, even when the editor already
	// read the stored organization; the save reported again creates nothing more
	function test_theFirstSaveOfANewOrganizationClosesTheDialog(){
		let dialog = openDialog({"tenantId": "", "relationScope": ""})
		let spy = createTemporaryObject(spyComp, testCase, {"target": dialog, "signalName": "organizationCreated"})
		dialog.documentSaved("", "Alpha", true)
		compare(spy.count, 0, "No organization without its ID")

		dialog.documentSaved("new-id", "Alpha", true)
		dialog.documentSaved("new-id", "Alpha", true)
		compare(spy.count, 1)
		compare(spy.signalArguments[0][0], "new-id")
		compare(spy.signalArguments[0][1], "Alpha")
		tryCompare(ModalDialogManager, "count", 0, 3000)
	}

	// A blocked controller sends no read: the created organization is read only from inside it
	function test_aBlockedTenantControllerDoesNotReadTheOrganization(){
		let controller = createTemporaryObject(tenantControllerComp, testCase, {"collectionId": "Tenants", "documentId": "document-id"})
		GqlTestTransport.reset()
		controller.isReadBlocked = true
		controller.updateRepresentationFromDocument()
		compare(GqlTestTransport.requestedCommands().filter(function(command){ return command === "GetTenantRepresentation" }).length, 0)

		controller.isReadBlocked = false
		controller.updateRepresentationFromDocument()
		compare(GqlTestTransport.requestedCommands().filter(function(command){ return command === "GetTenantRepresentation" }).length, 1)
	}

	Component {
		id: tenantControllerComp

		TenantRepresentationController {}
	}

	// The organization worked in stays open after its save
	function test_theSaveOfTheCurrentOrganizationKeepsTheDialog(){
		let dialog = openDialog({"tenantId": "tenant-id", "relationScope": "Owner"})
		let spy = createTemporaryObject(spyComp, testCase, {"target": dialog, "signalName": "organizationCreated"})
		dialog.documentSaved("tenant-id", "Alpha", true)
		compare(spy.count, 0)
		compare(ModalDialogManager.topItem, dialog)
	}

	// Switched off by the user: the session leaves the organization, nobody works in an inactive one
	function test_theDeactivatedCurrentOrganizationIsLeft(){
		let previousTenantId = AuthorizationController.currentTenantId
		AuthorizationController.currentTenantId = "tenant-id"
		let dialog = openDialog({"tenantId": "tenant-id", "relationScope": "Owner"})
		GqlTestTransport.reset()
		dialog.documentSaved("tenant-id", "Alpha", false)
		let commands = GqlTestTransport.requestedCommands()
		let isLeaving = AuthorizationController.__tenantRemovalSwitchInProgress
		AuthorizationController.__tenantRemovalSwitchInProgress = false
		AuthorizationController.__refreshInProgress = false
		AuthorizationController.currentTenantId = previousTenantId
		verify(isLeaving)
		compare(commands, ["RefreshToken"], "The session goes on without the organization")
	}

	// The dialog manager gives the parameters after building the dialog: the editor opens the organization it
	// is given, not a new one
	function test_theEditorWaitsForTheParameters(){
		let apiClient = createTemporaryObject(apiClientComp, testCase)
		let dialog = createTemporaryObject(dialogComp, testCase, {"apiClient": apiClient, "contractsApiClient": createTemporaryObject(contractsClientComp, testCase), "width": 1000, "height": 800})
		wait(50)
		compare(dialog.__shell, null, "No editor before the dialog is started")

		dialog.tenantId = "tenant-id"
		dialog.relationScope = "Owner"
		dialog.started()
		tryVerify(function(){ return dialog.__shell !== null }, 3000, "The editor is built once started")
		compare(dialog.__shell.createNew, false, "The organization is opened, not created")
		compare(dialog.__shell.objectId, "tenant-id")
	}

	// Without an editor it closes at once
	function test_theCloseWithoutAnEditor(){
		let dialog = openDialog({"tenantId": "tenant-id", "relationScope": "Member"})
		dialog.finished(Enums.cancel)
		tryCompare(ModalDialogManager, "count", 0, 3000)
	}

	// Another organization is worked in: the dialog of the former one closes; the same one keeps it
	// A dialog that ends closes itself, not the one above it
	function test_aDialogBelowClosesItself(){
		let below = openDialog({"tenantId": "tenant-id", "tenantName": "Below", "relationScope": "Member"})
		ModalDialogManager.showConfirmationDialog("Above", "", undefined, true)
		tryCompare(ModalDialogManager, "count", 2)
		let above = ModalDialogManager.topItem
		verify(above !== below)

		below.notClosingButtons = 0
		below.__closing = true
		below.finished(Enums.cancel)
		tryCompare(ModalDialogManager, "count", 1)
		compare(above.title, "Above")
		above.finished(Enums.no)
		tryCompare(ModalDialogManager, "count", 0)
	}

	// The organization was closed in another browser: the dialogs opened from its editor go with it
	function test_theDialogsAboveGoWithTheEditor(){
		let dialog = openDialog({"tenantId": "tenant-id", "relationScope": "Member"})
		ModalDialogManager.showConfirmationDialog("Above", "", undefined, true)
		tryCompare(ModalDialogManager, "count", 2)
		dialog.closeNow()
		tryCompare(ModalDialogManager, "count", 0)
	}

	function test_aSwitchClosesTheDialog(){
		let dialog = openDialog({"tenantId": "tenant-id", "relationScope": "Member"})
		AuthorizationController.tenantSelected("tenant-id")
		compare(ModalDialogManager.topItem, dialog)

		AuthorizationController.tenantSelected("other-id")
		tryCompare(ModalDialogManager, "count", 0, 3000)
	}
}
