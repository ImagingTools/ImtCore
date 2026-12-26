import QtQuick 2.12
import QtTest 1.12
import com.imtcore.imtqml 1.0
import imtcontrols 1.0

/**
	A completely typed date is taken without leaving the field; a wrong one is framed and is no date.
*/
TestCase {
	id: testCase

	name: "DateInput"
	when: windowShown

	Component {
		id: dateInputComp

		DateInput {
			width: 200
			hasTitle: false
			canShowCurrentDate: false
		}
	}

	function typeText(dateInput, text){
		dateInput.inputItem.forceInputFocus()
		dateInput.inputItem.selectAll()
		for (let i = 0; i < text.length; ++i){
			keyClick(text[i])
		}
	}

	function test_typedDate_data(){
		return [
			{tag: "date", text: "15.03.2028", date: "15.03.2028", isError: false},
			{tag: "leap day", text: "29.02.2028", date: "29.02.2028", isError: false},
			{tag: "no such day", text: "31.02.2028", date: "", isError: true},
			{tag: "no such month", text: "01.13.2028", date: "", isError: true},
			{tag: "not complete", text: "15.03.20", date: "01.01.2027", isError: false}
		]
	}

	function test_typedDate(data){
		let dateInput = createTemporaryObject(dateInputComp, testCase.parent)
		verify(dateInput)
		dateInput.setDateAsString("01.01.2027")

		typeText(dateInput, data.text)

		compare(dateInput.inputItem.text, data.text)
		compare(dateInput.getDateAsString(), data.date)
		compare(dateInput.isError || dateInput.isMonthError || dateInput.isDayError, data.isError)
	}
}
