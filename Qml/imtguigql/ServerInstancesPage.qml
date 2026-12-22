// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import Acf 1.0
import imtgui 1.0
import imtcontrols 1.0
import imtauthgui 1.0
import imtguigql 1.0

/**
 * The page of the servers of products that registered themselves. A bar tells how many of them wait for the authorization.
 */
Item {
	id: page

	anchors.fill: parent

	property int pendingCount: 0

	function updatePendingCount(){
		let count = 0
		let instances = gqlInstanceApiClient.instances
		if (instances){
			for (let i = 0; i < instances.count; i++){
				if (instances.get(i).item.m_status === "Pending"){
					count++
				}
			}
		}

		page.pendingCount = count
	}

	GqlBasedServerInstanceApiClient {
		id: gqlInstanceApiClient

		onInstancesChanged: {
			page.updatePendingCount()
		}
	}

	Rectangle {
		id: pendingBar
		anchors.top: parent.top
		anchors.left: parent.left
		anchors.right: parent.right
		height: page.pendingCount > 0 ? Style.controlHeightM + 2 * Style.marginS : 0
		visible: page.pendingCount > 0
		color: Style.selectedColor

		BaseText {
			anchors.left: parent.left
			anchors.leftMargin: Style.marginXL
			anchors.right: parent.right
			anchors.rightMargin: Style.marginXL
			anchors.verticalCenter: parent.verticalCenter
			text: qsTr("Servers waiting for the authorization: %1. Compare the verification code with the log of the server before authorizing it.").arg(page.pendingCount)
			font.bold: true
			elide: Text.ElideRight
		}
	}

	ServerInstanceCollectionView {
		anchors.top: pendingBar.bottom
		anchors.left: parent.left
		anchors.right: parent.right
		anchors.bottom: parent.bottom
		contentColor: Style.baseColor
		apiClient: gqlInstanceApiClient
	}
}
