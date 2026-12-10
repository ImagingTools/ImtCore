import QtQuick 2.12

import Acf 1.0
import imtcontrols 1.0
import imttaggui 1.0


Rectangle {
	id: tagManagerPage

	anchors.fill: parent
	clip: true
	color: Style.baseColor

	// The gallery has no authorization: its only user is the administrator
	TagCatalogPanel {
		id: tagCatalogPanel

		canManage: true
		isSuperuser: true
	}
}
