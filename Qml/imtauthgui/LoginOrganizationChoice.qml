// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcontrols 1.0

/**
 * LoginOrganizationChoice
 *
 * The organization to enter after an interactive sign-in (AuthorizationController.organizationChooser).
 * No organizations: the personal space at once. A remembered choice that is still available is entered without asking.
 * A remembered organization that is gone is forgotten and the user chooses again, told why.
 */
QtObject {
	id: root

	// ProfileApiClient contract
	property var profileApiClient: null

	property bool __waiting: false

	function chooseOrganization(userId) {
		if (!root.profileApiClient) {
			AuthorizationController.enterOrganization("")
			return
		}

		root.__waiting = true
		root.profileApiClient.getOrganizations()
	}

	function __onOrganizations(organizations) {
		if (organizations.length === 0) {
			if (AuthorizationController.rememberedLoginOrganization() !== "personal")
				AuthorizationController.forgetLoginOrganization()
			AuthorizationController.enterOrganization("")
			return
		}

		let remembered = AuthorizationController.rememberedLoginOrganization()
		if (remembered === "personal") {
			AuthorizationController.enterOrganization("")
			return
		}

		let rememberedUnavailable = false
		if (remembered !== "") {
			for (let i = 0; i < organizations.length; i++) {
				if (organizations[i].id === remembered) {
					AuthorizationController.enterOrganization(remembered)
					return
				}
			}

			AuthorizationController.forgetLoginOrganization()
			rememberedUnavailable = true
		}

		ModalDialogManager.openDialog(root.__dialogComp, {"organizations": organizations, "rememberedUnavailable": rememberedUnavailable})
	}

	property Connections __clientConnections: Connections {
		target: root.profileApiClient

		function onOrganizationsReceived(organizations) {
			if (!root.__waiting)
				return

			root.__waiting = false
			root.__onOrganizations(organizations)
		}

		function onOrganizationsReceiveFailed(message) {
			if (!root.__waiting)
				return

			root.__waiting = false
			console.warn("LoginOrganizationChoice: the organizations could not be read:", message)
			AuthorizationController.enterOrganization("")
		}
	}

	property Component __dialogComp: Component {
		OrganizationChoiceDialog {
			id: choiceDialog

			onFinished: {
				if (buttonId !== Enums.ok) {
					AuthorizationController.enterOrganization("")
					return
				}

				if (choiceDialog.rememberChoice)
					AuthorizationController.rememberLoginOrganization(choiceDialog.chosenTenantId)
				AuthorizationController.enterOrganization(choiceDialog.chosenTenantId)
			}
		}
	}
}
