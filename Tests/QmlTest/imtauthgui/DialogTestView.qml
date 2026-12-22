import QtQuick 2.12
import imtcontrols 1.0

/**
	The view of ModalDialogManager in a test: an opened dialog gets its item, so the test reads ModalDialogManager.topItem
	and answers it with finished(). Made with createTemporaryObject(dialogViewComp, testCase.parent); the dialogs it holds
	are closed with it.
*/
DialogManagerView {
	width: 1000
	height: 800

	Component.onDestruction: {
		while (ModalDialogManager.count > 0)
			ModalDialogManager.closeDialog()
	}
}
