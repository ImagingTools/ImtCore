import QtQuick 2.12

/*
	imtqml::CClientUserContextComp for an application without the C++ of ImtCore, the object "context" of the application.
*/
QtObject {
	id: root

	property string appId
	property string appName
	property string appIcon
	property string language

	// The prefixes of the translations of the application
	property var application: []

	// The address of the application
	property var location: new URL(Qt.application.arguments[0])

	onLanguageChanged: {
		if (root.language !== ""){
			Qt.uiLanguage = root.language
		}
	}
}
