// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import QtTest 1.12
import Acf 1.0
import imtcontrols 1.0

// A style without a dialog decorator, as in this test application: the body of a dialog is made all the same
TestCase {
	id: testCase

	name: "DialogWithoutDecorator"
	when: windowShown

	Component {
		id: dialogComp

		Dialog {
			contentComp: Component {
				Item {
					property var rootItem: null
					width: 300
					height: 200
				}
			}
		}
	}

	Component {
		id: decoratorComp

		DialogDecorator {
		}
	}

	function test_theBodyIsMadeWithoutADecorator() {
		compare(Style.dialogDecorator, null, "The test application has no dialog decorator")
		const dialog = createTemporaryObject(dialogComp, testCase)
		verify(dialog !== null)
		tryVerify(function() { return dialog.contentItem !== null }, 1000, "contentItem is not left empty")
		compare(dialog.bodyItem, dialog.contentItem)
		compare(dialog.contentItem.rootItem, dialog)
		compare(dialog.width, 300)
		compare(dialog.height, 200)
	}

	// With a decorator the decorator makes the body, once
	function test_theDecoratorMakesTheBody() {
		const dialog = createTemporaryObject(dialogComp, testCase, {"decorator": decoratorComp})
		verify(dialog !== null)
		tryVerify(function() { return dialog.contentItem !== null }, 1000)
		verify(dialog.decorator_ !== null)
		compare(dialog.contentItem.rootItem, dialog)
		verify(dialog.width >= 300)
	}
}
