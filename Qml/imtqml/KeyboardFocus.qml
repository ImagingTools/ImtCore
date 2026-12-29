pragma Singleton

import QtQuick 2.12
import "KeyboardFocus.js" as PageEvents

/*
	imtqml::CKeyboardFocus for an application without the C++ of ImtCore: whether the user moves the focus with the keyboard,
	so that it has to be shown. Tab and Shift+Tab turn it on, a press of the mouse or a touch turns it off.
*/
QtObject {
	id: root

	readonly property bool isShown: root.__isShown
	property bool __isShown: false

	Component.onCompleted: {
		PageEvents.watch(function(isKeyboard){
			root.__isShown = isKeyboard
		})
	}
}
