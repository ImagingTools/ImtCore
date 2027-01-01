// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import QtTest 1.12
import Acf 1.0
import imtcontrols 1.0

// The first decorator of a control is created when the control is complete. Created earlier in a delegate of a Repeater
// with an array or a number as its model, it lost the names it looked up (Math, Style, ids) in the first entry
TestCase {
	id: testCase
	name: "ControlBaseDecorator"
	when: windowShown
	width: 400
	height: 300

	property int createdCount: 0
	property int createdBodyCount: 0

	Component {
		id: repeaterComp

		Row {
			id: row

			property var entries: []
			property int selectedIndex: 0
			property int expectedWidth: 40
			property alias repeater: repeater

			Repeater {
				id: repeater
				model: row.entries

				delegate: Button {
					checked: row.selectedIndex === index
					widthFromDecorator: true

					decorator: Component {
						Rectangle {
							property Item baseElement: null
							property bool isSelected: baseElement && baseElement.checked
							property string caption: qsTranslate("ControlBaseDecorator", "Tab")

							width: Math.max(10, row.expectedWidth)
							height: Style.controlHeightM
							color: isSelected ? Style.selectedColor : Style.baseColor
						}
					}
				}
			}
		}
	}

	Component {
		id: decoratorComp

		Item {
			property Item baseElement: null

			width: 120
			height: 30

			Component.onCompleted: {
				testCase.createdCount++
			}
		}
	}

	Component {
		id: otherDecoratorComp

		Item {
			property Item baseElement: null

			width: 60
			height: 20
		}
	}

	Component {
		id: controlComp

		ControlBase {
			property int createdCountBeforeCompleted: -1
			property bool isDecoratedOnCompleted: false

			// The handler of ControlBase is called before this one
			onDecoratorChanged: {
				if (createdCountBeforeCompleted < 0){
					createdCountBeforeCompleted = testCase.createdCount
				}
			}

			Component.onCompleted: {
				isDecoratedOnCompleted = decorator_ !== null
			}
		}
	}

	// The decorator of a text field draws behind the editor of the field
	Component {
		id: fieldDecoratorComp

		Item {
			property Item baseElement: null
			property string text: ""

			z: -1
			width: 120
			height: 30
		}
	}

	Component {
		id: sliderDecoratorComp

		Item {
			property Item baseElement: null
			property real from: -1
			property real to: -1
			property bool compl: false
		}
	}

	Component {
		id: sliderComp

		Slider {
			width: 200
			from: 10
			to: 50
			value: 20
			decorator: sliderDecoratorComp
		}
	}

	Component {
		id: rangeSliderComp

		RangeSlider {
			width: 200
			from: 10
			to: 50
			valueFirst: 20
			valueSecond: 40
			decorator: sliderDecoratorComp
		}
	}

	// The page gives the focus before its fields are complete
	Component {
		id: pageComp

		FocusScope {
			property alias firstField: firstField
			property alias secondField: secondField

			Component.onCompleted: {
				secondField.setFocus(true)
			}

			FocusScope {
				TextField {
					id: firstField
					focus: true
					decorator: fieldDecoratorComp
				}
			}

			FocusScope {
				TextField {
					id: secondField
					decorator: fieldDecoratorComp
				}
			}
		}
	}

	Component {
		id: areaPageComp

		FocusScope {
			property alias area: area

			Component.onCompleted: {
				area.setFocus(true)
			}

			TextArea {
				id: area
				decorator: fieldDecoratorComp
			}
		}
	}

	Component {
		id: dialogComp

		Dialog {
			property bool hasBodyOnCompleted: false

			decorator: Component {
				DialogDecorator {}
			}

			contentComp: Component {
				Item {
					width: 300
					height: 200

					Component.onCompleted: {
						testCase.createdBodyCount++
					}
				}
			}

			Component.onCompleted: {
				hasBodyOnCompleted = contentItem !== null
			}
		}
	}

	function init(){
		testCase.createdCount = 0
		testCase.createdBodyCount = 0
	}

	function test_everyEntryOfARepeaterWithAnArrayIsDecorated(){
		checkRepeater(["A", "B", "C"])
	}

	function test_everyEntryOfARepeaterWithANumberIsDecorated(){
		checkRepeater(3)
	}

	function checkRepeater(entries){
		failOnWarning(/TypeError|is not a function|ReferenceError/)
		let row = createTemporaryObject(repeaterComp, testCase, {"entries": entries})
		compare(row.repeater.count, 3)

		for (let i = 0; i < 3; i++){
			let button = row.repeater.itemAt(i)
			compare(button.decorator_.width, 40, "width of entry " + i)
			compare(button.width, 40, "width of the control of entry " + i)
			compare(button.decorator_.height, Style.controlHeightM, "height of entry " + i)
			compare(button.decorator_.caption, "Tab", "caption of entry " + i)
			compare(button.decorator_.isSelected, i === 0, "selection of entry " + i)
		}

		// The bindings of the first entry are still alive
		row.selectedIndex = 1
		row.expectedWidth = 50
		compare(row.repeater.itemAt(0).decorator_.isSelected, false)
		compare(row.repeater.itemAt(1).decorator_.isSelected, true)
		compare(row.repeater.itemAt(0).decorator_.width, 50)
	}

	// The names are lost in some versions of Qt only, this order is the same in all of them
	function test_theDecoratorIsCreatedOnceWhenTheControlIsComplete(){
		let control = createTemporaryObject(controlComp, testCase, {"decorator": decoratorComp})
		compare(control.createdCountBeforeCompleted, 0)
		verify(control.isDecoratedOnCompleted)
		compare(testCase.createdCount, 1)
		compare(control.decorator_.baseElement, control)
	}

	function test_aControlWithoutADecoratorGetsOneLater(){
		let control = createTemporaryObject(controlComp, testCase)
		compare(control.decorator_, null)
		compare(control.width, 0)

		control.decorator = decoratorComp
		compare(control.width, 120)
		compare(control.height, 30)

		control.decorator = otherDecoratorComp
		compare(control.width, 60)
		compare(control.height, 20)

		control.decorator = null
		compare(control.decorator_, null)
		compare(control.width, 0)
	}

	function test_theControlTakesTheSizeOfTheDecorator(){
		checkSize({}, [120, 30], [120, 30])
	}

	function test_theDecoratorTakesTheSizeOfTheControl(){
		checkSize({"width": 200, "height": 50}, [200, 50], [200, 50])
	}

	function test_theDecoratorKeepsItsWidth(){
		checkSize({"width": 200, "height": 50, "widthFromDecorator": true}, [200, 50], [120, 50])
	}

	function test_theDecoratorKeepsItsHeight(){
		checkSize({"width": 200, "height": 50, "heightFromDecorator": true}, [200, 50], [200, 30])
	}

	function checkSize(properties, controlSize, decoratorSize){
		properties["decorator"] = decoratorComp
		let control = createTemporaryObject(controlComp, testCase, properties)
		compare(control.width, controlSize[0])
		compare(control.height, controlSize[1])
		compare(control.decorator_.width, decoratorSize[0])
		compare(control.decorator_.height, decoratorSize[1])
	}

	function test_aSliderSetsUpItsDecorator(){
		checkSlider(sliderComp)
	}

	function test_aRangeSliderSetsUpItsDecorator(){
		checkSlider(rangeSliderComp)
	}

	function checkSlider(component){
		failOnWarning(/TypeError/)
		let slider = createTemporaryObject(component, testCase)
		compare(slider.decorator_.from, 10)
		compare(slider.decorator_.to, 50)
		verify(slider.decorator_.compl)
		compare(slider.decorator_.width, 200)
		compare(slider.decorator_.height, slider.controlHeight)
	}

	function test_aFieldKeepsTheFocusThePageGaveIt(){
		failOnWarning(/TypeError/)
		let page = createTemporaryObject(pageComp, testCase)
		verify(page.secondField.activeFocus)
		verify(!page.firstField.activeFocus)

		page.secondField.text = "text"
		compare(page.secondField.decorator_.text, "text")
	}

	function test_aTextAreaGetsTheFocusBeforeItsDecorator(){
		failOnWarning(/TypeError/)
		let page = createTemporaryObject(areaPageComp, testCase)
		verify(page.area.activeFocus)
	}

	function test_aDialogMakesItsBodyOnce(){
		let dialog = createTemporaryObject(dialogComp, testCase)
		verify(dialog.hasBodyOnCompleted)
		compare(testCase.createdBodyCount, 1)
		wait(0)
		compare(testCase.createdBodyCount, 1)
	}
}
