import QtQuick 2.12
import QtTest 1.12
import Acf 1.0
import imtcontrols 1.0

/**
	The question of ModalDialogManager.showConfirmationDialog has Yes, No and Cancel, Cancel left out when the choice is
	required; a destructive question marks Yes as a danger.
*/
TestCase {
	id: testCase

	name: "ConfirmationDialog"
	when: windowShown

	Component {
		id: dialogViewComp

		DialogManagerView {
			width: 800
			height: 600
		}
	}

	function init(){
		failOnWarning(/ReferenceError|TypeError/)
	}

	function cleanup(){
		while (ModalDialogManager.count > 0)
			ModalDialogManager.closeDialog()
	}

	function buttonIds(dialog){
		let ids = []
		for (let i = 0; i < dialog.buttonsModel.count; i++)
			ids.push(dialog.buttonsModel.get(i).id)
		return ids
	}

	function openQuestion(choiceIsRequired, destructive){
		createTemporaryObject(dialogViewComp, testCase.parent)
		let answers = []
		ModalDialogManager.showConfirmationDialog("Remove", "Remove it?", function(result){ answers.push(result) }, choiceIsRequired, destructive)
		tryCompare(ModalDialogManager, "count", 1)
		tryVerify(function(){ return ModalDialogManager.topItem !== null })
		return {"dialog": ModalDialogManager.topItem, "answers": answers}
	}

	function test_theQuestionCanBeCancelled(){
		let question = openQuestion(false, false)
		tryVerify(function(){ return buttonIds(question.dialog).indexOf(Enums.cancel) >= 0 }, 2000)
		verify(buttonIds(question.dialog).indexOf(Enums.yes) >= 0)
		verify(buttonIds(question.dialog).indexOf(Enums.no) >= 0)
		compare(question.dialog.message, "Remove it?")
		verify(!question.dialog.destructive)
	}

	function test_aRequiredChoiceHasNoCancel(){
		let question = openQuestion(true, false)
		wait(50)
		compare(buttonIds(question.dialog).indexOf(Enums.cancel), -1)
	}

	function buttonOf(dialog, id){
		for (let i = 0; i < dialog.buttonsModel.count; i++){
			if (dialog.buttonsModel.get(i).id === id)
				return dialog.buttonsModel.get(i)
		}
		return null
	}

	function test_aDestructiveQuestionIsMarked(){
		let question = openQuestion(false, true)
		verify(question.dialog.destructive)
		compare(buttonOf(question.dialog, Enums.yes).variant, "danger")
		verify(buttonOf(question.dialog, Enums.no).active, "No is taken by Enter")
	}
}
