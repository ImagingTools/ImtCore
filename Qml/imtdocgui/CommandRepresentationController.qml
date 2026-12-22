import QtQuick 2.12
import Acf 1.0

// The update of the document is a command: the view is locked until the server answers,
// a refused or unanswered command shows the document again.
// A subclass sends the command in sendCommand() and reports its answer with commandFinished() / commandFailed().
DocumentRepresentationController {
	id: root

	// The command is sent and not answered yet
	property bool commandInProgress: false
	// Without an answer in this time the command is taken as lost
	property int commandTimeout: 30000

	property string __commandRequestId: ""

	// For override: sends the command, returns the ID of its request, empty when nothing was sent
	function sendCommand(){
		console.warn("sendCommand() should be implemented in a subclass")
		return ""
	}

	// One command at a time: the view is locked meanwhile, this also refuses a second one from any other caller
	function updateDocumentFromRepresentation(){
		if (root.commandInProgress){
			return ""
		}

		startUpdateDocument(documentId)

		let requestId = root.sendCommand()
		if (requestId !== ""){
			root.__commandRequestId = requestId
			root.readOwnChanges = false
			root.setCommandInProgress(true)
			commandTimer.restart()
		}

		return requestId
	}

	// The answer to a command that is no longer awaited (it was taken as lost) is ignored
	function commandFinished(requestId){
		if (!root.__isAwaited(requestId)){
			return
		}

		root.__endCommand()
		documentUpdated(documentId)
	}

	function commandFailed(requestId, message){
		if (!root.__isAwaited(requestId)){
			return
		}

		root.__endCommand()
		updateDocumentFailed(documentId, message)
		root.updateRepresentationFromDocument()
	}

	// The view gets the state through its optional setCommandInProgress(bool)
	function setCommandInProgress(value){
		root.commandInProgress = value
		if (root.view && typeof root.view.setCommandInProgress === "function"){
			root.view.setCommandInProgress(value)
		}
	}

	function __isAwaited(requestId){
		return root.commandInProgress && requestId === root.__commandRequestId
	}

	function __endCommand(){
		commandTimer.stop()
		root.__commandRequestId = ""
		root.setCommandInProgress(false)
	}

	// The server may still apply the command: its change is read when it comes
	function __commandLost(){
		root.__endCommand()
		root.readOwnChanges = true
		root.updateDocumentFailed(root.documentId, qsTr("The server did not answer. The current state is shown."))
		root.updateRepresentationFromDocument()
	}

	property Timer commandTimer: Timer {
		interval: root.commandTimeout

		onTriggered: {
			root.__commandLost()
		}
	}
}
