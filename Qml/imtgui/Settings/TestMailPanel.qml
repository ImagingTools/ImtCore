import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcontrols 1.0

// Rows of the mail settings group that send a test mail with the saved settings; the sending is done by mailSender.sendTestMail(recipient, callback)
Item {
	id: testMailPanel

	height: content.height

	property var mailSender: null
	property bool sending: false
	property bool failed: false
	property string resultText: ""

	function send(){
		testMailPanel.sending = true
		testMailPanel.resultText = ""
		testMailPanel.mailSender.sendTestMail(recipientInput.text, testMailPanel.finishSending)
	}

	function finishSending(ok, errorMessage){
		testMailPanel.sending = false
		testMailPanel.failed = !ok
		testMailPanel.resultText = ok ? qsTr("The test mail was sent") : errorMessage
	}

	Column {
		id: content
		width: testMailPanel.width

		TextInputElementView {
			id: recipientInput
			width: content.width
			flat: true
			border.width: 0
			name: qsTr("Test mail recipient")
			placeHolderText: qsTr("E-mail address")
		}

		Rectangle {
			x: Style.marginL
			width: content.width - 2 * Style.marginL
			height: 1
			color: Style.borderColor
		}

		ButtonElementView {
			width: content.width
			flat: true
			border.width: 0
			name: qsTr("Send test mail")
			description: qsTr("The mail is sent with the saved settings")
			text: qsTr("Send test mail")
			buttonEnabled: !testMailPanel.sending && testMailPanel.mailSender !== null && recipientInput.text !== ""
			onClicked: {
				testMailPanel.send()
			}
		}

		Item {
			width: content.width
			height: resultTextItem.height + Style.marginL
			visible: testMailPanel.resultText !== ""

			Text {
				id: resultTextItem
				x: Style.marginL
				width: content.width - 2 * Style.marginL
				text: testMailPanel.resultText
				wrapMode: Text.WordWrap
				color: testMailPanel.failed ? Style.errorTextColor : Style.textColor
				font.family: Style.fontFamily
				font.pixelSize: Style.fontSizeM
			}
		}
	}
}