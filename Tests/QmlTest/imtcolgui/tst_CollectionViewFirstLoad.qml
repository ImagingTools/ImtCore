// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import QtTest 1.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtcontrols 1.0
import imtcolgui 1.0

/**
	A list on a slow connection: until the first answer it shows that it loads, and does not tell that there are no items.
*/
TestCase {
	id: testCase

	name: "CollectionViewFirstLoad"
	when: windowShown

	// Asks for the headers while it is created, as CollectionRepresentation does
	Component {
		id: controllerComp

		QtObject {
			property bool isUpdating: true
			property var notificationModel: null

			signal beginUpdate()
			signal endUpdate()
			signal loadFailed(string message)
			signal elementsRemoved(var elementIds)
			signal elementSetRemoved()
			signal objectMetaInfoReceived(var metaInfoData)
			signal objectMetaInfoReceiveFailed(string message)
			signal headersReceived(var headers)
			signal elementsReceived(var elements)

			function updateElements(count, offset, paramsSet){
			}
		}
	}

	Component {
		id: viewComp

		CollectionView {
			width: 900
			height: 500
			dataControllerComp: controllerComp
		}
	}

	function test_loadingIsShownFromTheStart(){
		let view = createTemporaryObject(viewComp, testCase.parent)
		let skeleton = findChild(view, "LoadingSkeleton")
		let summary = findChild(view, "PaginationSummary")
		verify(summary)
		verify(!summary.visible)
		tryCompare(skeleton, "visible", true)
		verify(!summary.visible)

		view.dataController.endUpdate()
		tryCompare(skeleton, "visible", false)
		verify(summary.visible)
		compare(summary.text, "No items")
	}
}
