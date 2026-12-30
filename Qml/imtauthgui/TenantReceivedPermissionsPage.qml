// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcontrols 1.0
import imtauthgui 1.0

/**
 * TenantReceivedPermissionsPage
 *
 * Which groups of the organization get the permissions the partners give it under all its contracts.
 * A contract or one allocation chooses its own groups on the card of the contract. While nothing is chosen, nobody gets them.
 */
ViewBase {
	id: receivedPage

	anchors.fill: parent
	commandsPanelVisible: false
	contentColor: Style.baseColor

	readonly property var tenantData: receivedPage.model
	property var stateManager: null
	// TenantManagementApiClient: the groups of the organization
	property var apiClient: null
	// ContractsApiClient
	property var contractsApiClient: null

	readonly property string __tenantId: receivedPage.tenantData && receivedPage.tenantData.m_id ? String(receivedPage.tenantData.m_id) : ""
	readonly property bool __canDistribute: receivedPage.stateManager ? receivedPage.stateManager.canDistributeContractPermissions : false
	readonly property var __groupProvider: receivedPage.apiClient ? receivedPage.apiClient.groupListDataProvider : null
	readonly property var __groupItems: receivedPage.__groupProvider ? receivedPage.__groupProvider.items : []

	property var receivedGroupIds: []
	property bool __loaded: false
	property bool __busy: false

	// ViewBase asks it on every model change, a hidden page reads when it is shown
	function updateGui() {
		if (receivedPage.visible)
			Qt.callLater(receivedPage.__readGroups)
	}

	function __readGroups() {
		if (!receivedPage.visible || !receivedPage.contractsApiClient || receivedPage.__tenantId === "")
			return
		var tenantId = receivedPage.__tenantId
		receivedPage.contractsApiClient.fetchReceivedGroups(tenantId, function(groupIds, errorText) {
			// The answer for an organization no longer shown is dropped
			if (tenantId !== receivedPage.__tenantId)
				return
			if (groupIds === null) {
				PopupManager.addErrorMessage(errorText, true)
				return
			}
			receivedPage.receivedGroupIds = groupIds
			receivedPage.__loaded = true
		})
		if (receivedPage.__groupProvider && receivedPage.__groupItems.length === 0)
			receivedPage.__groupProvider.fetch("")
	}

	// A page made hidden reads when it is shown
	Component.onCompleted: {
		if (receivedPage.visible)
			Qt.callLater(receivedPage.__readGroups)
	}

	onVisibleChanged: {
		if (receivedPage.visible)
			Qt.callLater(receivedPage.__readGroups)
	}

	function saveGroups(groupIds) {
		if (!receivedPage.contractsApiClient || receivedPage.__busy)
			return
		receivedPage.__busy = true
		receivedPage.contractsApiClient.setReceivedGroups(receivedPage.__tenantId, "", "", false, groupIds)
	}

	Connections {
		target: receivedPage.contractsApiClient

		function onCommandSucceeded(command, contractId, revision) {
			if (!receivedPage.__busy || command !== "SetContractAllocationGroups")
				return
			receivedPage.__busy = false
			PopupManager.addSuccessMessage(qsTr("The groups were saved"), true)
			receivedPage.updateGui()
		}

		function onCommandFailed(command, errorMessage) {
			if (!receivedPage.__busy)
				return
			receivedPage.__busy = false
			PopupManager.addErrorMessage(errorMessage, true)
		}
	}

	CustomScrollbar {
		z: pageFlickable.z + 1
		anchors.right: parent.right
		anchors.top: pageFlickable.top
		anchors.bottom: pageFlickable.bottom
		secondSize: Style.marginM
		targetItem: pageFlickable
	}

	Flickable {
		id: pageFlickable

		anchors.fill: parent
		anchors.topMargin: Style.marginXL
		contentHeight: pageColumn.height + Style.marginXL
		boundsBehavior: Flickable.StopAtBounds
		clip: true

		Column {
			id: pageColumn

			anchors.horizontalCenter: parent.horizontalCenter
			width: Math.min(pageFlickable.width - Style.marginXL * 2, Style.contentWidthMax)
			spacing: Style.marginM

			GroupHeaderView {
				width: parent.width
				title: qsTr("Received permissions")
			}

			BaseText {
				width: parent.width
				wrapMode: Text.WordWrap
				text: qsTr("Who of our members gets the permissions the partners give under contracts. A contract or a single allocation may choose its own groups on the card of the contract, page Permissions. While no groups are chosen, nobody gets them.")
				font.pixelSize: Style.fontSizeS
				color: Style.inactiveTextColor
			}

			GroupElementView {
				width: parent.width

				ElementView {
					name: qsTr("Groups")
					controlComp: Component {
						Row {
							spacing: Style.marginM

							BaseText {
								anchors.verticalCenter: parent.verticalCenter
								text: receivedPage.__loaded ? ContractTexts.groupsText(receivedPage.receivedGroupIds, receivedPage.__groupItems) : qsTr("Loading...")
								color: Style.textColor
							}

							Button {
								id: changeGroupsButton
								anchors.verticalCenter: parent.verticalCenter
								visible: receivedPage.__canDistribute
								enabled: receivedPage.__loaded && !receivedPage.__busy
								text: qsTr("Change")
								onClicked: {
									var point = changeGroupsButton.mapToItem(null, 0, changeGroupsButton.height)
									ModalDialogManager.openDialog(groupsPopupComp, {"x": point.x, "y": point.y, "preselectedIds": receivedPage.receivedGroupIds})
								}
							}
						}
					}
				}
			}
		}
	}

	Component {
		id: groupsPopupComp

		ReceivedGroupsPopup {
			id: groupsPopup
			dataProvider: receivedPage.apiClient ? receivedPage.apiClient.groupsMultiSelectDataProvider : null

			onSaveRequested: {
				receivedPage.saveGroups(groupIds)
			}
		}
	}
}
