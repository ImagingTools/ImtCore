import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcontrols 1.0

// Sends a test mail with the saved mail settings of the server; the sending is done by mailSender.sendTestMail(recipient, callback)
Item {
	id: testMailPanel

	height: content.height

	property var mailSender: null
	property string sectionTitle: qsTr("Test mail")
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
		spacing: Style.marginXL

		GroupHeaderView {
			width: content.width
			title: testMailPanel.sectionTitle
			groupView: group
		}

		GroupElementView {
			id: group
			width: content.width

			TextInputElementView {
				id: recipientInput
				width: group.width
				name: qsTr("Recipient")
				placeHolderText: qsTr("E-mail address")
			}

			ButtonElementView {
				width: group.width
				name: qsTr("Send test mail")
				description: qsTr("The mail is sent with the saved settings")
				text: qsTr("Send test mail")
				buttonEnabled: !testMailPanel.sending && testMailPanel.mailSender !== null && recipientInput.text !== ""
				onClicked: {
					testMailPanel.send()
				}
			}
		}

		Text {
			width: content.width
			visible: testMailPanel.resultText !== ""
			text: testMailPanel.resultText
			wrapMode: Text.WordWrap
			color: testMailPanel.failed ? Style.errorTextColor : Style.textColor
			font.family: Style.fontFamily
			font.pixelSize: Style.fontSizeM
		}
	}
}
