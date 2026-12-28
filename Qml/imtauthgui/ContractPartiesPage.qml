// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcontrols 1.0
import imtauthgui 1.0

/**
 * ContractPartiesPage
 *
 * The parties of a contract with their roles and states, and the signature each one gave.
 * A page of ContractView: the parties are the list of the view, changed through the view.
 */
Item {
	id: partiesPage

	anchors.fill: parent

	// ContractView
	property var editor: null

	readonly property bool __isEditable: partiesPage.editor ? partiesPage.editor.isEditable : false

	signal addPartyRequested()
	signal addPartyByCodeRequested()
	signal partyRoleRequested(string tenantId)
	signal permissionsRequested()
	// The groups of the organization are chosen in a popup at this point
	signal groupsRequested(real popupX, real popupY)
	// The contract gets a list of users
	signal audienceRequested()

	readonly property var partyRows: partiesPage.__partyRows(partiesPage.editor ? partiesPage.editor.parties : [], partiesPage.editor ? partiesPage.editor.contract : null)

	// When the party signed; who signed is in the journal
	function __signedText(party) {
		var signatures = party.signatures || []
		return signatures.length > 0 ? ContractTexts.dateText(signatures[signatures.length - 1].signedAt) : ""
	}

	// The parties of the working copy; their states and signatures are the stored ones, so they follow the others while the user edits
	function __partyRows(parties, contract) {
		var rows = []
		for (var i = 0; i < parties.length; i++) {
			var party = parties[i]
			var stored = partiesPage.editor ? partiesPage.editor.contractParty(party.tenantId) : null
			var facts = stored !== null ? stored : party
			var isMe = partiesPage.editor && party.tenantId === partiesPage.editor.tenantId
			var isAudience = party.kind === "Audience"
			var isGroup = party.kind === "Group" || isAudience
			var notes = []
			if (facts.stateComment)
				notes.push(facts.stateComment)
			if (facts.withdrawAt)
				notes.push((new Date(facts.withdrawAt) > new Date() ? qsTr("leaves on %1") : qsTr("left on %1")).arg(ContractTexts.dateText(facts.withdrawAt)))
			if (facts.frameworkEndAt)
				notes.push(qsTr("the framework contract ends on %1").arg(ContractTexts.dateText(facts.frameworkEndAt)))
			rows.push({"id": party.tenantId,
					   "organization": isAudience ? qsTr("Users of the list")
								: (party.tenantName || party.tenantId) + (isMe ? " " + qsTr("(you)") : "") + (isGroup ? " " + qsTr("(group)") : ""),
					   "role": isGroup ? qsTr("Not applicable") : (party.roleName || ""),
					   "state": isAudience ? ((contract === null || contract.personalAcceptanceRequired === true) ? qsTr("Each user accepts") : qsTr("Signed automatically, a user may refuse"))
								: isGroup ? ((contract === null || contract.personalAcceptanceRequired === true) ? qsTr("Each member accepts") : qsTr("No acceptance required"))
								: partiesPage.editor && partiesPage.editor.isSubmitted ? ContractTexts.partyStateText(facts.state) : qsTr("Not sent yet"),
					   "signed": partiesPage.__signedText(facts),
					   "channel": isGroup ? "" : ContractTexts.channelText(party.channel),
					   "notes": notes.join(" · "),
					   "isMe": isMe,
					   "isGroup": isGroup})
		}
		return rows
	}

	Column {
		id: headerColumn

		anchors.top: parent.top
		anchors.topMargin: Style.marginXL
		anchors.left: parent.left
		anchors.leftMargin: Style.marginXL
		anchors.right: parent.right
		anchors.rightMargin: Style.marginXL

		spacing: Style.marginM

		Item {
			width: parent.width
			height: Math.max(descriptionText.height, partyButtons.height)

			BaseText {
				id: descriptionText
				anchors.left: parent.left
				anchors.right: partyButtons.left
				anchors.rightMargin: Style.marginL
				anchors.verticalCenter: parent.verticalCenter
				wrapMode: Text.WordWrap
				text: partiesPage.editor && partiesPage.editor.isInternal
					  ? (partiesPage.editor.hasAudience
						 ? (qsTr("The list of the users and the groups receive permissions, not party roles.") + " "
							+ (partiesPage.editor.isNew || partiesPage.editor.isDirty
							   ? qsTr("Save the draft, then add the users on Users of the list and choose what they receive on Permissions.")
							   : qsTr("Who is in the list is on Users of the list; what they receive is on Permissions.")))
						 : (qsTr("Groups receive permissions, not party roles. Adding a group here does not grant access.") + " "
							+ (partiesPage.editor.isNew || partiesPage.editor.isDirty
							   ? qsTr("Save the draft, then open Permissions to choose what each group receives.")
							   : qsTr("Open Permissions to see or change what each group receives."))))
					  : partiesPage.__isEditable && partiesPage.partyRows.length < 2
					  ? (AuthorizationController.connectionCodesEnabled
						 ? qsTr("Add the other organizations of the contract: a partner from the address book, or, once the draft is saved, any organization by its connection code. Or bind groups of your organization, or a list of users.")
						 : qsTr("Add the other organizations of the contract: a partner from the address book. Or bind groups of your organization, or a list of users."))
					  : qsTr("The organizations bound by the contract. Each one signs it for itself: one signature of a user with the right to sign is enough.")
				font.pixelSize: Style.fontSizeS
				color: Style.inactiveTextColor
			}

			Row {
				id: partyButtons
				anchors.right: parent.right
				anchors.verticalCenter: parent.verticalCenter
				spacing: Style.marginS
				Button {
					objectName: "GroupContractOpenPermissions"
					text: qsTr("Open Permissions")
					visible: partiesPage.editor && partiesPage.editor.isInternal && !partiesPage.editor.isNew
						&& !partiesPage.editor.isDirty
					onClicked: partiesPage.permissionsRequested()
				}

				Button {
					variant: "primary"
					text: qsTr("Add party")
					visible: partiesPage.__isEditable && !partiesPage.editor.isInternal
					onClicked: {
						partiesPage.addPartyRequested()
					}
				}

				Button {
					objectName: "ContractAddPartyByCode"
					text: qsTr("Add by code")
					visible: AuthorizationController.connectionCodesEnabled && partiesPage.__isEditable && !partiesPage.editor.isNew && !partiesPage.editor.isInternal
					onClicked: {
						partiesPage.addPartyByCodeRequested()
					}
				}

				// A contract binds either partners, or groups of the organization and a list of users
				Button {
					objectName: "ContractAddAudienceParty"
					text: qsTr("Users...")
					tooltipText: qsTr("A list of users: members of the organization and users it created, each answering for itself")
					visible: partiesPage.__isEditable && !partiesPage.editor.hasPartners && !partiesPage.editor.hasAudience
					onClicked: {
						partiesPage.audienceRequested()
					}
				}

				Button {
					id: groupsButton
					text: qsTr("Groups...")
					visible: partiesPage.__isEditable && !partiesPage.editor.hasPartners
					onClicked: {
						let point = groupsButton.mapToItem(null, 0, groupsButton.height)
						partiesPage.groupsRequested(point.x, point.y)
					}
				}
			}
		}
	}

	Table {
		id: partiesTable

		anchors.top: headerColumn.bottom
		anchors.topMargin: Style.marginM
		anchors.left: parent.left
		anchors.leftMargin: Style.marginXL
		anchors.right: parent.right
		anchors.rightMargin: Style.marginXL
		anchors.bottom: parent.bottom
		anchors.bottomMargin: Style.marginXL

		selectable: false
		elements: partiesPage.partyRows
	}

	TableHeaders {
		id: partiesHeaders

		Component.onCompleted: {
			addHeader("organization", qsTr("Party"), false, false)
			addHeader("role", qsTr("Role"), false, false)
			addHeader("state", qsTr("State"), false, false)
			addHeader("signed", qsTr("Signed"), false, false)
			addHeader("channel", qsTr("Found by"), false, false)
			addHeader("notes", qsTr("Notes"), false, false)
			addHeader("actions", "", false, false)
			partiesTable.setColumnContentById("actions", partyActionsComp)
			partiesTable.headers = partiesHeaders

			// The menu button needs its own width only, the rest goes to the text columns
			partiesTable.setWidth()
			let actionsIndex = partiesTable.getHeaderIndex("actions")
			if (actionsIndex >= 0 && partiesTable.widthDecorator.getItemsCount() > actionsIndex){
				partiesTable.widthDecorator.setData("Width", Style.controlHeightM + Style.marginM, actionsIndex)
				partiesTable.widthDecorator.setData("WidthPercent", -1, actionsIndex)
				partiesTable.setWidth()
			}
		}
	}

	property string menuTenantId: ""

	function showPartyActions(tenantId, isMe, isGroup, menuX, menuY) {
		partiesPage.menuTenantId = tenantId
		partyActionsModel.clear()
		// A group has no role
		if (!isGroup)
			partyActionsModel.append({"id": "Role", "name": qsTr("Change role..."), "icon": "", "isEnabled": true})
		if (!isMe)
			partyActionsModel.append({"id": "Remove", "name": qsTr("Remove"), "icon": "", "isEnabled": true})
		ModalDialogManager.openDialog(partyActionsPopupComp, {"x": menuX, "y": menuY, "model": partyActionsModel})
	}

	function runPartyAction(commandId) {
		if (commandId === "Role")
			partiesPage.partyRoleRequested(partiesPage.menuTenantId)
		else if (commandId === "Remove")
			partiesPage.editor.removeParty(partiesPage.menuTenantId)
	}

	ListModel {
		id: partyActionsModel
	}

	Component {
		id: partyActionsPopupComp

		PopupMenuDialog {
			onFinished: {
				partiesPage.runPartyAction(commandId)
			}
		}
	}

	Component {
		id: partyActionsComp

		TableCellDelegateBase {
			id: partyActions

			readonly property var rowData: partyActions.getRowData()
			readonly property string tenantId: partyActions.rowData ? (partyActions.rowData.id || "") : ""
			readonly property bool isMe: partyActions.rowData ? partyActions.rowData.isMe === true : false
			readonly property bool isGroup: partyActions.rowData ? partyActions.rowData.isGroup === true : false

			ToolButton {
				id: partyActionsButton
				anchors.centerIn: parent
				visible: partiesPage.__isEditable && partyActions.tenantId !== ""
				tooltipText: qsTr("Actions")
				iconSource: "qrc:/" + Style.getIconPath("Icons/More", Icon.State.On, Icon.Mode.Normal)
				decorator: Component {
					ToolButtonDecorator {
						color: "transparent"
						icon.width: Style.iconSizeXS
					}
				}

				onClicked: {
					// The menu ends at the button, so it stays inside the window at the right edge
					let point = partyActionsButton.mapToItem(null, partyActionsButton.width - Style.sizeHintXXS, partyActionsButton.height)
					partiesPage.showPartyActions(partyActions.tenantId, partyActions.isMe, partyActions.isGroup, point.x, point.y)
				}
			}
		}
	}
}
