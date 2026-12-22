import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtcontrols 1.0

/**
 * InPlaceDialogHost
 *
 * Opens a dialog in place of a page, filling this item, with InPlaceDialogDecorator. The dialog is made with its
 * parameters, as ModalDialogManager.openDialog does, and started; a button that is not one of its notClosingButtons
 * closes it, as in a modal window. closed() then tells the page to go back.
 * A page that leaves the place asks requestClose(callback) first: a dialog with requestClose(callback) of its own,
 * such as one with unsaved changes, answers it; any other closes at once.
 */
Item {
	id: dialogHost

	property Item dialog: null
	readonly property bool isOpen: dialogHost.dialog !== null

	signal closed()

	function open(dialogComponent, parameters) {
		dialogHost.close()
		var properties = {}
		for (var key in parameters)
			properties[key] = parameters[key]
		properties["decorator"] = inPlaceDecoratorComp
		properties["canMove"] = false
		properties["escapeEnabled"] = false
		var created = dialogComponent.createObject(dialogHost, properties)
		if (!created)
			return null
		created.width = Qt.binding(function(){ return dialogHost.width })
		created.height = Qt.binding(function(){ return dialogHost.height })
		created.finished.connect(function(buttonId){
			if (dialogHost.dialog === created && !(created.notClosingButtons & buttonId))
				dialogHost.close()
		})
		dialogHost.dialog = created
		created.started()
		return created
	}

	// callback(true) once the dialog is closed, callback(false) when the user keeps it
	function requestClose(callback) {
		var shown = dialogHost.dialog
		if (!shown || typeof shown.requestClose !== "function") {
			dialogHost.close()
			callback(true)
			return
		}
		shown.requestClose(function(canClose) {
			if (canClose && dialogHost.dialog === shown)
				dialogHost.close()
			callback(canClose)
		})
	}

	function close() {
		if (!dialogHost.dialog)
			return
		var closing = dialogHost.dialog
		dialogHost.dialog = null
		closing.destroy()
		dialogHost.closed()
	}

	Component {
		id: inPlaceDecoratorComp

		InPlaceDialogDecorator {
		}
	}
}
