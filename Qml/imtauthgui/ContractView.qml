// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcontrols 1.0
import imtcolgui 1.0
import imtauthgui 1.0

/**
 * ContractView
 *
 * The card of a contract seen by one of its parties. The steps the organization can take are the commands
 * of the type "Contract" in the commands panel, shown by the state of the contract; under them the state and
 * what to do next. The parts of the contract are the pages of a MultiPageView: the terms, the period,
 * the parties, the links, the permissions, the references, the documents, the internal data and the journal.
 *
 * The view keeps the working copy of the terms (draft and the lists). A form page shows it in updateGui()
 * and writes it back in updateModel(); a list page shows its list as a table and changes it through the view.
 * The initiator edits the terms until the contract is concluded; every change asks the parties again.
 */
ViewBase {
	id: contractView

	contentColor: Style.baseColor
	commandsControllerComp: contractView.contractsApiClient ? contractView.contractsApiClient.contractCommandsControllerComp : null

	property string tenantId: ""
	property string tenantName: ""
	// Empty for a new contract
	property string contractId: ""
	// ContractsApiClient
	property var contractsApiClient: null
	// TenantManagementApiClient: the permission scope and the groups of the organization
	property var tenantApiClient: null
	property var stateManager: null

	property string title: ""

	property var contract: null
	property var privateInfo: null

	// The working copy of the terms: the fields of ContractDraftInput but the lists
	property var draft: ({})
	// The working copy of the internal data of the organization
	property var parties: []
	property var links: []
	property var references: []

	property string __currentId: contractView.contractId
	property bool __busy: false
	property int __loadGeneration: 0
	property bool __resyncAfterReconnect: false
	// Why the contract could not be read, empty while it is read
	property string __readError: ""

	// The working copy differs from the contract it was filled from
	property bool isDirty: false
	// The revision the working copy was filled from: a save sends it, so a change made meanwhile is refused
	property int __baseRevision: 0
	property string __baseline: ""
	property bool __rebaseline: false
	// The next contract read replaces the working copy, edited or not: after the own save
	property bool __replacesEdits: false
	// The user whose change was read last
	property string lastChangedBy: ""
	property bool __changeNoticePending: false

	// A command runs: the steps wait for its answer
	readonly property bool isBusy: contractView.__busy
	readonly property bool isNew: contractView.__currentId === ""
	readonly property string contractState: contractView.contract ? (contractView.contract.state || "Draft") : "Draft"
	readonly property bool isInitiator: contractView.isNew || (contractView.contract !== null && contractView.contract.initiatorTenantId === contractView.tenantId)
	readonly property bool isSubmitted: contractView.contract !== null && !!contractView.contract.submittedAt
	readonly property bool isNegotiated: contractView.contractState === "Negotiation" || contractView.contractState === "Signing"
	readonly property bool isOfferStuck: contractView.contractState === "Rejected"
	readonly property bool isConcluded: contractView.contractState === "Signed" || contractView.contractState === "Active"
	readonly property bool isClosed: contractView.contract !== null && (!!contractView.contract.signedAt || !!contractView.contract.cancelledAt)
	readonly property var myParty: contractView.__findParty(contractView.contract ? contractView.contract.parties : [], contractView.tenantId)
	readonly property string myPartyState: contractView.myParty ? (contractView.myParty.state || "") : ""
	readonly property bool myPartyBound: contractView.myParty ? contractView.myParty.isBound === true : false

	// Each right is read by its name: a right read by a variable name is not followed when it changes
	readonly property bool __canAct: !contractView.isMemberView && !!contractView.stateManager && !(contractView.contract && contractView.contract.isReadOnly)
	readonly property bool canEdit: contractView.__canAct && contractView.stateManager.canEditContracts === true
	readonly property bool canApprove: contractView.__canAct && contractView.stateManager.canApproveContracts === true
	readonly property bool canSign: contractView.__canAct && contractView.stateManager.canSignContracts === true
	readonly property bool canGive: contractView.__canAct && contractView.stateManager.canGiveContractPermissions === true
	readonly property bool canDistribute: contractView.__canAct && contractView.stateManager.canDistributeContractPermissions === true
	readonly property string responsibleUserId: contractView.privateInfo ? (contractView.privateInfo.responsibleUserId || "") : ""

	// The name of the responsible person, read by its ID; its ID when it is no member any more
	property string responsibleUserName: ""
	property bool isResponsibleReadFailed: false
	property int __responsibleGeneration: 0

	// A contract of the organization with its own groups or a list of users: the server links them, the users accept its terms
	readonly property bool isInternal: contractView.__hasPeopleParty(contractView.parties)
	// The contract has a list of users: the organization chooses them on the page of the list, not in the terms
	readonly property bool hasAudience: contractView.__hasPartyKind(contractView.parties, "Audience")
	// The organization changes the list of its contract until the contract is over, also after it was signed
	readonly property bool canEditAudience: contractView.canEdit && contractView.isInitiator && contractView.contract !== null
		&& ["Rejected", "Cancelled", "Expired", "Terminated", "Superseded"].indexOf(contractView.contractState) < 0
	// The organization contracts with partners: then no group is a party
	readonly property bool hasPartners: !contractView.isInternal && contractView.parties.length > 1
	// The answer of the user as a member of a group of the contract; empty when the user is none
	readonly property string memberState: contractView.contract ? (contractView.contract.memberState || "") : ""
	// A member without the right to see the contracts sees the terms and answers them only
	readonly property bool isMemberView: !contractView.isNew && !(contractView.stateManager && contractView.stateManager.canViewContracts === true)
	readonly property bool canViewMembers: contractView.contract !== null && contractView.contract.isInternal === true && contractView.isInitiator
		&& contractView.stateManager !== null && contractView.stateManager.canViewContracts === true && contractView.stateManager.canViewOrganizationGroups === true

	readonly property bool isEditable: contractView.canEdit && contractView.isInitiator && !contractView.isClosed
	// Another user changed the terms while this one edits them: the edits cannot be saved
	readonly property bool hasConflict: contractView.isDirty && contractView.contract !== null && (contractView.contract.revision || 0) > contractView.__baseRevision
	// A new contract is saved to see what it lacks; a stored one when it was changed
	readonly property bool canSave: contractView.isEditable && !contractView.__busy && !contractView.hasConflict
		&& (contractView.isNew || contractView.isDirty)

	signal closeRequested()

	function openResponsiblePage() {
		var index = multiPageView.getIndexById("Responsible")
		if (index >= 0)
			multiPageView.activatePage(index)
	}

	function setResponsibleUser(userId) {
		if (!contractView.privateInfo || !contractView.canEdit || contractView.__busy || userId === contractView.responsibleUserId)
			return
		contractView.__busy = true
		contractView.contractsApiClient.setPrivateInfo(contractView.tenantId, contractView.__currentId, {"responsibleUserId": userId})
	}

	onResponsibleUserIdChanged: contractView.__readResponsibleName()
	onTenantApiClientChanged: contractView.__readResponsibleName()
	onTenantIdChanged: contractView.__readResponsibleName()

	// One member is read, whatever the size of the organization; the answer to a former question is dropped
	function __readResponsibleName() {
		var generation = ++contractView.__responsibleGeneration
		var userId = contractView.responsibleUserId
		contractView.responsibleUserName = ""
		contractView.isResponsibleReadFailed = false
		if (userId === "" || contractView.tenantId === "" || !contractView.tenantApiClient)
			return
		var request = {"text": "", "membersOnly": true, "userIds": [userId], "offset": 0, "count": 1}
		contractView.tenantApiClient.fetchOrganizationMemberPage(contractView.tenantId, request, function(data, errorText) {
			if (!contractView || generation !== contractView.__responsibleGeneration)
				return
			// Refused or failed: the ID is not passed for a name
			if (!data) {
				contractView.isResponsibleReadFailed = true
				return
			}
			contractView.responsibleUserName = data.rows.length > 0 ? (data.rows[0].userName || userId) : userId
		})
	}

	// The party of the stored contract
	function contractParty(tenantId) {
		return contractView.__findParty(contractView.contract ? contractView.contract.parties : [], tenantId)
	}

	function __findParty(parties, tenantId) {
		var list = parties || []
		for (var i = 0; i < list.length; i++) {
			if (list[i].tenantId === tenantId)
				return list[i]
		}
		return null
	}

	function __hasPartyKind(parties, kind) {
		for (var i = 0; i < parties.length; i++) {
			if (parties[i].kind === kind)
				return true
		}
		return false
	}

	// The groups of the organization and its list of users agree by the answers of their users
	function __hasPeopleParty(parties) {
		return contractView.__hasPartyKind(parties, "Group") || contractView.__hasPartyKind(parties, "Audience")
	}

	function partyName(tenantId) {
		var party = contractView.__findParty(contractView.parties, tenantId)
		return party ? (party.tenantName || tenantId) : tenantId
	}

	function __copy(object) {
		var result = {}
		for (var key in object)
			result[key] = object[key]
		return result
	}

	// Called by the dialog once its parameters are set
	function start() {
		if (!contractView.contractsApiClient)
			return
		// The API client came after the base view was completed
		if (!contractView.commandsController && contractView.commandsControllerComp) {
			contractView.commandsController = contractView.commandsControllerComp.createObject(contractView)
			contractView.commandsController.view = contractView
			contractView.requestCommands()
		}
		// The catalogs serve the editing of the organization, not a member
		if (!contractView.isMemberView) {
			contractView.contractsApiClient.fetchPartyRoles(contractView.tenantId, false)
			contractView.contractsApiClient.fetchContractTypes(contractView.tenantId, false)
		}
		if (contractView.isNew)
			contractView.__fillNew()
		else
			contractView.__load()
	}

	onIsNewChanged: {
		multiPageView.updatePages()
		commandsTimer.restart()
	}

	onContractChanged: {
		multiPageView.updatePages()
		commandsTimer.restart()
	}

	onIsMemberViewChanged: {
		// Invalidate outstanding manager reads before anything can repopulate the card.
		contractView.__loadGeneration++
		if (contractView.isMemberView) {
			multiPageView.activatePage(0)
			contractView.privateInfo = null
			contractView.contract = null
			contractView.title = qsTr("Contract")
			contractView.draft = ({})
			contractView.parties = []
			contractView.links = []
			contractView.references = []
			contractView.__baseRevision = 0
			contractView.__rebaseline = true
			contractView.isDirty = false
			contractView.__updatePagesGui()
		}
		multiPageView.updatePages()
		commandsTimer.restart()
		contractView.__load()
	}

	onIsInternalChanged: {
		multiPageView.updatePages()
	}

	// The rights of the organization may arrive after the contract
	onCanViewMembersChanged: {
		multiPageView.updatePages()
	}

	onIsBusyChanged: {
		commandsTimer.restart()
	}

	onCommandsControllerChanged: {
		contractView.updateCommands()
	}

	// The server sends the commands of the present rights: the state of the contract decides which of them are shown
	Connections {
		target: contractView.commandsController
		function onCommandsReceived(typeId, commands) {
			commandsTimer.restart()
		}
	}

	onDraftChanged: {
		contractView.markChanged()
	}

	onPartiesChanged: {
		contractView.markChanged()
	}

	onLinksChanged: {
		contractView.markChanged()
	}

	onReferencesChanged: {
		contractView.markChanged()
	}

	// A page or a list of the working copy changed: compared once the bindings are updated
	function markChanged() {
		dirtyTimer.restart()
	}

	Timer {
		id: dirtyTimer

		interval: 0
		repeat: false

		onTriggered: {
			contractView.__checkDirty()
		}
	}

	// The working copy as the pages show it, against the copy it was filled from
	function __checkDirty() {
		if (!contractView.isEditable) {
			contractView.isDirty = false
			return
		}
		contractView.__updateFromPages()
		var state = JSON.stringify(contractView.__buildDraft())
		if (contractView.__rebaseline) {
			contractView.__baseline = state
			contractView.__rebaseline = false
		}
		contractView.isDirty = state !== contractView.__baseline
	}

	// The edits are dropped and the stored contract is shown
	function discardChanges() {
		contractView.isDirty = false
		contractView.__fill()
	}

	// The commands are updated after the bindings of the contract have been updated
	Timer {
		id: commandsTimer

		interval: 0
		repeat: false

		onTriggered: {
			contractView.updateCommands()
		}
	}

	// --- The commands ---

	// The commands shown by the last update: the panel hides when there are none
	property int __shownCommands: 0

	function __setCommand(commandId, isVisible) {
		if (isVisible)
			contractView.__shownCommands++
		contractView.commandsController.setCommandVisible(commandId, isVisible)
		contractView.commandsController.setCommandIsEnabled(commandId, !contractView.__busy)
	}

	function updateCommands() {
		if (!contractView.commandsController)
			return
		contractView.__shownCommands = 0
		var view = contractView
		var party = view.myParty
		var isSigned = view.contract !== null && !!view.contract.signedAt
		// A party answers until it has signed or declined
		var isAnswering = view.myPartyState === "Reviewing" || view.myPartyState === "Approved"
		// Save is a button of the dialog; Ctrl+S still saves
		view.__setCommand("Save", false)
		view.__setCommand("Submit", view.isEditable && !view.isNew && !view.isSubmitted)
		view.__setCommand("RemoveDraft", view.isEditable && !view.isNew && !view.isSubmitted)
		// A refused offer stands until the initiator changes it or withdraws it
		view.__setCommand("Withdraw", view.isEditable && view.isSubmitted && (view.isNegotiated || view.isOfferStuck))
		view.__setCommand("Approve", view.canApprove && view.isNegotiated && view.myPartyState === "Reviewing")
		view.__setCommand("Sign", view.canSign && view.isNegotiated && isAnswering)
		view.__setCommand("RequestChanges", view.canEdit && !view.isInitiator && view.isNegotiated && isAnswering)
		view.__setCommand("Decline", view.canSign && !view.isInitiator && view.isNegotiated && isAnswering)
		view.__setCommand("GiveNotice", view.canSign && view.isConcluded && view.myPartyBound && view.myPartyState === "Signed")
		// A notice is revoked until the day the organization leaves
		view.__setCommand("RevokeNotice", view.canSign && view.myPartyState === "NoticeGiven" && party !== null && !!party.withdrawAt
						  && new Date(party.withdrawAt) > new Date())
		// One refusal ends the renewal for all
		view.__setCommand("StopRenewal", view.canSign && view.isConcluded && view.contract !== null && view.contract.autoRenew === true
						  && view.myPartyBound && !view.__isRenewalStopped())
		view.commandsPanelVisible = view.__shownCommands > 0
	}

	onCommandActivated: {
		if (commandId === "Save") {
			contractView.save()
			return
		}
		// Ctrl+S reaches a hidden command too
		if (contractView.__busy || !contractView.commandsController.commandIsEnabled(commandId)
				|| !contractView.commandsController.getCommandProperty(commandId, "m_visible"))
			return
		if (commandId === "Submit")
			contractView.submit()
		else if (commandId === "RemoveDraft")
			ModalDialogManager.showConfirmationDialog(qsTr("Remove draft"), qsTr("Remove the draft? It was never sent, so the parties do not see it."), function(result) {
				if (result === Enums.yes)
					contractView.run("RemoveContract", "")
			}, true)
		else if (commandId === "Withdraw")
			contractView.askReason("CancelContract", qsTr("The parties are told the offer is withdrawn."), qsTr("Withdraw"), false)
		else if (commandId === "Approve")
			contractView.approve()
		else if (commandId === "Sign")
			ModalDialogManager.openDialog(signDialogComp, {"revision": contractView.contract.revision || 0, "tenantName": contractView.tenantName})
		else if (commandId === "RequestChanges")
			contractView.askReason("RequestContractChanges", qsTr("The initiator sees what you ask to change."), qsTr("Ask"), true)
		else if (commandId === "Decline")
			contractView.askReason("DeclineContract", qsTr("The organization does not conclude the contract."), qsTr("Decline"), true)
		else if (commandId === "GiveNotice")
			ModalDialogManager.openDialog(noticeDialogComp, {"message": contractView.__noticeText(false), "immediateMessage": contractView.__noticeText(true)})
		else if (commandId === "RevokeNotice")
			contractView.revokeNotice()
		else if (commandId === "StopRenewal")
			contractView.stopRenewal()
	}

	// The commands that act at once on the other parties tell what follows before they run
	function approve() {
		var revision = contractView.contract ? (contractView.contract.revision || 0) : 0
		ModalDialogManager.showConfirmationDialog(qsTr("Approve the terms"),
			qsTr("The parties see that your organization agrees with revision %1 of the terms. The approval is no signature, and a change of the terms takes it back.").arg(revision),
			function(result) {
				if (result === Enums.yes)
					contractView.run("ApproveContract", "")
			})
	}

	function revokeNotice() {
		ModalDialogManager.showConfirmationDialog(qsTr("Revoke the notice"),
			qsTr("Your organization stays a party of the contract, and the other parties are told the notice is revoked."),
			function(result) {
				if (result === Enums.yes)
					contractView.run("RevokeContractNotice", "")
			})
	}

	function stopRenewal() {
		var end = contractView.contract ? (contractView.contract.periodEnd || "") : ""
		var text = end !== ""
			? qsTr("The contract is not renewed and ends on %1 for all the parties: one refusal stops the renewal for everyone.").arg(ContractTexts.dateText(end))
			: qsTr("The contract is not renewed and ends at the end of its period for all the parties: one refusal stops the renewal for everyone.")
		ModalDialogManager.showConfirmationDialog(qsTr("Stop the renewal"), text, function(result) {
			if (result === Enums.yes)
				contractView.run("GiveContractNonRenewalNotice", "")
		}, true, true)
	}

	// A contract is sent once it has a party besides the organization
	function submit() {
		if (contractView.isDirty) {
			PopupManager.addWarningMessage(qsTr("Save the changes first: the parties get the saved terms."), true)
			return
		}
		if (contractView.parties.length < 2) {
			PopupManager.addWarningMessage(qsTr("Add at least one more party before sending the contract."), true)
			multiPageView.activatePage(multiPageView.getIndexById("Parties"))
			return
		}
		contractView.run("SubmitContract", "")
	}

	// The step the contract waits for from this user; empty when it waits for others or the user has no right to take it
	function ownStepText() {
		var view = contractView
		if (view.isNew || !view.contract)
			return ""
		if ((view.memberState === "Pending" || view.memberState === "Transition") && view.isConcluded && view.contract.personalAcceptanceRequired === true)
			return qsTr("Your step: read and accept the terms")
		if (view.contractState === "Draft")
			return view.isEditable && !view.isSubmitted ? qsTr("Your step: send the contract to the parties") : ""
		if (view.isOfferStuck)
			return view.isEditable ? qsTr("Your step: change the parties or withdraw the offer") : ""
		if (!view.isNegotiated)
			return ""
		if (view.isInitiator && view.contract.isChangesRequested)
			return view.isEditable ? qsTr("Your step: change the terms or withdraw the offer") : ""
		var revision = view.contract.revision || 0
		if (view.myPartyState === "Reviewing" && view.canSign)
			return qsTr("Your step: read and sign revision %1").arg(revision)
		if (view.myPartyState === "Reviewing" && view.canApprove)
			return qsTr("Your step: read and approve revision %1").arg(revision)
		if (view.myPartyState === "Approved" && view.canSign)
			return qsTr("Your step: sign revision %1").arg(revision)
		return ""
	}

	// What the organization does next, by the state of the contract and of its party
	function nextStepText() {
		var view = contractView
		if (view.isNew)
			return qsTr("Name the contract, choose its type and add the parties on the page Parties. Save the draft: the parties see the contract only after it is sent.")
		if (!view.contract)
			return ""
		if (view.memberState !== "" && (view.isMemberView || view.memberState === "Pending" || view.memberState === "Transition"))
			return view.__memberStepText()
		var state = view.contractState
		if (state === "Draft") {
			if (view.isEditable && view.hasAudience && !view.__hasPartyKind(view.parties, "Group"))
				return qsTr("Add the users on the page Users of the list and choose what they receive on Permissions, then send and sign the contract.")
			if (view.isEditable && view.isInternal)
				return qsTr("Choose what the groups receive on Permissions, then send and sign the contract. Adding a group does not grant permissions.")
			return view.isEditable
				? qsTr("The draft is saved. Check the parties, the links and the permissions, then send the contract to the parties.")
				: qsTr("The draft is prepared by the initiator.")
		}
		if (view.isNegotiated) {
			if (view.isInitiator && view.contract.isChangesRequested)
				return qsTr("Changes asked by %1. Change the terms and save: every party is asked again.").arg(view.__partiesInStateText("ChangesRequested"))
			if (view.myPartyState === "Reviewing")
				return qsTr("Read the terms and answer: approve them, sign the contract, or ask for changes.")
			if (view.myPartyState === "Approved")
				return qsTr("Your organization approved the terms. Sign the contract to conclude it.")
			if (view.myPartyState === "Signed")
				return qsTr("Your organization signed. The contract is concluded once every party has signed.")
			if (view.myPartyState === "ChangesRequested")
				return qsTr("Your organization asked for changes. The initiator changes the terms and asks again.")
			if (view.myPartyState === "Declined")
				return qsTr("Your organization declined the contract.")
			return qsTr("The parties are reading the terms.")
		}
		if (view.isConcluded) {
			if (ContractTexts.endsWithFramework(view.myParty)) {
				return (new Date(view.myParty.frameworkEndAt) > new Date()
						? qsTr("The framework contract ends for your organization on %1, and this contract with it.")
						: qsTr("The framework contract ended for your organization on %1, and this contract with it."))
					.arg(ContractTexts.dateText(view.myParty.frameworkEndAt))
			}
			if (view.myPartyState === "Withdrawn")
				return qsTr("Your organization left the contract on %1. The other parties go on with it; for your organization it stays in the history.")
					.arg(ContractTexts.dateText(view.myParty ? view.myParty.withdrawAt : ""))
			if (view.myPartyState === "NoticeGiven" && view.myParty && view.myParty.withdrawAt)
				return qsTr("Your organization gave notice and leaves the contract on %1. Until then the notice can be revoked.")
					.arg(ContractTexts.dateText(view.myParty.withdrawAt))
			if (view.contract.isTerminating && view.contract.endsAt) {
				return (view.parties.some(ContractTexts.endsWithFramework)
						? qsTr("The contract ends with its framework contract on %1. It is in force until then.")
						: qsTr("A party gave notice: the contract ends on %1. It is in force until then."))
					.arg(ContractTexts.dateText(view.contract.endsAt))
			}
			if (view.contractState === "Signed")
				return qsTr("The contract is signed. Its permissions take effect no earlier than the start date.")
			if (view.hasAudience && !view.__hasPartyKind(view.parties, "Group"))
				return qsTr("The contract is in force. Each user of the list gets its permissions as the contract requires: after accepting the terms, or at once.")
			if (view.hasAudience)
				return qsTr("The contract is in force. The group members and the users of the list get their permissions as the contract requires: after accepting the terms, or at once.")
			if (view.contract.isInternal === true && view.contract.personalAcceptanceRequired === true)
				return qsTr("The contract is in force. Each group member gets the permissions granted to their group after accepting the terms.")
			if (view.contract.isInternal === true)
				return qsTr("The contract is in force. Group members get the permissions granted to their group without accepting the terms.")
			return qsTr("The contract is in force: the links and the permissions given in it work until it ends.")
		}
		if (view.contractState === "Rejected") {
			if (view.myPartyState === "Declined")
				return qsTr("Your organization declined the contract. The initiator may change the parties and ask again.")
			var refusals = view.__partiesInStateText("Declined")
			return view.isInitiator
				? qsTr("Declined by %1. Remove or replace the party on the page Parties and save to ask the parties again, or withdraw the offer.").arg(refusals)
				: qsTr("Declined by %1. The initiator decides how to go on.").arg(refusals)
		}
		if (view.contractState === "Cancelled")
			return qsTr("The initiator withdrew the offer: the contract was not concluded. It stays in the history of the parties.")
		if (!view.contract.signedAt)
			return qsTr("The contract was not concluded. It stays in the history of the parties.")
		return qsTr("The contract is closed. It stays in the history of the parties.")
	}

	// What the user does as a member of a group of the contract
	function __memberStepText() {
		var state = contractView.memberState
		if (state === "Pending" || state === "Transition")
			return qsTr("Read and accept the terms to use any permissions granted to your groups under this contract.")
		if (state === "Accepted")
			return qsTr("You accepted the terms. Any permissions granted to your groups apply while the contract is in force.")
		if (state === "Declined")
			return qsTr("You declined the terms: you have no permissions of the contract. You may still accept them.")
		return ""
	}

	function answerTerms(isAccepted, comment) {
		if (!contractView.contractsApiClient || contractView.__busy || !contractView.contract)
			return
		contractView.__busy = true
		contractView.contractsApiClient.answerContract(contractView.tenantId, contractView.__currentId, contractView.contract.revision || 0, isAccepted, comment || "")
	}

	function __load() {
		if (!contractView.contractsApiClient || contractView.isNew)
			return
		reloadTimer.interval = 50
		reloadTimer.restart()
	}

	Timer {
		id: reloadTimer
		interval: 50
		repeat: false

		onTriggered: {
			if (!contractView.contractsApiClient || contractView.isNew)
				return
			if (contractView.__resyncAfterReconnect){
				if (!contractView.visible)
					return
				const isFollowUp = interval !== 50
				interval = isFollowUp ? 15000 : 1000
				start()
				if (isFollowUp && contractView.isDirty)
					return
			}
			if (contractView.isBusy)
				return
			if (contractView.__changeNoticePending) {
				contractView.__changeNoticePending = false
				PopupManager.addInfoMessage(qsTr("%1 changed the contract").arg(contractView.lastChangedBy), true)
			}
			var client = contractView.contractsApiClient
			var tenantId = contractView.tenantId
			var contractId = contractView.__currentId
			var generation = ++contractView.__loadGeneration
			var memberView = contractView.isMemberView
			function stillCurrent() {
				return contractView && generation === contractView.__loadGeneration && tenantId === contractView.tenantId
					&& contractId === contractView.__currentId && client === contractView.contractsApiClient
					&& memberView === contractView.isMemberView
			}
			client.fetchContract(tenantId, contractId, function(data, errorText) {
				if (!stillCurrent())
					return
				if (!data || !data.contract) {
					contractView.__readError = errorText || qsTr("Could not load contract")
					PopupManager.addErrorMessage(contractView.__readError, true)
					return
				}
				contractView.__readError = ""
				// A member waits for its own restricted result rather than reusing a management result.
				if (data.contract.id !== contractId || (memberView && (data.privateInfo || data.contract.isReadOnly !== true)))
					return
				contractView.__applyContractRead(data.contract, memberView ? null : (data.privateInfo || null))
			})
		}
	}

	function __applyContractRead(received, privateData) {
		// Edits stay while they can still be saved; state, parties and documents follow at once.
		var keepsEdits = contractView.isDirty && !contractView.__replacesEdits && !received.signedAt && !received.cancelledAt
		contractView.__replacesEdits = false
		contractView.privateInfo = privateData
		contractView.contract = received
		if (!keepsEdits)
			contractView.__fill()
		else {
			var page = multiPageView.getPageById("Members")
			if (page && page.visible && contractView.canViewMembers)
				page.updateGui()
		}
	}

	// --- The working copy ---

	function __fillNew() {
		contractView.title = qsTr("New contract")
		// A year and a month of notice: a type or the initiator changes them
		contractView.draft = {"name": "", "description": "", "terms": "", "typeId": "", "effectiveFrom": "", "termDays": 365, "validUntil": "",
							  "autoRenew": false, "renewalPeriodDays": 365, "renewalNoticeDays": 30, "terminationNoticeDays": 30,
							  "personalAcceptanceRequired": true, "transitionPeriodDays": 30}
		contractView.__rebaseline = true
		contractView.__baseRevision = 0
		contractView.parties = [{"tenantId": contractView.tenantId, "tenantName": contractView.tenantName, "roleId": "", "roleName": "",
								 "state": "Invited", "channel": "Initiator"}]
		contractView.links = []
		contractView.references = []
		contractView.__updatePagesGui()
	}

	function __fill() {
		var contract = contractView.contract
		if (!contract)
			return
		contractView.title = contract.number ? contract.number + " " + (contract.name || "") : (contract.name || qsTr("Draft"))
		contractView.__rebaseline = true
		contractView.__baseRevision = contract.revision || 0
		contractView.draft = {"name": contract.name || "", "description": contract.description || "", "terms": contract.terms || "",
							  "typeId": contract.typeId || "", "effectiveFrom": contract.effectiveFrom || "", "termDays": contract.termDays || 0,
							  "validUntil": contract.validUntil || "", "autoRenew": contract.autoRenew === true,
							  "renewalPeriodDays": contract.renewalPeriodDays || 0, "renewalNoticeDays": contract.renewalNoticeDays || 0,
							  "terminationNoticeDays": contract.terminationNoticeDays || 0,
							  "personalAcceptanceRequired": contract.personalAcceptanceRequired === true, "transitionPeriodDays": contract.transitionPeriodDays || 0}
		contractView.parties = (contract.parties || []).slice()
		contractView.links = (contract.links || []).slice()
		contractView.references = (contract.references || []).slice()
		contractView.__updatePagesGui()
	}

	function __updatePagesGui() {
		for (var i = 0; i < multiPageView.pagesModel.count; i++) {
			var page = multiPageView.getPageByIndex(i)
			if (page && typeof page.updateGui === "function")
				page.updateGui()
		}
	}

	function __updateFromPages() {
		for (var i = 0; i < multiPageView.pagesModel.count; i++) {
			var page = multiPageView.getPageByIndex(i)
			if (page && typeof page.updateModel === "function")
				page.updateModel()
		}
	}

	function __buildDraft() {
		var parties = []
		for (var i = 0; i < contractView.parties.length; i++) {
			var party = contractView.parties[i]
			parties.push({"tenantId": party.tenantId, "kind": party.kind || "Organization", "roleId": party.roleId || ""})
		}
		var links = []
		for (var j = 0; j < contractView.links.length; j++) {
			var link = contractView.links[j]
			links.push({"linkId": link.linkId || "", "tenantAId": link.tenantAId, "tenantBId": link.tenantBId,
						"roleAId": link.roleAId || "", "roleBId": link.roleBId || "", "validFrom": link.validFrom || "",
						"validUntil": link.validUntil || "", "isMessagingAllowed": link.isMessagingAllowed !== false,
						"isSharingAllowed": link.isSharingAllowed !== false})
		}
		var references = []
		for (var r = 0; r < contractView.references.length; r++)
			references.push({"contractId": contractView.references[r].contractId, "referenceType": contractView.references[r].referenceType})

		var result = contractView.__copy(contractView.draft)
		result.name = (result.name || "").trim()
		result.parties = parties
		result.links = links
		result.references = references
		return result
	}

	function save() {
		if (!contractView.contractsApiClient || contractView.__busy || !contractView.isEditable)
			return
		contractView.__checkDirty()
		if (!contractView.canSave)
			return
		contractView.__updateFromPages()
		var termsPage = multiPageView.getPageById("Terms")
		var isNamed = !!contractView.draft.name && contractView.draft.name.trim() !== ""
		if (!isNamed || (termsPage && !termsPage.isValid())) {
			if (termsPage)
				termsPage.revealErrors()
			PopupManager.addWarningMessage(isNamed ? qsTr("Correct the fields marked on the page Terms.") : qsTr("A contract needs a name."), true)
			multiPageView.activatePage(multiPageView.getIndexById("Terms"))
			return
		}
		var periodPage = multiPageView.getPageById("Period")
		if (periodPage && !periodPage.isValid()) {
			PopupManager.addWarningMessage(qsTr("The page Period has a date that does not exist or is missing. Enter it as dd.mm.yyyy."), true)
			multiPageView.activatePage(multiPageView.getIndexById("Period"))
			return
		}
		contractView.__busy = true
		if (contractView.isNew)
			contractView.contractsApiClient.createContract(contractView.tenantId, contractView.__buildDraft())
		else
			contractView.contractsApiClient.updateContract(contractView.tenantId, contractView.__currentId, contractView.__baseRevision, contractView.__buildDraft())
	}

	// --- The catalogs ---

	function typeById(typeId) {
		var types = contractView.contractsApiClient ? contractView.contractsApiClient.contractTypes : []
		for (var i = 0; i < types.length; i++) {
			if (types[i].typeId === typeId)
				return types[i]
		}
		return null
	}

	// The types offered: the ones in use, an archived one only for the contract that has it
	function availableTypes() {
		var result = []
		var types = contractView.contractsApiClient ? contractView.contractsApiClient.contractTypes : []
		for (var i = 0; i < types.length; i++) {
			if (!types[i].isArchived || types[i].typeId === contractView.draft.typeId)
				result.push(types[i])
		}
		return result
	}

	// The terms of the type are offered with it: the periods
	function applyType(typeId) {
		var draft = contractView.__copy(contractView.draft)
		draft.typeId = typeId
		var type = contractView.typeById(typeId)
		if (type) {
			draft.termDays = type.termDays || 0
			draft.autoRenew = type.autoRenew === true
			draft.renewalPeriodDays = type.renewalPeriodDays || 0
			draft.renewalNoticeDays = type.renewalNoticeDays || 0
			draft.terminationNoticeDays = type.terminationNoticeDays || 0
		}
		contractView.draft = draft
		contractView.__rebuildLinks()
		var periodPage = multiPageView.getPageById("Period")
		if (periodPage)
			periodPage.updateGui()
	}

	function __roleById(roleId) {
		var roles = contractView.contractsApiClient ? contractView.contractsApiClient.partyRoles : []
		for (var i = 0; i < roles.length; i++) {
			if (roles[i].roleId === roleId)
				return roles[i]
		}
		return null
	}

	function roleName(roleId) {
		var role = roleId !== "" ? contractView.__roleById(roleId) : null
		return role ? role.name : ""
	}

	// The role of a party on its links: its own role when it is a role of a link
	function __linkRoleOf(tenantId) {
		var party = contractView.__findParty(contractView.parties, tenantId)
		var role = party && party.roleId ? contractView.__roleById(party.roleId) : null
		return role && role.isLinkRole ? role.roleId : ""
	}

	// The roles offered; a type with slots offers the roles of its slots only
	function roles(isPartyRole) {
		var result = []
		var roles = contractView.contractsApiClient ? contractView.contractsApiClient.partyRoles : []
		var type = isPartyRole && contractView.draft && contractView.draft.typeId ? contractView.typeById(contractView.draft.typeId) : null
		var slotRoleIds = []
		var slots = type && type.roleSlots ? type.roleSlots : []
		for (var s = 0; s < slots.length; s++)
			slotRoleIds.push(slots[s].roleId)
		for (var i = 0; i < roles.length; i++) {
			if (roles[i].isArchived)
				continue
			if (slotRoleIds.length > 0 && slotRoleIds.indexOf(roles[i].roleId) < 0)
				continue
			if (isPartyRole ? roles[i].isPartyRole : roles[i].isLinkRole)
				result.push({"roleId": roles[i].roleId, "name": roles[i].name})
		}
		return result
	}

	// The parties already chosen, not to be offered again
	function partyTenantIds() {
		var result = []
		for (var i = 0; i < contractView.parties.length; i++)
			result.push(contractView.parties[i].tenantId)
		return result
	}

	// The choice of a party opens when the server counts an organization to offer; the candidates are searched in it
	function openPartyChoice() {
		var excludedTenantIds = contractView.partyTenantIds()
		contractView.contractsApiClient.fetchPartyCandidatePage(contractView.tenantId, {"text": "", "excludedTenantIds": excludedTenantIds, "offset": 0, "count": 0},
					function(data, errorText) {
			if (!data) {
				PopupManager.addErrorMessage(errorText, true)
				return
			}
			if (data.totalCount === 0) {
				PopupManager.addInfoMessage(!AuthorizationController.connectionCodesEnabled
					? qsTr("There is no partner to add. Add one on the page Partners of the organization.")
					: contractView.isNew
					? qsTr("There is no partner to add. Add one on the page Partners of the organization, or save the draft and add an organization by its connection code.")
					: qsTr("There is no partner to add. Add an organization by its connection code, or add a partner on the page Partners of the organization."), true)
				return
			}
			ModalDialogManager.openDialog(partyDialogComp, {"contractsApiClient": contractView.contractsApiClient, "tenantId": contractView.tenantId,
				"excludedTenantIds": excludedTenantIds, "roles": contractView.roles(true)})
		})
	}

	// --- The parties and the links ---

	function addParty(tenantId, tenantName, roleId, roleName) {
		var parties = []
		var role = contractView.__roleById(roleId)
		var pairedRole = role && role.pairedRoleId ? contractView.__roleById(role.pairedRoleId) : null
		for (var i = 0; i < contractView.parties.length; i++) {
			var party = contractView.__copy(contractView.parties[i])
			if (party.tenantId === contractView.tenantId && !party.roleId && pairedRole && pairedRole.isPartyRole) {
				party.roleId = pairedRole.roleId
				party.roleName = pairedRole.name
			}
			parties.push(party)
		}
		parties.push({"tenantId": tenantId, "tenantName": tenantName, "roleId": roleId, "roleName": roleName, "state": "Invited"})
		contractView.parties = parties
		contractView.__rebuildLinks()
	}

	// The groups of the organization as its parties: a group has no role and agrees by the answers of its users.
	// groupNames maps the id of a newly chosen group to its name
	function setGroupParties(groupIds, groupNames) {
		var parties = []
		for (var i = 0; i < contractView.parties.length; i++) {
			var party = contractView.parties[i]
			if (party.kind !== "Group" || groupIds.indexOf(party.tenantId) >= 0)
				parties.push(party)
		}
		for (var j = 0; j < groupIds.length; j++) {
			if (!contractView.__findParty(parties, groupIds[j]))
				parties.push({"tenantId": groupIds[j], "tenantName": groupNames[groupIds[j]] || groupIds[j], "kind": "Group",
							  "roleId": "", "roleName": "", "state": "Signed"})
		}
		contractView.parties = parties
		contractView.__rebuildLinks()
	}

	// The list of the users of the contract as its party; the server gives it its ID. The users are chosen on the
	// page of the list once the contract is saved
	function addAudienceParty() {
		if (contractView.hasAudience)
			return
		var parties = contractView.parties.slice()
		parties.push({"tenantId": "audience", "tenantName": qsTr("Users"), "kind": "Audience", "roleId": "", "roleName": "", "state": "Signed"})
		contractView.parties = parties
		contractView.__rebuildLinks()
	}

	// The groups already parties of the working copy
	function groupPartyIds() {
		var result = []
		for (var i = 0; i < contractView.parties.length; i++) {
			if (contractView.parties[i].kind === "Group")
				result.push(contractView.parties[i].tenantId)
		}
		return result
	}

	function setPartyRole(tenantId, roleId, roleName) {
		var parties = []
		for (var i = 0; i < contractView.parties.length; i++) {
			var party = contractView.__copy(contractView.parties[i])
			if (party.tenantId === tenantId) {
				party.roleId = roleId
				party.roleName = roleName
			}
			parties.push(party)
		}
		contractView.parties = parties
		contractView.__rebuildLinks()
	}

	function removeParty(tenantId) {
		var parties = []
		for (var i = 0; i < contractView.parties.length; i++) {
			if (contractView.parties[i].tenantId !== tenantId)
				parties.push(contractView.parties[i])
		}
		contractView.parties = parties
		contractView.__rebuildLinks()
	}

	function __findLink(tenantAId, tenantBId) {
		for (var i = 0; i < contractView.links.length; i++) {
			var link = contractView.links[i]
			if ((link.tenantAId === tenantAId && link.tenantBId === tenantBId) || (link.tenantAId === tenantBId && link.tenantBId === tenantAId))
				return link
		}
		return null
	}

	// The links follow the scheme of the type: every pair (mesh), or the party of the star role with every other one.
	// A pair keeps its link with its id, so the permissions given within it stay.
	function __rebuildLinks() {
		// The server links the organization with its groups
		if (contractView.__hasPeopleParty(contractView.parties)) {
			contractView.links = contractView.contract ? (contractView.contract.links || []).slice() : []
			return
		}
		var type = contractView.typeById(contractView.draft.typeId)
		var scheme = type ? type.linkScheme : "Mesh"
		var centerId = ""
		if (scheme === "Star") {
			for (var c = 0; c < contractView.parties.length; c++) {
				if (contractView.parties[c].roleId === type.starRoleId) {
					centerId = contractView.parties[c].tenantId
					break
				}
			}
			if (centerId === "")
				centerId = contractView.parties.length > 0 ? contractView.parties[0].tenantId : ""
		}
		var links = []
		for (var i = 0; i < contractView.parties.length; i++) {
			for (var j = i + 1; j < contractView.parties.length; j++) {
				var a = contractView.parties[i].tenantId
				var b = contractView.parties[j].tenantId
				if (scheme === "Star" && a !== centerId && b !== centerId)
					continue
				var link = contractView.__findLink(a, b)
				link = link ? contractView.__copy(link) : {"linkId": "", "tenantAId": a, "tenantBId": b, "roleAId": "", "roleBId": "",
														   "isMessagingAllowed": true, "isSharingAllowed": true}
				if (!link.roleAId)
					link.roleAId = contractView.__linkRoleOf(link.tenantAId)
				if (!link.roleBId)
					link.roleBId = contractView.__linkRoleOf(link.tenantBId)
				links.push(link)
			}
		}
		contractView.links = links
	}

	function setLinkFlag(linkIndex, flag, value) {
		if (linkIndex < 0 || linkIndex >= contractView.links.length)
			return
		var links = contractView.links.slice()
		var link = contractView.__copy(links[linkIndex])
		link[flag] = value
		links[linkIndex] = link
		contractView.links = links
	}

	// --- The permissions ---

	// The parties the organization is linked with by the saved contract: it gives its permissions to them.
	// roleIds are the roles of a party towards the organization, its role in the link and then in the contract:
	// the template of a role is given to a party in this role only
	function linkedPartners() {
		var result = []
		var links = contractView.contract ? (contractView.contract.links || []) : []
		for (var i = 0; i < links.length; i++) {
			var isA = links[i].tenantAId === contractView.tenantId
			var otherId = isA ? links[i].tenantBId : (links[i].tenantBId === contractView.tenantId ? links[i].tenantAId : "")
			var other = otherId !== "" ? contractView.contractParty(otherId) : null
			if (!other || other.state === "Declined" || other.state === "Withdrawn")
				continue
			// Giving to a group changes the roles of the group
			if (other.kind === "Group" && !(contractView.stateManager && contractView.stateManager.canChangeOrganizationGroups === true))
				continue
			var roleIds = []
			var linkRoleId = isA ? (links[i].roleBId || "") : (links[i].roleAId || "")
			if (linkRoleId !== "")
				roleIds.push(linkRoleId)
			if (other.roleId && roleIds.indexOf(other.roleId) < 0)
				roleIds.push(other.roleId)
			result.push({"tenantId": otherId, "tenantName": other.tenantName || otherId, "roleIds": roleIds,
						 "isGroup": other.kind === "Group" || other.kind === "Audience", "isAudience": other.kind === "Audience"})
		}
		return result
	}

	// The organization gives and takes back its own permissions until the contract ends, unless it declined or left it, also
	// with the framework contract; to a group only with the right to change the groups
	readonly property bool canChangeOwnPermissions: contractView.canGive && !contractView.isNew && contractView.contract !== null
		&& contractView.myParty !== null && contractView.myPartyState !== "Declined" && contractView.myPartyState !== "Withdrawn"
		&& (!contractView.isConcluded || contractView.myPartyBound)
		&& ["Cancelled", "Expired", "Terminated", "Superseded"].indexOf(contractView.contractState) < 0
		&& (contractView.contract.isInternal !== true || (contractView.stateManager !== null && contractView.stateManager.canChangeOrganizationGroups === true))

	function givePermissions(granteeTenantId, templateRoleId, permissionIds, validUntil, comment) {
		if (!contractView.contractsApiClient || contractView.__busy)
			return
		contractView.__busy = true
		contractView.contractsApiClient.givePermissions(contractView.tenantId, contractView.__currentId, granteeTenantId,
														permissionIds, validUntil, comment, templateRoleId)
	}

	function withdrawPermissions(allocationId) {
		if (!contractView.contractsApiClient || contractView.__busy)
			return
		contractView.__busy = true
		contractView.contractsApiClient.withdrawPermissions(contractView.tenantId, contractView.__currentId, allocationId)
	}

	// --- Who of the organization gets what the partners give: an allocation, else the contract, else the organization ---

	readonly property bool isContractGroupsChosen: contractView.privateInfo ? contractView.privateInfo.receivedGroupsChosen === true : false
	readonly property var organizationReceivedGroupIds: contractView.privateInfo ? (contractView.privateInfo.organizationReceivedGroupIds || []) : []
	readonly property var contractReceivedGroupIds: contractView.isContractGroupsChosen
		? (contractView.privateInfo.receivedGroupIds || []) : contractView.organizationReceivedGroupIds

	// The entry chosen for the allocation itself, null when it follows the contract
	function __allocationGroupsEntry(allocationId) {
		var groups = contractView.privateInfo ? (contractView.privateInfo.allocationGroups || []) : []
		for (var i = 0; i < groups.length; i++) {
			if (groups[i].allocationId === allocationId)
				return groups[i]
		}
		return null
	}

	// "Allocation", "Contract" or "Organization"
	function allocationGroupsSource(allocationId) {
		if (contractView.__allocationGroupsEntry(allocationId) !== null)
			return "Allocation"
		return contractView.isContractGroupsChosen ? "Contract" : "Organization"
	}

	function allocationGroupIds(allocationId) {
		var entry = contractView.__allocationGroupsEntry(allocationId)
		return entry !== null ? (entry.groupIds || []) : contractView.contractReceivedGroupIds
	}

	// No allocation ID chooses for the contract; inherit drops the choice, so the level above decides
	function setReceivedGroups(allocationId, inherit, groupIds) {
		if (!contractView.contractsApiClient || contractView.__busy)
			return
		contractView.__busy = true
		contractView.contractsApiClient.setReceivedGroups(contractView.tenantId, contractView.__currentId, allocationId, inherit, groupIds)
	}

	// For all contracts of the organization
	function setOrganizationReceivedGroups(groupIds) {
		if (!contractView.contractsApiClient || contractView.__busy)
			return
		contractView.__busy = true
		contractView.contractsApiClient.setReceivedGroups(contractView.tenantId, "", "", false, groupIds)
	}

	// --- The references ---

	function addReference(contractId, number, name, referenceType) {
		var references = []
		for (var i = 0; i < contractView.references.length; i++) {
			if (contractView.references[i].contractId !== contractId)
				references.push(contractView.references[i])
		}
		references.push({"contractId": contractId, "contractNumber": number, "contractName": name, "referenceType": referenceType})
		contractView.references = references
	}

	function removeReference(index) {
		var references = contractView.references.slice()
		references.splice(index, 1)
		contractView.references = references
	}

	// The dialog searches the other sent contracts of the organization on the server
	function openReferenceDialog() {
		ModalDialogManager.openDialog(referenceDialogComp, {"contractsApiClient": contractView.contractsApiClient,
									  "tenantId": contractView.tenantId, "excludedContractId": contractView.__currentId})
	}

	// --- The documents ---

	function attachments() {
		var result = []
		var shared = contractView.contract ? (contractView.contract.attachments || []) : []
		for (var i = 0; i < shared.length; i++)
			result.push(shared[i])
		var internal = contractView.privateInfo ? (contractView.privateInfo.attachments || []) : []
		for (var j = 0; j < internal.length; j++)
			result.push(internal[j])
		return result
	}

	function attachDocument(fileName, mimeType, data, isInternal, replacesId) {
		if (!contractView.contractsApiClient || contractView.__busy)
			return
		contractView.__busy = true
		contractView.contractsApiClient.addAttachment(contractView.tenantId, contractView.__currentId, fileName, mimeType, data, replacesId || "", isInternal)
	}

	// A save prompt belongs to the card, contract and access context that requested its data.
	readonly property string attachmentScopeKey: JSON.stringify([contractView.tenantId, contractView.__currentId,
		contractView.isMemberView, contractView.contract ? contractView.contract.isReadOnly === true : null,
		AuthorizationController.getTenantId(), AuthorizationController.getUserId(),
		AuthorizationController.productId, AuthorizationController.administeredProductId])
	property int __attachmentGeneration: 0
	property var __attachmentExportDialog: null

	onAttachmentScopeKeyChanged: {
		contractView.__invalidateAttachmentDownload()
		contractView.__resyncAfterReconnect = false
	}
	onContractsApiClientChanged: {
		contractView.__invalidateAttachmentDownload()
		contractView.__resyncAfterReconnect = false
	}
	onStateManagerChanged: contractView.__invalidateAttachmentDownload()
	onVisibleChanged: {
		if (!contractView.visible)
			contractView.__invalidateAttachmentDownload()
		else if (contractView.__resyncAfterReconnect)
			contractView.__load()
	}

	Connections {
		target: AuthorizationController

		function onAccessChanged() { contractView.__invalidateAttachmentDownload() }
	}

	function __invalidateAttachmentDownload() {
		contractView.__attachmentGeneration++
		var dialog = contractView.__attachmentExportDialog
		if (dialog) {
			contractView.__attachmentExportDialog = null
			dialog.dataStr = ""
			dialog.close()
			dialog.destroy()
		}
	}

	function __finishAttachmentExport(dialog) {
		if (contractView.__attachmentExportDialog === dialog) {
			contractView.__attachmentExportDialog = null
			dialog.destroy()
		}
	}

	function __hasAttachment(attachmentId) {
		return attachmentId !== "" && contractView.attachments().some(function(attachment) {
			return attachment.attachmentId === attachmentId && (!contractView.isMemberView || attachment.isInternal !== true)
		})
	}

	function downloadDocument(attachmentId) {
		var client = contractView.contractsApiClient
		if (!client || !contractView.visible || contractView.isNew || !contractView.__hasAttachment(attachmentId))
			return
		// A second click in this card replaces its first pending request, not another card's.
		contractView.__invalidateAttachmentDownload()
		var generation = contractView.__attachmentGeneration
		var scope = contractView.attachmentScopeKey
		client.fetchAttachment(contractView.tenantId, contractView.__currentId, attachmentId, function(payload, errorText) {
			if (!contractView || !contractView.visible || generation !== contractView.__attachmentGeneration
					|| scope !== contractView.attachmentScopeKey || client !== contractView.contractsApiClient
					|| !contractView.__hasAttachment(attachmentId))
				return
			if (!payload || !payload.fileName || typeof payload.data !== "string") {
				PopupManager.addErrorMessage(errorText || qsTr("Could not load attachment"), true)
				return
			}
			var fileName = payload.fileName
			var extension = fileName.lastIndexOf(".") >= 0 ? fileName.substring(fileName.lastIndexOf(".") + 1) : "bin"
			var dialog = contractView.__attachmentExportDialogComp.createObject(contractView, {"dataStr": payload.data,
				"fileExt": extension, "currentFile": fileName, "nameFilters": [qsTr("Document") + " (*." + extension + ")"],
				"mimeTypes": [payload.mimeType || ""]})
			if (dialog) {
				contractView.__attachmentExportDialog = dialog
				dialog.open()
			}
		})
	}

	// --- The steps ---

	function run(command, comment) {
		if (!contractView.contractsApiClient || contractView.__busy || !contractView.contract)
			return
		contractView.__busy = true
		contractView.contractsApiClient.runCommand(command, contractView.tenantId, contractView.__currentId, contractView.contract.revision || 0, comment || "")
	}

	// When the organization leaves after a notice, and whether the contract ends with it
	// The choice of the regular notice names its period
	function __noticeChoiceText() {
		var days = contractView.contract ? (contractView.contract.terminationNoticeDays || 0) : 0
		return days > 0 ? qsTr("In %1 days").arg(days) : qsTr("After the notice period")
	}

	function __noticeText(isImmediate) {
		var days = contractView.contract ? (contractView.contract.terminationNoticeDays || 0) : 0
		var parties = contractView.contract ? (contractView.contract.parties || []) : []
		var boundOthers = []
		for (var i = 0; i < parties.length; i++) {
			if (parties[i].tenantId !== contractView.tenantId && (parties[i].state === "Signed" || parties[i].state === "NoticeGiven"))
				boundOthers.push(parties[i].tenantId)
		}
		// The others hold the contract while two of them stay linked with each other
		var links = contractView.contract ? (contractView.contract.links || []) : []
		var isLinkLeft = false
		for (var l = 0; l < links.length; l++)
			isLinkLeft = isLinkLeft || (boundOthers.indexOf(links[l].tenantAId) >= 0 && boundOthers.indexOf(links[l].tenantBId) >= 0)
		var leaveDate = new Date()
		leaveDate.setDate(leaveDate.getDate() + days)
		// The end of the contract may come first
		var contract = contractView.contract
		var isRenewing = contract && contract.autoRenew === true && !contractView.__isRenewalStopped()
		var end = contract ? (contract.endsAt || (isRenewing ? "" : contract.periodEnd) || "") : ""
		if (!isImmediate && days > 0 && end !== "" && new Date(end) < leaveDate)
			return qsTr("The contract ends on %1, before the notice period of %2 days is over. The other parties are told now that your organization leaves it.")
				.arg(ContractTexts.dateText(end)).arg(days)
		var text = isImmediate
			? qsTr("Your organization leaves the contract at once, without the notice period. The breach is the reason.")
			: days > 0
				? qsTr("Your organization leaves the contract on %1, after the notice period of %2 days. The other parties are told now.")
					.arg(ContractTexts.dateText(leaveDate.toISOString())).arg(days)
				: qsTr("The contract has no notice period: your organization leaves it at once.")
		if (contractView.isInternal)
			text = text + " " + qsTr("The contract ends then for all its users.")
		else if (!isLinkLeft)
			text = text + " " + qsTr("No two other parties stay linked with each other, so the contract ends then.")
		return text
	}

	// The parties in a state with their comments: "QUISS (reason)"
	function __partiesInStateText(state) {
		var result = []
		var parties = contractView.contract ? (contractView.contract.parties || []) : []
		for (var i = 0; i < parties.length; i++) {
			if (parties[i].state === state)
				result.push((parties[i].tenantName || parties[i].tenantId) + (parties[i].stateComment ? " (" + parties[i].stateComment + ")" : ""))
		}
		return result.join(", ")
	}

	function __isRenewalStopped() {
		var parties = contractView.contract ? (contractView.contract.parties || []) : []
		for (var i = 0; i < parties.length; i++) {
			if (parties[i].nonRenewalNoticeAt)
				return true
		}
		return false
	}

	// The period and the marks of the contract, joined by dots
	function __periodLine(contract) {
		if (!contract)
			return ""
		var parts = []
		var period = ContractTexts.periodText(contract.effectiveStart, contract.effectiveStart ? (contract.endedAt || contract.periodEnd) : contract.periodEnd)
		if (period !== "")
			parts.push(period)
		if (contract.isTerminating)
			parts.push(qsTr("terminating on %1").arg(ContractTexts.dateText(contract.endsAt)))
		else if (contract.autoRenew && !contract.endedAt && period !== "") {
			var isRenewalStopped = false
			var parties = contract.parties || []
			for (var i = 0; i < parties.length; i++)
				isRenewalStopped = isRenewalStopped || !!parties[i].nonRenewalNoticeAt
			parts.push(isRenewalStopped ? qsTr("not renewed: a party stopped the renewal") : qsTr("renewed automatically"))
		}
		// A party that leaves while the others keep the contract
		var leaving = contract.parties || []
		for (var p = 0; p < leaving.length; p++) {
			var leaveTime = ContractTexts.endsWithFramework(leaving[p]) ? leaving[p].frameworkEndAt : leaving[p].state === "NoticeGiven" ? leaving[p].withdrawAt : ""
			if (!contract.isTerminating && leaveTime && new Date(leaveTime) > new Date())
				parts.push(qsTr("%1 leaves on %2").arg(leaving[p].tenantName || leaving[p].tenantId).arg(ContractTexts.dateText(leaveTime)))
		}
		if (contract.isChangesRequested && contractView.isNegotiated)
			parts.push(qsTr("a party asked for changes"))
		if (contract.supersededBy)
			parts.push(qsTr("replaced by another contract on %1").arg(ContractTexts.dateText(contract.supersededAt)))
		var line = parts.join(" · ")
		return line.charAt(0).toUpperCase() + line.slice(1)
	}

	function askReason(command, message, okText, isRequired) {
		ModalDialogManager.openDialog(reasonDialogComp, {"command": command, "message": message, "okText": okText, "isReasonRequired": isRequired})
	}

	function __successText(command) {
		if (command === "CreateContract")
			return qsTr("The draft was created")
		if (command === "UpdateContract")
			return qsTr("The terms were saved")
		if (command === "SubmitContract")
			return qsTr("The contract was sent to the parties")
		if (command === "SignContract")
			return qsTr("The contract was signed")
		if (command === "ApproveContract")
			return qsTr("The terms were approved")
		if (command === "AddContractAttachment")
			return qsTr("The document was attached")
		if (command === "CancelContract")
			return qsTr("The offer was withdrawn")
		if (command === "RequestContractChanges")
			return qsTr("The initiator was asked for changes")
		if (command === "DeclineContract")
			return qsTr("The contract was declined")
		if (command === "GiveContractNotice")
			return qsTr("The notice was given")
		if (command === "RevokeContractNotice")
			return qsTr("The notice was revoked")
		if (command === "GiveContractNonRenewalNotice")
			return qsTr("The contract will not be renewed")
		if (command === "AddContractPartyByCode")
			return qsTr("The party was added")
		if (command === "SetContractAllocationGroups")
			return qsTr("The groups were saved")
		if (command === "SetContractPrivateInfo")
			return qsTr("The responsible person was saved")
		if (command === "GiveContractPermissions")
			return qsTr("The permissions were given")
		if (command === "WithdrawContractPermissions")
			return qsTr("The permissions were taken back")
		if (command === "AnswerContract")
			return qsTr("Your answer was saved")
		if (command === "RemindContractMembers")
			return qsTr("The users who have not answered were reminded")
		return qsTr("Done")
	}

	Connections {
		target: contractView.contractsApiClient

		function onContractTypesReceived() {
			var termsPage = multiPageView.getPageById("Terms")
			if (termsPage)
				termsPage.updateGui()
		}

		function onCommandSucceeded(command, contractId, revision) {
			if (!contractView.__busy)
				return
			contractView.__busy = false
			if (command === "RemoveContract") {
				PopupManager.addSuccessMessage(qsTr("The draft was removed"), true)
				contractView.closeRequested()
				return
			}
			if (command === "CreateContract")
				contractView.__currentId = contractId
			if (command === "CreateContract" || command === "UpdateContract")
				contractView.__replacesEdits = true
			PopupManager.addSuccessMessage(contractView.__successText(command), true)
			contractView.__load()
		}

		function onCommandFailed(command, errorMessage) {
			if (!contractView.__busy)
				return
			contractView.__busy = false
			PopupManager.addErrorMessage(errorMessage, true)
			contractView.__load()
		}

		function onContractNotified(contractId, tenantId, sourceUserId, sourceUserName) {
			if (contractView.isNew || (contractId !== "" && contractId !== contractView.__currentId)
					|| (tenantId !== "" && tenantId !== contractView.tenantId))
				return
			contractView.__resyncAfterReconnect = contractId === ""
			if (contractView.__busy){
				if (contractView.__resyncAfterReconnect && contractView.visible)
					contractView.__load()
				return
			}
			// Another user changed it: a colleague working on the same draft is told here, a sent contract tells by its notifications
			if (sourceUserId !== "" && sourceUserId !== AuthorizationController.getUserId()) {
				contractView.lastChangedBy = sourceUserName !== "" ? sourceUserName : qsTr("Another user")
				contractView.__changeNoticePending = contractView.contractState === "Draft"
			}
			contractView.__load()
		}

	}

	// --- The state and what to do next ---
	Column {
		id: stepsColumn

		anchors.top: parent.top
		anchors.topMargin: Style.marginL
		anchors.left: parent.left
		anchors.leftMargin: Style.marginXL
		anchors.right: parent.right
		anchors.rightMargin: Style.marginXL

		spacing: Style.marginS

		// Where the contract is: its stages and the state of every party
		ContractStateBar {
			width: parent.width
			contractState: contractView.isNew || !contractView.contract ? "" : contractView.contractState
			parties: contractView.contract ? (contractView.contract.parties || []) : []
			ownTenantId: contractView.tenantId
			wasConcluded: contractView.contract !== null && !!contractView.contract.signedAt
		}

		BaseText {
			width: parent.width
			wrapMode: Text.WordWrap
			text: (contractView.isNew
				? qsTr("New contract")
				: qsTr("State: %1").arg(ContractTexts.contractStateText(contractView.contractState))
					+ (contractView.contract && contractView.contract.revision ? " · " + qsTr("revision %1").arg(contractView.contract.revision) : ""))
				+ (contractView.isDirty ? " · " + qsTr("unsaved changes") : "")
			font.pixelSize: Style.fontSizeM
			font.bold: true
			color: Style.textColor
		}

		BaseText {
			width: parent.width
			visible: contractView.contract !== null && !contractView.isNew && text !== ""
			wrapMode: Text.WordWrap
			text: contractView.__periodLine(contractView.contract)
			// The names and the comments of the parties are shown as they are, not as markup
			textFormat: Text.PlainText
			font.pixelSize: Style.fontSizeS
			color: Style.subtitleColor
		}

		// The step of the user and who answers for the contract in the organization
		Item {
			id: ownStepItem

			readonly property string stepText: contractView.ownStepText()
			// Internal data of the organization: neither a partner nor a member sees it
			readonly property bool showsResponsible: !contractView.isNew && !contractView.isMemberView && contractView.privateInfo !== null
				&& (contractView.responsibleUserId === "" || contractView.responsibleUserName !== "")

			width: parent.width
			height: Math.max(ownStepItem.stepText !== "" ? ownStepLabel.height : 0, ownStepItem.showsResponsible ? responsibleRow.height : 0)
			visible: ownStepItem.stepText !== "" || ownStepItem.showsResponsible

			BaseText {
				id: ownStepLabel
				objectName: "ContractOwnStep"
				anchors.left: parent.left
				anchors.right: ownStepItem.showsResponsible ? responsibleRow.left : parent.right
				anchors.rightMargin: Style.marginL
				visible: ownStepItem.stepText !== ""
				wrapMode: Text.WordWrap
				text: ownStepItem.stepText
				font.pixelSize: Style.fontSizeM
				font.bold: true
				color: Style.textColor
			}

			Row {
				id: responsibleRow
				objectName: "ContractResponsibleRow"
				anchors.right: parent.right
				spacing: Style.marginXS
				visible: ownStepItem.showsResponsible

				BaseText {
					text: qsTr("Responsible:")
					font.pixelSize: Style.fontSizeM
					color: Style.inactiveTextColor
				}

				BaseText {
					objectName: "ContractResponsibleName"
					width: Math.min(implicitWidth, Style.sizeHintXXS)
					text: contractView.responsibleUserId === "" ? qsTr("organization owner") : contractView.responsibleUserName
					textFormat: Text.PlainText
					font.pixelSize: Style.fontSizeM
					color: Style.linkColor

					MouseArea {
						objectName: "MouseArea"
						anchors.fill: parent
						cursorShape: Qt.PointingHandCursor
						onClicked: {
							contractView.openResponsiblePage()
						}
					}
				}
			}
		}

		BaseText {
			width: parent.width
			visible: text !== ""
			wrapMode: Text.WordWrap
			text: contractView.nextStepText()
			textFormat: Text.PlainText
			font.pixelSize: Style.fontSizeM
			color: Style.textColor
		}

		// The user answers the terms for itself
		Row {
			spacing: Style.marginS
			visible: contractView.memberState !== "" && contractView.isConcluded && contractView.contract !== null
				&& contractView.contract.personalAcceptanceRequired === true

			Button {
				variant: "primary"
				text: qsTr("Accept the terms")
				visible: contractView.memberState !== "Accepted"
				enabled: !contractView.isBusy
				onClicked: {
					contractView.answerTerms(true, "")
				}
			}

			Button {
				text: qsTr("Decline")
				visible: contractView.memberState !== "Declined"
				enabled: !contractView.isBusy
				onClicked: {
					contractView.askReason("DeclineTerms", qsTr("Without the terms you have no permissions of the contract. The organization sees your reason."), qsTr("Decline"), true)
				}
			}
		}

		// The terms changed under the edits of the user
		Rectangle {
			width: parent.width
			height: Math.max(conflictText.height, reloadButton.height) + 2 * Style.marginM
			visible: contractView.hasConflict
			radius: Style.radiusM
			color: Style.alternateBaseColor
			border.width: 1
			border.color: Style.errorColor

			BaseText {
				id: conflictText
				anchors.left: parent.left
				anchors.right: reloadButton.left
				anchors.verticalCenter: parent.verticalCenter
				anchors.margins: Style.marginM
				wrapMode: Text.WordWrap
				text: qsTr("%1 changed the terms meanwhile (revision %2). Your changes are based on revision %3 and cannot be saved: reload the contract and make them again.")
					.arg(contractView.lastChangedBy !== "" ? contractView.lastChangedBy : qsTr("Another user"))
					.arg(contractView.contract ? (contractView.contract.revision || 0) : 0).arg(contractView.__baseRevision)
				font.pixelSize: Style.fontSizeS
				color: Style.textColor
			}

			Button {
				id: reloadButton
				anchors.right: parent.right
				anchors.rightMargin: Style.marginM
				anchors.verticalCenter: parent.verticalCenter
				text: qsTr("Reload")
				onClicked: {
					contractView.discardChanges()
				}
			}
		}
	}

	// --- The parts of the contract ---
	MultiPageView {
		id: multiPageView

		anchors.top: stepsColumn.bottom
		anchors.topMargin: Style.marginL
		anchors.left: parent.left
		anchors.right: parent.right
		anchors.bottom: parent.bottom

		objectName: "contractPages"
		panelWidth: Style.sizeHintXXS
		// Five tabs: Terms, Parties, Permissions, Files and Journal; the parts of a tab are its second row
		tabsOnTop: true

		// The tab of each part of the contract; a part without a tab is a tab of its own
		readonly property var __tabOfPage: ({
			"Terms": "TermsTab", "Period": "TermsTab", "Links": "TermsTab", "References": "TermsTab",
			"Parties": "PartiesTab", "Members": "PartiesTab", "Audience": "PartiesTab", "Responsible": "PartiesTab",
			"Documents": "FilesTab", "SharedDocuments": "FilesTab"
		})

		function __tabName(tabId) {
			if (tabId === "TermsTab")
				return qsTr("Terms")
			if (tabId === "PartiesTab")
				return qsTr("Parties")
			return qsTr("Files")
		}

		function __tabIcon(tabId) {
			if (tabId === "TermsTab")
				return "Icons/Edit"
			if (tabId === "PartiesTab")
				return "Icons/Organizations"
			return "Icons/Attachment"
		}

		// A part goes under its tab, which is made with its first part
		function addPageOnce(pageId, name, pageComp, icon) {
			if (multiPageView.getIndexById(pageId) >= 0)
				return
			var tabId = multiPageView.__tabOfPage[pageId] || ""
			if (tabId === "") {
				multiPageView.addPage(pageId, name, pageComp, icon)
				return
			}
			if (multiPageView.getIndexById(tabId) < 0)
				multiPageView.addPage(tabId, multiPageView.__tabName(tabId), null, multiPageView.__tabIcon(tabId))
			multiPageView.addSubPage(tabId, pageId, name, pageComp)
		}

		// A tab goes with its last part
		function removeContractPage(pageId) {
			var index = multiPageView.getIndexById(pageId)
			if (index < 0)
				return
			var tabId = multiPageView.__tabOfPage[pageId] || ""
			var selected = multiPageView.currentIndex
			if (selected === index)
				multiPageView.activatePage(0)
			var shownId = multiPageView.currentIndex >= 0 ? multiPageView.pagesModel.get(multiPageView.currentIndex).id : ""
			multiPageView.removePage(pageId)
			if (tabId !== "" && !multiPageView.hasSubPages(tabId))
				multiPageView.removePage(tabId)
			var shownIndex = multiPageView.getIndexById(shownId)
			multiPageView.activatePage(shownIndex >= 0 ? shownIndex : 0)
		}

		// A new contract has its terms only; the stored one has its permissions, documents and journal too.
		// A member sees the terms, the period and the parties only
		function updatePages() {
			multiPageView.addPageOnce("Terms", qsTr("Terms"), termsPageComp, "Icons/Edit")
			multiPageView.addPageOnce("Period", qsTr("Period"), periodPageComp, "Icons/Calendar")
			multiPageView.addPageOnce("Parties", qsTr("Parties"), partiesPageComp, "Icons/Organizations")
			if (!contractView.canViewMembers || !contractView.__hasPartyKind(contractView.contract ? contractView.contract.parties : [], "Group"))
				multiPageView.removeContractPage("Members")
			if (!contractView.canViewMembers || !contractView.__hasPartyKind(contractView.contract ? contractView.contract.parties : [], "Audience"))
				multiPageView.removeContractPage("Audience")
			if (contractView.contract === null || contractView.isMemberView) {
				multiPageView.removeContractPage("SharedDocuments")
				multiPageView.removeContractPage("Responsible")
				multiPageView.removeContractPage("Journal")
			}
			if (contractView.contract === null) {
				multiPageView.removeContractPage("Permissions")
				multiPageView.removeContractPage("Documents")
			}
			if (contractView.isMemberView) {
				multiPageView.removeContractPage("Links")
				multiPageView.removeContractPage("References")
				// What the groups get, read only
				if (contractView.contract !== null) {
					multiPageView.addPageOnce("Permissions", qsTr("Permissions"), permissionsPageComp, "Icons/Key")
					multiPageView.addPageOnce("Documents", qsTr("Contract files"), documentsPageComp, "Icons/Attachment")
				}
				return
			}
			// Group links are computed by the server, not configured by contract editors.
			if (contractView.isInternal)
				multiPageView.removeContractPage("Links")
			else
				multiPageView.addPageOnce("Links", qsTr("Links"), linksPageComp, "Icons/Link")
			multiPageView.addPageOnce("References", qsTr("Other contracts"), referencesPageComp, "Icons/Assignment")
			// The pages of a stored contract follow what it is
			if (contractView.isNew || contractView.contract === null)
				return
			// The rights may come after the pages: the users of the groups and of the list go into the tab Parties,
			// whatever came before them
			var storedParties = contractView.contract.parties || []
			if (contractView.canViewMembers && contractView.__hasPartyKind(storedParties, "Group"))
				multiPageView.addPageOnce("Members", qsTr("Users of the groups"), membersPageComp, "Icons/MultipleUser")
			if (contractView.canViewMembers && contractView.__hasPartyKind(storedParties, "Audience"))
				multiPageView.addPageOnce("Audience", qsTr("Users of the list"), audiencePageComp, "Icons/MultipleUser")
			multiPageView.addPageOnce("Responsible", qsTr("Responsible"), responsiblePageComp, "Icons/Assignment")
			multiPageView.addPageOnce("Permissions", qsTr("Permissions"), permissionsPageComp, "Icons/Key")
			// The files of the contract itself, and the documents of the product the parties share under it
			multiPageView.addPageOnce("Documents", qsTr("Contract files"), documentsPageComp, "Icons/Attachment")
			// The groups of the organization share no documents with it
			if (contractView.contract.isInternal !== true)
				multiPageView.addPageOnce("SharedDocuments", qsTr("Shared documents"), sharedDocumentsPageComp, "Icons/Share")
			else
				multiPageView.removeContractPage("SharedDocuments")
			multiPageView.addPageOnce("Journal", qsTr("Journal"), journalPageComp, "Icons/History")
		}

		onPageLoaded: {
			if (pageItem && typeof pageItem.updateGui === "function")
				pageItem.updateGui()
			// A page shown first puts its fields into the copy: that is no change of the user
			if (!contractView.isDirty)
				contractView.__rebaseline = true
			contractView.markChanged()
		}

		Component.onCompleted: {
			multiPageView.updatePages()
			multiPageView.activatePage(0)
		}
	}

	Component {
		id: termsPageComp

		ContractTermsPage {
			id: contractTermsPage

			editor: contractView

			// The form holds the name, so the requirement lives with the page
			PageRequirement {
				pageView: multiPageView
				pageId: "Terms"
				name: qsTr("Name")
				isMissing: contractTermsPage.nameMissing
			}
		}
	}

	Component {
		id: periodPageComp

		ContractPeriodPage {
			editor: contractView
		}
	}

	Component {
		id: partiesPageComp

		ContractPartiesPage {
			editor: contractView

			onPermissionsRequested: {
				var pageIndex = multiPageView.getIndexById("Permissions")
				if (pageIndex >= 0)
					multiPageView.activatePage(pageIndex)
			}

			onAddPartyRequested: {
				contractView.openPartyChoice()
			}

			onAddPartyByCodeRequested: {
				// The server adds the party to the saved terms: the edits are saved first
				if (contractView.isDirty) {
					PopupManager.addWarningMessage(qsTr("Save the changes first: a party found by its code is added to the saved terms."), true)
					return
				}
				ModalDialogManager.openDialog(partyDialogComp, {"byCode": true, "roles": contractView.roles(true)})
			}

			onPartyRoleRequested: {
				var party = contractView.__findParty(contractView.parties, tenantId)
				if (party)
					ModalDialogManager.openDialog(partyDialogComp, {"fixedTenantId": party.tenantId, "fixedTenantName": party.tenantName,
																	"initialRoleId": party.roleId || "", "roles": contractView.roles(true)})
			}

			onAudienceRequested: {
				contractView.addAudienceParty()
			}

			onGroupsRequested: {
				ModalDialogManager.openDialog(groupPartiesPopupComp, {"x": popupX, "y": popupY, "preselectedIds": contractView.groupPartyIds()})
			}
		}
	}

	// The groups of the organization chosen as the parties
	Component {
		id: groupPartiesPopupComp

		ReceivedGroupsPopup {
			id: groupPartiesPopup
			dataProvider: contractView.tenantApiClient ? contractView.tenantApiClient.groupsMultiSelectDataProvider : null
			title: qsTr("Groups bound by the contract")
			// The draft is saved by the button Save of the card
			acceptText: qsTr("Apply")

			// The names of the groups ticked in the popup
			property var groupNames: ({})

			onItemSelected: {
				var item = groupPartiesPopup.getItem(index)
				if (item)
					groupPartiesPopup.groupNames[itemId] = item.title || itemId
			}

			onSaveRequested: {
				contractView.setGroupParties(groupIds, groupPartiesPopup.groupNames)
			}
		}
	}

	Component {
		id: linksPageComp

		ContractLinksPage {
			editor: contractView
		}
	}

	Component {
		id: permissionsPageComp

		ContractPermissionsPage {
			editor: contractView

			onAddAllocationRequested: {
				var partners = contractView.linkedPartners()
				if (partners.length === 0) {
					PopupManager.addWarningMessage(contractView.isInternal
						? qsTr("No group can receive permissions. Check the saved groups and your right to change organization groups.")
						: qsTr("Your organization is linked with no party yet: the permissions are given within a saved link (page Links)."), true)
					return
				}
				ModalDialogManager.openDialog(allocationDialogComp, {"partners": partners,
															 "personalAcceptanceRequired": contractView.contract.personalAcceptanceRequired === true,
																	 "tenantApiClient": contractView.tenantApiClient,
																	 "contractsApiClient": contractView.contractsApiClient,
																	 "tenantId": contractView.tenantId,
																	 "templateRoles": ContractTexts.templateRoles(contractView.contractsApiClient ? contractView.contractsApiClient.partyRoles : [],
																												  contractView.tenantId)})
			}
		}
	}

	Component {
		id: referencesPageComp

		ContractReferencesPage {
			editor: contractView

			onAddReferenceRequested: {
				contractView.openReferenceDialog()
			}
		}
	}

	Component {
		id: documentsPageComp

		ContractDocumentsPage {
			editor: contractView
		}
	}

	// The documents of the product the parties share with each other under the contract
	Component {
		id: sharedDocumentsPageComp

		TenantDocumentSharesPage {
			contractId: contractView.contractId
			privateInfo: contractView.privateInfo
		}
	}

	Component {
		id: responsiblePageComp

		Item {
			id: responsiblePage

			anchors.fill: parent

			readonly property bool canAssign: contractView.canEdit && contractView.privateInfo !== null && !contractView.isBusy
			// The chosen member; empty for the organization owner
			property string chosenUserId: contractView.responsibleUserId
			property string chosenUserName: responsiblePage.assignedName()

			// A person is assigned also when the name cannot be read: the field must not look empty
			function assignedName() {
				return contractView.isResponsibleReadFailed ? contractView.responsibleUserId : contractView.responsibleUserName
			}

			function showAssignedName() {
				if (responsiblePage.chosenUserId === contractView.responsibleUserId)
					responsiblePage.chosenUserName = responsiblePage.assignedName()
			}

			Connections {
				target: contractView

				function onResponsibleUserIdChanged() {
					responsiblePage.chosenUserId = contractView.responsibleUserId
					responsiblePage.showAssignedName()
				}

				// The name is read by the card; the members are offered here a portion at a time
				function onResponsibleUserNameChanged() {
					responsiblePage.showAssignedName()
				}

				function onIsResponsibleReadFailedChanged() {
					responsiblePage.showAssignedName()
				}
			}

			OrganizationMemberDataProvider {
				id: responsibleProvider
				apiClient: contractView.tenantApiClient
				tenantId: contractView.tenantId
				membersOnly: true
			}

			Column {
				anchors.top: parent.top
				anchors.left: parent.left
				anchors.margins: Style.marginXL
				width: Math.min(responsiblePage.width - 2 * Style.marginXL, Style.contentWidthMax)
				spacing: Style.marginL

				BaseText {
					width: parent.width
					wrapMode: Text.WordWrap
					font.pixelSize: Style.fontSizeS
					color: Style.subtitleColor
					text: qsTr("Contract notifications for this organization go to the responsible person. If nobody is assigned, the organization owner receives them.")
				}

				GroupElementView {
					width: parent.width

					CollectionSelectElementView {
						id: responsibleInput
						objectName: "ContractResponsibleSelect"
						name: qsTr("Responsible person")
						placeHolderText: qsTr("Organization owner (default)")
						filterPlaceholder: qsTr("Name")
						changeable: responsiblePage.canAssign
						clearable: true
						dataProvider: responsibleProvider
						selectedId: responsiblePage.chosenUserId
						selectedText: responsiblePage.chosenUserName
						onItemSelected: {
							responsiblePage.chosenUserName = item ? (item.name || "") : ""
							responsiblePage.chosenUserId = itemId
						}
					}
				}

				Item {
					width: parent.width
					height: saveResponsibleButton.height
					visible: contractView.canEdit

					Button {
						id: saveResponsibleButton
						objectName: "ContractResponsibleSave"
						anchors.right: parent.right
						variant: "primary"
						text: qsTr("Save")
						enabled: responsiblePage.canAssign && responsiblePage.chosenUserId !== contractView.responsibleUserId
						onClicked: contractView.setResponsibleUser(responsiblePage.chosenUserId)
					}
				}
			}
		}
	}

	Component {
		id: journalPageComp

		ContractJournalPage {
			editor: contractView
		}
	}

	Component {
		id: membersPageComp

		ContractMembersPage {
			editor: contractView
		}
	}

	Component {
		id: audiencePageComp

		ContractAudiencePage {
			editor: contractView
		}
	}

	// --- Dialogs ---

	Component {
		id: partyDialogComp

		ContractPartyDialog {
			id: partyDialog
			title: partyDialog.fixedTenantId !== "" ? qsTr("Role of the party") : qsTr("Add party")
			onFinished: {
				var content = partyDialog.contentItem
				if (buttonId != Enums.ok || !content)
					return
				if (partyDialog.byCode) {
					contractView.__busy = true
					contractView.contractsApiClient.addPartyByCode(contractView.tenantId, contractView.__currentId, contractView.contract.revision || 0,
																	content.code, content.roleId)
				}
				else if (partyDialog.fixedTenantId !== "") {
					contractView.setPartyRole(content.tenantId, content.roleId, content.roleName)
				}
				else {
					contractView.addParty(content.tenantId, content.tenantName, content.roleId, content.roleName)
				}
			}
		}
	}

	Component {
		id: reasonDialogComp

		ContractReasonDialog {
			id: reasonDialog
			property string command: ""
			title: reasonDialog.command === "CancelContract" ? qsTr("Withdraw the offer")
				: reasonDialog.command === "RequestContractChanges" ? qsTr("Ask for changes")
				: reasonDialog.command === "DeclineContract" ? qsTr("Decline the contract")
				: reasonDialog.command === "DeclineTerms" ? qsTr("Decline the terms") : qsTr("Contract")
			// A refusal or a withdrawal is not taken back
			okVariant: reasonDialog.command === "DeclineContract" || reasonDialog.command === "CancelContract" ? "danger" : "primary"
			reasonDescription: qsTr("All parties see it")
			onFinished: {
				if (buttonId != Enums.ok || !reasonDialog.contentItem)
					return
				if (reasonDialog.command === "DeclineTerms")
					contractView.answerTerms(false, reasonDialog.contentItem.reason)
				else
					contractView.run(reasonDialog.command, reasonDialog.contentItem.reason)
			}
		}
	}

	Component {
		id: noticeDialogComp

		ContractReasonDialog {
			id: noticeDialog
			title: contractView.contract && contractView.contract.number ? qsTr("Leave contract %1").arg(contractView.contract.number) : qsTr("Give notice")
			message: qsTr("The organization leaves the contract when the notice period ends. The other parties are told now.")
			okText: qsTr("Send notice")
			okVariant: "danger"
			reasonDescription: qsTr("All parties see it")
			regularChoiceText: contractView.__noticeChoiceText()
			isReasonRequired: false
			showImmediate: true
			onFinished: {
				var content = noticeDialog.contentItem
				if (buttonId != Enums.ok || !content)
					return
				contractView.__busy = true
				contractView.contractsApiClient.giveNotice(contractView.tenantId, contractView.__currentId, content.reason, content.isImmediate)
			}
		}
	}

	// The empty fields and the state of a new contract are not shown for one that is not read yet
	Rectangle {
		anchors.fill: parent
		z: 1
		visible: contractView.contractId !== "" && contractView.contract === null
		color: Style.dialogBackgroundColor

		Loading {
			anchors.fill: parent
			visible: contractView.__readError === ""
		}

		BaseText {
			anchors.centerIn: parent
			width: parent.width - 2 * Style.marginXL
			horizontalAlignment: Text.AlignHCenter
			wrapMode: Text.WordWrap
			text: contractView.__readError
		}
	}

	Component {
		id: signDialogComp

		ContractSignDialog {
			id: signDialog
			title: contractView.contract && contractView.contract.number ? qsTr("Sign contract %1").arg(contractView.contract.number) : qsTr("Sign the contract")
			onFinished: {
				var content = signDialog.contentItem
				if (buttonId != Enums.ok || !content)
					return
				contractView.__busy = true
				// The revision the user was shown, not the current one: terms changed meanwhile are refused by the server
				contractView.contractsApiClient.signContract(contractView.tenantId, contractView.__currentId, signDialog.revision, content.position)
			}
		}
	}

	Component {
		id: allocationDialogComp

		ContractAllocationDialog {
			id: allocationDialog
			title: qsTr("Give permissions")
			onFinished: {
				var content = allocationDialog.contentItem
				if (buttonId != Enums.ok || !content)
					return
				contractView.givePermissions(content.granteeTenantId, content.templateRoleId, content.permissionIds, content.validUntil(), content.comment)
			}
		}
	}

	Component {
		id: referenceDialogComp

		ContractReferenceDialog {
			id: referenceDialog
			title: qsTr("Link to a contract")
			onFinished: {
				var content = referenceDialog.contentItem
				if (buttonId != Enums.ok || !content || content.contractId === "")
					return
				contractView.addReference(content.contractId, content.contractNumber, content.contractName, content.referenceType)
			}
		}
	}

	property Component __attachmentExportDialogComp: Component {
		FileExportDialog {
			id: exportDialog
			title: qsTr("Save document")

			onAccepted: contractView.__finishAttachmentExport(exportDialog)
			onRejected: contractView.__finishAttachmentExport(exportDialog)
		}
	}
}
