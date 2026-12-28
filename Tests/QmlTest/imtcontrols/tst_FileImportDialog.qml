// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import QtTest 1.12
import imtcontrols 1.0

// The file picked in the native dialog comes as its bytes in base64, whatever its name and its data are
TestCase {
	id: testCase

	name: "FileImportDialog"

	// The bytes of "Import image.PNG": they are no text, so they change when they are read as one
	readonly property string imageData: "iVBORw0KGgoAAAANSUhEUgAAAAIAAAACCAYAAABytg0kAAAAEElEQVR4nGNg2MDwH4xhDAA4FAa9HJp6OQAAAABJRU5ErkJggg=="

	Component {
		id: dialogComp

		FileImportDialog {}
	}

	Component {
		id: resultSpyComp

		SignalSpy {
			signalName: "importDialogResult"
		}
	}

	function test_thePickedFileIsReadAsItIs_data(){
		return [
			{tag: "one of several extensions", filters: ["Images (*.jpg *.png)"], count: 1},
			{tag: "second filter", filters: ["Text (*.txt)", "Image (*.png)"], count: 1},
			{tag: "all files", filters: ["All files (*)"], count: 1},
			{tag: "other extension", filters: ["Text (*.txt)"], count: 0}
		]
	}

	function test_thePickedFileIsReadAsItIs(data){
		let dialog = createTemporaryObject(dialogComp, testCase, {"nameFilters": data.filters})
		let resultSpy = createTemporaryObject(resultSpyComp, testCase, {"target": dialog})

		// The space of the name is encoded in the URL
		dialog.file = Qt.resolvedUrl("Import%20image.PNG")
		dialog.accepted()

		compare(resultSpy.count, data.count)
		if (data.count > 0){
			compare(resultSpy.signalArguments[0][0], "Import image")
			compare(resultSpy.signalArguments[0][1], "Import image.PNG")
			compare(resultSpy.signalArguments[0][2], testCase.imageData)
		}
	}
}
