// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import QtTest 1.12
import Acf 1.0
import imtcontrols 1.0

/**
	The dialogs are hidden while the application is paused by a lost connection; the ones needed to restore it,
	such as the settings with the address of the server, stay usable.
*/
TestCase {
	id: testCase

	name: "DialogsWhileSuspended"
	when: windowShown

	Component {
		id: viewComp

		DialogManagerView {
			width: 800
			height: 600
		}
	}

	Component {
		id: sessionDialogComp

		Item {
			property Item root: null
			property string uuid: ""
			width: 300
			height: 200
		}
	}

	Component {
		id: settingsDialogComp

		Item {
			property Item root: null
			property string uuid: ""
			property bool availableWhileSuspended: true
			width: 300
			height: 200
		}
	}

	function init(){
		createTemporaryObject(viewComp, testCase.parent)
	}

	function cleanup(){
		ModalDialogManager.closeAllDialogs()
		ModalDialogManager.suspended = false
	}

	function open(comp){
		ModalDialogManager.openDialog(comp, {})
		return ModalDialogManager.topItem
	}

	function test_aDialogOfTheSessionIsHiddenAndComesBack(){
		let dialog = open(sessionDialogComp)
		verify(dialog.visible)
		ModalDialogManager.suspended = true
		verify(!dialog.visible)
		ModalDialogManager.suspended = false
		verify(dialog.visible)
	}

	function test_theSettingsOpenWhileSuspended(){
		let sessionDialog = open(sessionDialogComp)
		ModalDialogManager.suspended = true
		let settingsDialog = open(settingsDialogComp)
		verify(settingsDialog.visible)
		verify(!sessionDialog.visible)
	}

	function test_theOpenSettingsStay(){
		let settingsDialog = open(settingsDialogComp)
		ModalDialogManager.suspended = true
		verify(settingsDialog.visible)
	}

	function test_aDialogOverTheSettingsIsShown(){
		ModalDialogManager.suspended = true
		open(settingsDialogComp)
		let message = open(sessionDialogComp)
		verify(message.visible)
	}
}
