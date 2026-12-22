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
	// 0 - nothing sent yet, 1 - the server took the mail, 2 - refused (errorMessage)
	property int resultState: 0
	property string errorMessage: ""

	function send(){
		testMailPanel.sending = true
		testMailPanel.resultState = 0
		testMailPanel.errorMessage = ""
		testMailPanel.mailSender.sendTestMail(recipientInput.text, testMailPanel.finishSending)
	}

	function finishSending(ok, errorMessage){
		testMailPanel.sending = false
		testMailPanel.errorMessage = ok ? "" : errorMessage
		testMailPanel.resultState = ok ? 1 : 2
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
			visible: testMailPanel.resultState !== 0

			Text {
				id: resultTextItem
				x: Style.marginL
				width: content.width - 2 * Style.marginL
				// The server sends in the background: it says only that it took the mail, the delivery is in its log
				text: testMailPanel.resultState === 1 ? qsTr("The server took the test mail and sends it now. Whether it was delivered is written in the log of the server") : testMailPanel.errorMessage
				wrapMode: Text.WordWrap
				color: testMailPanel.resultState === 2 ? Style.errorTextColor : Style.textColor
				font.family: Style.fontFamily
				font.pixelSize: Style.fontSizeM
			}
		}
	}
}