import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtcontrols 1.0

Dialog {
	id: rootDialog;
	
	width: Math.max(Style.sizeHintL, Math.min(ModalDialogManager.activeView.width - 100, Style.sizeHintXXL));

	property bool currentPasswordInputVisible: true;
	property string login: "";
	property var policy: null;

	Component.onCompleted: {
		addButton(Enums.save, qsTr("Change Password"), false)
		addButton(Enums.cancel, qsTr("Cancel"), true)
	}
	
	Keys.onPressed: {
		if (event.key === Qt.Key_Return){
			let enabled = rootDialog.buttons.getButtonState(Enums.save);
			if (enabled){
				rootDialog.finished(Enums.save)
			}
		}
	}
	
	contentComp: Component {
		Item {
			width: rootDialog.width;
			height: column.height + 2 *  Style.marginXL;
			
			property alias oldPassword: column.oldPassword;
			property alias newPassword: column.newPassword;
			
			PasswordInput {
				id: column;
				
				anchors.verticalCenter: parent.verticalCenter;
				anchors.left: parent.left;
				anchors.leftMargin: Style.marginXL;
				anchors.right: parent.right;
				anchors.rightMargin: Style.marginXL;
				currentPasswordInputVisible: rootDialog.currentPasswordInputVisible;
				login: rootDialog.login;
				policy: rootDialog.policy;

				onAcceptedChanged: {
					if (rootDialog.buttons){
						rootDialog.buttons.setButtonState(Enums.save, accepted)
					}
				}
			}
		}
	}
}


