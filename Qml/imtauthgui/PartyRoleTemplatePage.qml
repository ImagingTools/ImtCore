// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcontrols 1.0
import imtauthgui 1.0

/**
 * PartyRoleTemplatePage
 *
 * The template of a role of the parties, a page of PartyRoleView: the roles of the organization a party in the role
 * is given, ticked in a list of them like the lists of the members, roles and groups. A party receives the permissions
 * of the ticked roles, of their included roles too, the organization may give in a contract; the others stay out and
 * are counted in their row. The permissions given follow the roles: a change of a role reaches every contract.
 */
Item {
	id: templatePage

	anchors.fill: parent

	// PartyRoleView
	property var roleView: null

	readonly property var __client: templatePage.roleView ? templatePage.roleView.contractsApiClient : null
	readonly property bool __isChangeable: templatePage.roleView ? templatePage.roleView.isChangeable : false

	property bool __isLoading: true
	property var __rows: []
	// What the ticked roles give, and what of them stays out
	property int __givenCount: 0
	property int __excludedCount: 0

	function updateGui() {
		autoGivenSwitch.checked = templatePage.roleView.isTemplateAutoGiven
		templatePage.__fillRows()
	}

	function updateModel() {
		templatePage.roleView.isTemplateAutoGiven = autoGivenSwitch.checked
	}

	function __fillRows() {
		var roles = templatePage.__client ? (templatePage.__client.grantableRoles || []) : []
		var grantedRoleIds = templatePage.roleView.grantedRoleIds
		var given = {}
		var excluded = {}
		var rows = []
		for (var i = 0; i < roles.length; i++) {
			var role = roles[i]
			var isChecked = grantedRoleIds.indexOf(role.roleId) >= 0
			var permissionIds = role.permissionIds || []
			var excludedPermissionIds = role.excludedPermissionIds || []
			if (isChecked) {
				for (var p = 0; p < permissionIds.length; p++)
					given[permissionIds[p]] = true
				for (var e = 0; e < excludedPermissionIds.length; e++)
					excluded[excludedPermissionIds[e]] = true
			}
			rows.push({"id": role.roleId,
					   "roleId": role.roleId,
					   "isChecked": isChecked,
					   "name": role.name || role.roleId,
					   "description": role.description || "",
					   "permissions": permissionIds.length > 0 ? String(permissionIds.length) : qsTr("None"),
					   "excluded": excludedPermissionIds.length > 0 ? String(excludedPermissionIds.length) : ""})
		}
		templatePage.__rows = rows
		templatePage.__givenCount = Object.keys(given).length
		templatePage.__excludedCount = Object.keys(excluded).length
	}

	// SimpleCollectionTable takes the rows as they are
	function createRow(item) {
		return item
	}

	function setChecked(row, isChecked) {
		var grantedRoleIds = templatePage.roleView.grantedRoleIds.slice()
		var index = grantedRoleIds.indexOf(row.roleId)
		if (isChecked && index < 0)
			grantedRoleIds.push(row.roleId)
		else if (!isChecked && index >= 0)
			grantedRoleIds.splice(index, 1)
		else
			return
		templatePage.roleView.grantedRoleIds = grantedRoleIds
		templatePage.__fillRows()
	}

	Connections {
		target: templatePage.__client

		function onGrantableRolesReceived() {
			templatePage.__isLoading = false
			templatePage.__fillRows()
		}

		// A failed reading of the roles ends its loading; the client shows the error
		function onRequestFailed(message) {
			templatePage.__isLoading = false
		}
	}

	// One line above the roles: giving by itself and what the template gives
	Item {
		id: templateHeader

		anchors.top: parent.top
		anchors.topMargin: Style.marginL
		anchors.left: parent.left
		anchors.leftMargin: Style.marginL
		anchors.right: parent.right
		anchors.rightMargin: Style.marginL

		height: Style.controlHeightM

		SwitchCustom {
			id: autoGivenSwitch

			anchors.left: parent.left
			anchors.verticalCenter: parent.verticalCenter

			height: Style.controlHeightS
			text: qsTr("Give automatically when a contract is signed")
			tooltipText: qsTr("A party in this role receives the template when your organization signs a contract. Changes of the template and of its roles reach every contract it was given in.")
			readOnly: !templatePage.__isChangeable || templatePage.roleView.grantedRoleIds.length === 0

			onCheckedChanged: {
				templatePage.roleView.isTemplateAutoGiven = autoGivenSwitch.checked
			}
		}

		BaseText {
			anchors.right: parent.right
			anchors.verticalCenter: parent.verticalCenter

			text: templatePage.__excludedCount > 0
				  ? qsTr("Gives %1 permissions, %2 stay out").arg(templatePage.__givenCount).arg(templatePage.__excludedCount)
				  : qsTr("Gives %1 permissions").arg(templatePage.__givenCount)
			font.pixelSize: Style.fontSizeS
			color: Style.inactiveTextColor
		}
	}

	SimpleCollectionTable {
		id: rolesTable

		anchors.top: templateHeader.bottom
		anchors.left: parent.left
		anchors.leftMargin: Style.marginL
		anchors.right: parent.right
		anchors.rightMargin: Style.marginL
		anchors.bottom: parent.bottom

		horizontalMargin: 0
		maximumWidth: rolesTable.width
		filterEnabled: false
		selectionEnabled: false
		actionHandler: templatePage
		model: templatePage.__rows
		columnIds: ["isChecked", "name", "description", "permissions", "excluded"]
		columnNames: ["", qsTr("Role"), qsTr("Description"), qsTr("Permissions"), qsTr("Not given in contracts")]
		columnDelegateIds: ["isChecked"]
		columnDelegateComponents: [checkedCellComp]
		emptyText: qsTr("Your organization has no roles in this product. They are created on the page Roles.")
		initialLoading: templatePage.__isLoading

		Component.onCompleted: {
			columnWidthTimer.start()
		}
	}

	// The check box needs a narrow column. Applied once SimpleCollectionTable has built its headers.
	Timer {
		id: columnWidthTimer

		interval: 0

		onTriggered: {
			var table = rolesTable.table
			table.setWidth()
			var checkedIndex = table.getHeaderIndex("isChecked")
			var nameIndex = table.getHeaderIndex("name")
			var descriptionIndex = table.getHeaderIndex("description")
			if (checkedIndex >= 0 && table.widthDecorator.getItemsCount() > Math.max(checkedIndex, nameIndex, descriptionIndex)) {
				table.widthDecorator.setData("Width", Style.controlHeightM + 2 * Style.marginM, checkedIndex)
				table.widthDecorator.setData("WidthPercent", -1, checkedIndex)
				table.widthDecorator.setData("WidthPercent", 25, nameIndex)
				table.widthDecorator.setData("WidthPercent", 40, descriptionIndex)
				table.setWidth()
			}
		}
	}

	Component {
		id: checkedCellComp

		TableCellDelegateBase {
			id: checkedCell

			readonly property var rowData: checkedCell.getRowData()

			CheckBox {
				anchors.verticalCenter: parent.verticalCenter
				anchors.left: parent.left
				anchors.leftMargin: Style.marginM
				enabled: templatePage.__isChangeable
				checkState: checkedCell.rowData && checkedCell.rowData.isChecked ? Qt.Checked : Qt.Unchecked
				onCheckStateChanged: {
					if (checkedCell.rowData && templatePage.__isChangeable)
						templatePage.setChecked(checkedCell.rowData, checkState === Qt.Checked)
				}
			}
		}
	}
}
