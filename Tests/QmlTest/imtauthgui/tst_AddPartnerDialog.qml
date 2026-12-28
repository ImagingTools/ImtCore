import QtQuick 2.12
import QtTest 1.12
import Acf 1.0
import imtcontrols 1.0
import imtauthgui 1.0

/**
	One dialog adds a partner by its code, from the directory or as an invited user; a way that cannot be used has no tab.
*/
TestCase {
	id: testCase

	name: "AddPartnerDialog"
	when: windowShown

	Component {
		id: dialogComp

		AddPartnerDialog {
		}
	}

	Component {
		id: hostComp

		InPlaceDialogHost {
			width: 700
			height: 500
		}
	}

	QtObject {
		id: directoryProvider
	}

	function init(){
		failOnWarning(/ReferenceError|TypeError/)
	}

	function open(parameters){
		let host = createTemporaryObject(hostComp, testCase.parent)
		let dialog = host.open(dialogComp, parameters)
		tryVerify(function(){ return dialog.contentItem !== null && findChild(dialog.contentItem, "AddPartnerTabs") !== null })
		return {"dialog": dialog, "tabs": findChild(dialog.contentItem, "AddPartnerTabs")}
	}

	function tabIds(tabs){
		let ids = []
		for (let i = 0; i < tabs.pagesModel.count; i++)
			ids.push(tabs.pagesModel.get(i).id)
		return ids
	}

	function okButton(dialog){
		for (let i = 0; i < dialog.buttonsModel.count; i++){
			if (dialog.buttonsModel.get(i).id === Enums.ok)
				return dialog.buttonsModel.get(i)
		}
		return null
	}

	function test_aWayThatCannotBeUsedHasNoTab(){
		let context = open({})
		compare(tabIds(context.tabs), ["Code"])

		context = open({"directoryDataProvider": directoryProvider, "canInviteUsers": true})
		compare(tabIds(context.tabs), ["Code", "Directory", "User"])
	}

	// A refused request is written again: the code and the message typed before are offered
	function test_theTypedCodeIsOfferedAgain(){
		let context = open({"initialCode": "abc", "initialMessage": "Hello"})
		compare(context.dialog.contentItem.code, "abc")
		compare(context.dialog.contentItem.message, "Hello")
		verify(context.dialog.contentItem.isComplete)
	}

	// Without connection codes there is no tab By code; the dialog starts on the directory
	function test_withoutConnectionCodesThereIsNoTabByCode(){
		let context = open({"directoryDataProvider": directoryProvider, "canInviteUsers": true, "canUseCode": false})
		compare(tabIds(context.tabs), ["Directory", "User"])
		compare(context.dialog.contentItem.kind, "Directory")
	}

	function test_theCodeIsNeededToSend(){
		let context = open({})
		let content = context.dialog.contentItem
		compare(content.kind, "Code")
		verify(!content.isComplete)
		tryVerify(function(){ return findChild(content, "AddPartnerCode") !== null })
		findChild(content, "AddPartnerCode").text = "  abc-123 "
		verify(content.isComplete)
		compare(content.code, "abc-123")
		compare(okButton(context.dialog).name, "Send request")
	}

	function test_aUserIsInvited(){
		let context = open({"canInviteUsers": true})
		let content = context.dialog.contentItem
		context.tabs.activatePage(context.tabs.getIndexById("User"))
		compare(content.kind, "User")
		compare(okButton(context.dialog).name, "Send invitation")
		tryVerify(function(){ return findChild(content, "AddPartnerIdentifier") !== null })
		findChild(content, "AddPartnerIdentifier").text = "anna@example.com"
		verify(content.isComplete)
		compare(content.identifier, "anna@example.com")
	}
}
