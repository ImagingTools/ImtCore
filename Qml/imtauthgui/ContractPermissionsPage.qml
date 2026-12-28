// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcontrols 1.0
import imtcolgui 1.0
import imtauthgui 1.0

/**
 * ContractPermissionsPage
 *
 * The permissions the parties give each other within the links of a contract. Each party gives and takes back
 * its own permissions; the one receiving them chooses which of its groups get them: for one allocation,
 * for the contract, or for all contracts of the organization. While nothing is chosen, nobody gets them.
 * A page of ContractView: the permissions are the ones of the stored contract.
 */
Item {
	id: permissionsPage

	anchors.fill: parent

	// ContractView
	property var editor: null

	readonly property bool __canGive: permissionsPage.editor ? permissionsPage.editor.canChangeOwnPermissions : false
	// The receiver chooses its groups once the contract is sent, so the permissions work from the day it comes into force
	readonly property bool __isOpen: permissionsPage.editor !== null && permissionsPage.editor.isSubmitted
		&& ["Cancelled", "Expired", "Terminated", "Superseded"].indexOf(permissionsPage.editor.contractState) < 0
	readonly property bool __canChooseGroups: permissionsPage.__isOpen && permissionsPage.editor.canDistribute

	signal addAllocationRequested()

	readonly property var __allocations: permissionsPage.editor && permissionsPage.editor.contract ? (permissionsPage.editor.contract.allocations || []) : []
	readonly property var allocationRows: permissionsPage.__allocationRows(permissionsPage.__allocations,
																		  permissionsPage.editor ? permissionsPage.editor.privateInfo : null,
																		  permissionsPage.__catalog,
																		  permissionsPage.__groupItems)
	// The permissions of the product, for their names
	readonly property var __catalog: permissionsPage.editor && permissionsPage.editor.tenantApiClient ? permissionsPage.editor.tenantApiClient.allPermissions : []
	// The groups of the organization, for their names
	readonly property var __groupProvider: permissionsPage.editor && permissionsPage.editor.tenantApiClient ? permissionsPage.editor.tenantApiClient.groupListDataProvider : null
	readonly property var __groupItems: permissionsPage.__groupProvider ? permissionsPage.__groupProvider.items : []

	// The permissions the partners gave the organization that no group of it gets
	readonly property int __unassignedCount: permissionsPage.__unassignedPermissionCount(permissionsPage.__allocations,
																						 permissionsPage.editor ? permissionsPage.editor.privateInfo : null)
	readonly property bool __hasReceived: permissionsPage.__receivedCount(permissionsPage.__allocations) > 0

	Component.onCompleted: {
		// The names of the permissions; one request at a time, the provider keeps one pending request
		if (permissionsPage.editor && permissionsPage.editor.tenantApiClient)
			permissionsPage.editor.tenantApiClient.fetchAllPermissions()
		// A user of a group reads what the groups get: the groups of the organization are no business of the user
		if (permissionsPage.__groupProvider && permissionsPage.__groupItems.length === 0 && !permissionsPage.editor.isMemberView)
			permissionsPage.__groupProvider.fetch("")
	}

	function __receivedCount(allocations) {
		var count = 0
		for (var i = 0; i < allocations.length; i++) {
			if (permissionsPage.editor && allocations[i].granteeTenantId === permissionsPage.editor.tenantId)
				count++
		}
		return count
	}

	function __unassignedPermissionCount(allocations, privateInfo) {
		if (!permissionsPage.__isOpen || !privateInfo)
			return 0
		var permissionIds = []
		for (var i = 0; i < allocations.length; i++) {
			var allocation = allocations[i]
			if (allocation.granteeTenantId !== permissionsPage.editor.tenantId)
				continue
			if (permissionsPage.editor.allocationGroupIds(allocation.allocationId).length > 0)
				continue
			var ids = allocation.permissionIds || []
			for (var p = 0; p < ids.length; p++) {
				if (permissionIds.indexOf(ids[p]) < 0)
					permissionIds.push(ids[p])
			}
		}
		return permissionIds.length
	}

	function __sourceText(source) {
		if (source === "Allocation")
			return qsTr("own")
		return source === "Contract" ? qsTr("as in the contract") : qsTr("as in the organization")
	}

	function __openGroupsPopup(button, values) {
		var point = button.mapToItem(null, 0, button.height)
		values["x"] = point.x
		values["y"] = point.y
		ModalDialogManager.openDialog(groupsPopupComp, values)
	}

	// The name of a single permission, the count of several ones: a click shows them all. With the role of the parties giving them
	function __permissionsText(allocation, catalog) {
		if (!allocation.templateRoleId || allocation.templateRoleId === "") {
			var ids = allocation.permissionIds || []
			return ids.length > 1 ? qsTr("%1 permissions").arg(ids.length) : ContractTexts.permissionNames(ids, catalog)
		}
		var roleName = allocation.templateRoleName || allocation.templateRoleId
		var count = (allocation.permissionIds || []).length
		if (count === 1)
			return qsTr("1 permission (role %1)").arg(roleName)
		return count > 0 ? qsTr("%1 permissions (role %2)").arg(count).arg(roleName) : qsTr("Nothing for now (role %1)").arg(roleName)
	}

	// The whole list: a party reads what is given before it signs
	function __showPermissions(row) {
		var texts = [qsTr("%1 gives to %2").arg(row.grantor).arg(row.grantee)]
		if (row.validUntil !== "")
			texts.push(qsTr("until %1").arg(row.validUntil))
		if (row.comment !== "")
			texts.push(row.comment)
		ModalDialogManager.openDialog(detailsDialogComp, {"description": texts.join(" · "), "catalog": permissionsPage.__catalog,
									  "permissionIds": permissionsPage.__allocations[row.index].permissionIds || []})
	}

	function __stateText(allocation) {
		if (allocation.isInForce)
			return qsTr("In force")
		var contract = permissionsPage.editor.contract
		if (!contract || !contract.signedAt)
			return qsTr("Once all parties sign")
		return permissionsPage.editor.contractState === "Signed" ? qsTr("Once the contract comes into force") : qsTr("Not in force")
	}

	// The receiver chooses its groups and only it sees them; where the choice comes from is told
	function __groupsText(allocation, isReceived, groupItems) {
		// A group of the organization and the users of a list take the permissions themselves: no receiver chooses groups
		var grantee = permissionsPage.editor.contractParty(allocation.granteeTenantId)
		if (grantee && (grantee.kind === "Group" || grantee.kind === "Audience"))
			return ""
		if (!isReceived)
			return qsTr("Set by receiver")
		var groupIds = permissionsPage.editor.allocationGroupIds(allocation.allocationId)
		var source = permissionsPage.editor.allocationGroupsSource(allocation.allocationId)
		return ContractTexts.groupsText(groupIds, groupItems) + " (" + permissionsPage.__sourceText(source) + ")"
	}

	// Who loses the permissions taken back: the users of the list or the members of a group of the organization, or the partner
	function __takeBackText(granteeTenantId) {
		var grantee = permissionsPage.editor.contractParty(granteeTenantId)
		if (grantee && grantee.kind === "Audience")
			return qsTr("Take back these permissions? The users of the list lose them at once.")
		if (grantee && grantee.kind === "Group")
			return qsTr("Take back these permissions? The members of the group lose them at once.")
		return qsTr("Take back these permissions? The members of the other organization lose them at once.")
	}

	function __allocationRows(allocations, privateInfo, catalog, groupItems) {
		var rows = []
		for (var i = 0; i < allocations.length; i++) {
			var allocation = allocations[i]
			var isReceived = allocation.granteeTenantId === permissionsPage.editor.tenantId
			var isGiven = allocation.grantorTenantId === permissionsPage.editor.tenantId
			rows.push({"id": String(i),
					   "index": i,
					   "allocationId": allocation.allocationId || "",
					   "granteeTenantId": allocation.granteeTenantId || "",
					   "grantor": permissionsPage.editor.partyName(allocation.grantorTenantId),
					   "grantee": permissionsPage.editor.partyName(allocation.granteeTenantId),
					   "permissions": permissionsPage.__permissionsText(allocation, catalog || []),
					   "validUntil": ContractTexts.dateText(allocation.validUntil),
					   "groups": permissionsPage.__groupsText(allocation, isReceived, groupItems || []),
					   "state": permissionsPage.__stateText(allocation),
					   "comment": allocation.comment || "",
					   "isReceived": isReceived,
					   "isGiven": isGiven})
		}
		return rows
	}

	Item {
		id: headerItem

		anchors.top: parent.top
		anchors.topMargin: Style.marginXL
		anchors.left: parent.left
		anchors.leftMargin: Style.marginXL
		anchors.right: parent.right
		anchors.rightMargin: Style.marginXL

		height: Math.max(descriptionText.height, addButton.height)

		BaseText {
			id: descriptionText
			anchors.left: parent.left
			anchors.right: addButton.left
			anchors.rightMargin: Style.marginL
			anchors.verticalCenter: parent.verticalCenter
			wrapMode: Text.WordWrap
			text: (permissionsPage.allocationRows.length === 0 ? qsTr("No permissions are given yet.") + " " : "")
				+ (permissionsPage.editor && permissionsPage.editor.isInternal
				   ? (permissionsPage.editor.hasAudience
					  ? (permissionsPage.editor.contract && permissionsPage.editor.contract.personalAcceptanceRequired === true
						 ? qsTr("The users of the list receive the permissions given to the list while the contract is in force, once they accept its terms.")
						 : qsTr("The users of the list receive the permissions given to the list while the contract is in force. No personal acceptance is required."))
					  : (permissionsPage.editor.contract && permissionsPage.editor.contract.personalAcceptanceRequired === true
						 ? qsTr("Group members receive only the permissions granted to their group, while the contract is in force and after accepting its terms.")
						 : qsTr("Group members receive only the permissions granted to their group, while the contract is in force. No personal acceptance is required.")))
				   : qsTr("Each party gives its own permissions to the parties it is linked with, and may take them back at any time. The receiver chooses which of its groups get them: for all its contracts, for this contract, or for one allocation (button Groups). While the contract is in force, the members of these groups work in the organization of the giver. Only the receiver sees and chooses its groups."))
			font.pixelSize: Style.fontSizeS
			color: Style.inactiveTextColor
		}

		Button {
			id: addButton
			anchors.right: parent.right
			anchors.verticalCenter: parent.verticalCenter
			visible: permissionsPage.__canGive
			variant: "primary"
			text: qsTr("Give permissions")
			onClicked: {
				permissionsPage.addAllocationRequested()
			}
		}
	}

	// Who of the organization gets what the partners give under this contract
	Item {
		id: receivedItem

		anchors.top: headerItem.bottom
		anchors.topMargin: receivedItem.visible ? Style.marginM : 0
		anchors.left: headerItem.left
		anchors.right: headerItem.right

		visible: permissionsPage.__hasReceived && permissionsPage.editor !== null && permissionsPage.editor.isSubmitted
		height: receivedItem.visible ? Math.max(receivedText.height, changeReceivedButton.height) : 0

		BaseText {
			id: receivedText
			anchors.left: parent.left
			anchors.right: changeReceivedButton.left
			anchors.rightMargin: Style.marginL
			anchors.verticalCenter: parent.verticalCenter
			wrapMode: Text.WordWrap
			text: permissionsPage.editor
				  ? qsTr("Who of us gets what the partners give: %1 (%2)")
					.arg(ContractTexts.groupsText(permissionsPage.editor.contractReceivedGroupIds, permissionsPage.__groupItems))
					.arg(permissionsPage.editor.isContractGroupsChosen ? qsTr("chosen for this contract") : qsTr("as in the organization"))
				  : ""
		}

		Button {
			id: changeReceivedButton
			anchors.right: parent.right
			anchors.verticalCenter: parent.verticalCenter
			visible: permissionsPage.__canChooseGroups
			text: qsTr("Change")
			onClicked: {
				permissionsPage.__openGroupsPopup(changeReceivedButton, {"level": "Contract",
												  "inheritText": permissionsPage.editor.isContractGroupsChosen ? qsTr("As in the organization") : "",
												  "preselectedIds": permissionsPage.editor.contractReceivedGroupIds})
			}
		}
	}

	// The partners gave permissions nobody of the organization gets
	Rectangle {
		id: unassignedBanner

		anchors.top: receivedItem.bottom
		anchors.topMargin: unassignedBanner.visible ? Style.marginM : 0
		anchors.left: headerItem.left
		anchors.right: headerItem.right

		visible: permissionsPage.__unassignedCount > 0
		height: unassignedBanner.visible ? unassignedColumn.height + 2 * Style.marginM : 0
		radius: Style.radiusL
		color: Style.attentionSubtleColor
		border.width: 1
		border.color: Style.attentionColor

		Column {
			id: unassignedColumn

			anchors.left: parent.left
			anchors.leftMargin: Style.marginM
			anchors.right: parent.right
			anchors.rightMargin: Style.marginM
			anchors.verticalCenter: parent.verticalCenter
			spacing: Style.marginM

			BaseText {
				width: parent.width
				wrapMode: Text.WordWrap
				text: (permissionsPage.__unassignedCount === 1
					   ? qsTr("The partners gave 1 permission, but nobody here gets it yet.")
					   : qsTr("The partners gave %1 permissions, but nobody here gets them yet.").arg(permissionsPage.__unassignedCount))
					+ (permissionsPage.__canChooseGroups ? "" : " " + qsTr("A member allowed to distribute the permissions of contracts chooses the groups."))
			}

			Row {
				visible: permissionsPage.__canChooseGroups
				spacing: Style.marginM

				Button {
					id: contractGroupsButton
					variant: "primary"
					text: qsTr("Choose groups for this contract")
					onClicked: {
						permissionsPage.__openGroupsPopup(contractGroupsButton, {"level": "Contract", "inheritText": "",
														  "preselectedIds": permissionsPage.editor.contractReceivedGroupIds})
					}
				}

				Button {
					id: organizationGroupsButton
					text: qsTr("Set for the whole organization")
					onClicked: {
						permissionsPage.__openGroupsPopup(organizationGroupsButton, {"level": "Organization", "inheritText": "",
														  "preselectedIds": permissionsPage.editor.organizationReceivedGroupIds})
					}
				}
			}
		}
	}

	Table {
		id: allocationsTable

		anchors.top: unassignedBanner.bottom
		anchors.topMargin: Style.marginM
		anchors.left: parent.left
		anchors.leftMargin: Style.marginXL
		anchors.right: parent.right
		anchors.rightMargin: Style.marginXL
		anchors.bottom: parent.bottom
		anchors.bottomMargin: Style.marginXL

		visible: permissionsPage.allocationRows.length > 0
		selectable: false
		elements: permissionsPage.allocationRows
	}

	TableHeaders {
		id: allocationsHeaders

		Component.onCompleted: {
			addHeader("grantor", qsTr("Gives"), false, false)
			addHeader("grantee", qsTr("Receives"), false, false)
			addHeader("permissions", qsTr("Permissions"), false, false)
			addHeader("validUntil", qsTr("Until"), false, false)
			addHeader("groups", qsTr("Groups"), false, false)
			addHeader("state", qsTr("State"), false, false)
			addHeader("actions", "", false, false)
			allocationsTable.setColumnContentById("permissions", permissionsLinkComp)
			allocationsTable.setColumnContentById("actions", allocationActionsComp)
			allocationsTable.headers = allocationsHeaders

			// The permissions and the state get the widest columns (they name the role of the parties), the buttons their own width only
			allocationsTable.setWidth()
			let permissionsIndex = allocationsTable.getHeaderIndex("permissions")
			let actionsIndex = allocationsTable.getHeaderIndex("actions")
			let groupsIndex = allocationsTable.getHeaderIndex("groups")
			let stateIndex = allocationsTable.getHeaderIndex("state")
			let untilIndex = allocationsTable.getHeaderIndex("validUntil")
			if (permissionsIndex >= 0 && actionsIndex >= 0 && groupsIndex >= 0 && stateIndex >= 0 && untilIndex >= 0
					&& allocationsTable.widthDecorator.getItemsCount() > Math.max(permissionsIndex, actionsIndex, groupsIndex, stateIndex, untilIndex)){
				allocationsTable.widthDecorator.setData("WidthPercent", 20, permissionsIndex)
				allocationsTable.widthDecorator.setData("WidthPercent", 18, stateIndex)
				// The groups name where the choice comes from
				allocationsTable.widthDecorator.setData("WidthPercent", 20, groupsIndex)
				// A date is never shortened
				allocationsTable.widthDecorator.setData("WidthPercent", 11, untilIndex)
				allocationsTable.widthDecorator.setData("Width", Style.sizeHintXXS + Style.marginXL, actionsIndex)
				allocationsTable.widthDecorator.setData("WidthPercent", -1, actionsIndex)
				allocationsTable.setWidth()
			}
		}
	}

	Component {
		id: permissionsLinkComp

		TextLinkCellDelegate {
			id: permissionsLink

			readonly property var rowData: permissionsLink.getRowData()

			text: permissionsLink.rowData ? permissionsLink.rowData.permissions : ""

			onLinkActivated: {
				permissionsPage.__showPermissions(permissionsLink.rowData)
			}
		}
	}

	Component {
		id: detailsDialogComp

		ContractAllocationDetailsDialog {
		}
	}

	Component {
		id: allocationActionsComp

		TableCellDelegateBase {
			id: allocationActions

			readonly property var rowData: allocationActions.getRowData()
			readonly property bool canGiveToGroups: allocationActions.rowData !== null && allocationActions.rowData !== undefined
				&& allocationActions.rowData.isReceived === true && permissionsPage.__canChooseGroups

			Row {
				anchors.verticalCenter: parent.verticalCenter
				anchors.right: parent.right
				anchors.rightMargin: Style.marginM
				spacing: Style.marginS

				Button {
					id: groupsButton
					text: qsTr("Groups")
					visible: allocationActions.canGiveToGroups
					onClicked: {
						var allocationId = allocationActions.rowData.allocationId
						var isOwn = permissionsPage.editor.allocationGroupsSource(allocationId) === "Allocation"
						permissionsPage.__openGroupsPopup(groupsButton, {"level": "Allocation", "allocationId": allocationId,
														  "inheritText": isOwn ? qsTr("As in the contract") : "",
														  "preselectedIds": permissionsPage.editor.allocationGroupIds(allocationId)})
					}
				}

				Button {
					text: qsTr("Take back")
					visible: permissionsPage.__canGive && allocationActions.rowData !== null && allocationActions.rowData !== undefined
						&& allocationActions.rowData.isGiven === true
					onClicked: {
						var allocationId = allocationActions.rowData.allocationId
						ModalDialogManager.showConfirmationDialog(qsTr("Take back permissions"),
																  permissionsPage.__takeBackText(allocationActions.rowData.granteeTenantId),
																  function(result) {
																	  if (result === Enums.yes)
																		  permissionsPage.editor.withdrawPermissions(allocationId)
																  }, true)
					}
				}
			}
		}
	}

	Component {
		id: groupsPopupComp

		ReceivedGroupsPopup {
			id: groupsPopup
			dataProvider: permissionsPage.editor && permissionsPage.editor.tenantApiClient ? permissionsPage.editor.tenantApiClient.groupsMultiSelectDataProvider : null

			// "Allocation", "Contract" or "Organization"
			property string level: ""
			property string allocationId: ""

			onSaveRequested: {
				if (groupsPopup.level === "Organization")
					permissionsPage.editor.setOrganizationReceivedGroups(groupIds)
				else
					permissionsPage.editor.setReceivedGroups(groupsPopup.allocationId, false, groupIds)
			}

			onInheritRequested: {
				permissionsPage.editor.setReceivedGroups(groupsPopup.allocationId, true, [])
			}
		}
	}
}
