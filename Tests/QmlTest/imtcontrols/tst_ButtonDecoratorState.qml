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

	Component {
		id: renamedButtonComp

		Item {
			width: 300
			height: 100

			property alias button: button

			Button {
				id: button
				text: "Close"
				widthFromDecorator: true
				decorator: Component {
					ButtonDecorator {
						widthDefault: 70
					}
				}
			}
		}
	}

	Component {
		id: segmentDecoratorComp

		ButtonDecorator {
			widthDefault: 60
		}
	}

	Component {
		id: segmentedComp

		SegmentedButton {
			height: 32
			isExclusive: true
			selectedIndex: 0
			firstSegmentDecorator: segmentDecoratorComp
			middleSegmentDecorator: segmentDecoratorComp
			lastSegmentdecorator: segmentDecoratorComp

			Button {
				text: "Software"
			}

			Button {
				text: "Hardware"
			}
		}
	}

	// A segmented button gives its buttons other decorators when they are ready: they stayed at zero width
	function test_aReplacedDecoratorKeepsTheSize(){
		let segmented = createTemporaryObject(segmentedComp, testCase)
		tryCompare(segmented, "isSet", true)

		let buttons = segmented.rowAlias.children
		compare(buttons.length, 2)
		for (let i = 0; i < buttons.length; i++){
			verify(buttons[i].width > 0, "button " + i + " has a width")
			verify(buttons[i].height > 0, "button " + i + " has a height")
			compare(buttons[i].width, buttons[i].decorator_.width)
		}
		// The row places its buttons in the next frame
		tryVerify(function(){ return segmented.width > 0 })
	}

	// A dialog renames its buttons: the text was cut at the width of the first one
	function test_theWidthFollowsTheText(){
		let button = createTemporaryObject(renamedButtonComp, testCase).button
		let width = button.width
		button.text = "Continue to sign in"
		tryVerify(function(){ return button.width > width })
		compare(button.width, button.decorator_.width)
		button.text = "Close"
		tryCompare(button, "width", width)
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
