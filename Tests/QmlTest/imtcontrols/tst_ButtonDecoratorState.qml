import QtQuick 2.12
import QtTest 1.12
import Acf 1.0
import imtcontrols 1.0

// A button with its own decorator is built with its state already bound: the decorator follows that state without a
// binding loop, and its colors are the ones of the state
TestCase {
	id: testCase
	name: "ButtonDecoratorState"
	when: windowShown
	width: 400
	height: 300

	property bool isAllowed: false

	Component {
		id: ownDecoratorComp

		Item {
			width: 300
			height: 100

			property alias button: button

			Button {
				id: button
				text: "Save"
				variant: "primary"
				enabled: testCase.isAllowed
				decorator: Component {
					ButtonDecorator {
						widthDefault: 100
					}
				}
			}
		}
	}

	function init(){
		testCase.isAllowed = false
	}

	function test_theDecoratorFollowsTheState(){
		failOnWarning(/Binding loop/)
		let holder = createTemporaryObject(ownDecoratorComp, testCase)
		let decorator = holder.button.decorator_
		verify(decorator !== null)

		compare(String(decorator.backgroundItem.color), String(Style.buttonInactiveColor))
		compare(String(decorator.textColor), String(Style.buttonInactiveTextColor))

		testCase.isAllowed = true

		compare(String(decorator.backgroundItem.color), String(Style.buttonPrimaryColor))
		compare(String(decorator.textColor), String(Style.buttonPrimaryTextColor))
	}
}
