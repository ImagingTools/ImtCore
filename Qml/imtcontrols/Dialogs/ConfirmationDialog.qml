import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtcontrols 1.0

/**
 * ConfirmationDialog
 *
 * The question of ModalDialogManager.showConfirmationDialog: Yes and No, and Cancel unless a choice is required.
 * A destructive question colors Yes as a danger and leaves No focused (MessageDialog.destructive).
 * Its own file, as the inline component of the singleton did not see Enums and lost its Cancel button.
 */
MessageDialog {
	id: confirmationDialog

	property bool choiceIsRequired: false

	onStarted: {
		if (!confirmationDialog.choiceIsRequired){
			addButton(Enums.cancel, qsTr("Cancel"), true)
		}
	}
}
