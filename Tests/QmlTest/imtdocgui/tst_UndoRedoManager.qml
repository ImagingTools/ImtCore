import QtQuick 2.12
import QtTest 1.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtcontrols 1.0
import imtdocgui 1.0

// The text still being typed (the field gives it after a pause) is a step of its own for Undo and Redo.
Item {
	id: root

	width: 300
	height: 100

	QtObject {
		id: documentModel

		property string name: ""
		// A property that is missing in the state until an editor writes it
		property var note: undefined

		signal modelChanged(var changeSet)

		function toJson(){
			return JSON.stringify({"name": documentModel.name, "note": documentModel.note})
		}

		function createFromJson(json){
			let state = JSON.parse(json)
			documentModel.name = state.name
			documentModel.note = state.note
			return true
		}
	}

	UndoRedoManager {
		id: undoRedoManager

		onUndo: {
			nameField.text = documentModel.name
		}

		onRedo: {
			nameField.text = documentModel.name
		}
	}

	CustomTextField {
		id: nameField

		width: 200
		height: 30

		onEditingFinished: {
			if (documentModel.name !== nameField.text){
				documentModel.name = nameField.text
				documentModel.modelChanged(null)
			}
		}
	}

	TestCase {
		name: "UndoRedoManager"
		when: windowShown

		function init(){
			documentModel.name = "a"
			documentModel.note = undefined
			nameField.text = "a"
			undoRedoManager.registerModel(documentModel)
			nameField.forceActiveFocus()
			keyClick(Qt.Key_End)
		}

		function cleanup(){
			undoRedoManager.unregisterModel()
		}

		function typeStep(key){
			keyClick(key)
			tryCompare(documentModel, "name", nameField.text)
			undoRedoManager.flushSnapshot()
		}

		function test_undoRightAfterTyping(){
			typeStep(Qt.Key_B)
			compare(documentModel.name, "ab")

			keyClick(Qt.Key_C)
			compare(nameField.text, "abc")
			compare(documentModel.name, "ab")

			undoRedoManager.commandHandle("Undo")
			compare(documentModel.name, "ab")
			compare(nameField.text, "ab")
			compare(undoRedoManager.getAvailableUndoSteps(), 1)

			undoRedoManager.commandHandle("Redo")
			compare(documentModel.name, "abc")
		}

		function test_anEmptyValueWrittenIsNoStep(){
			documentModel.note = ""
			documentModel.modelChanged(null)
			undoRedoManager.flushSnapshot()
			compare(undoRedoManager.getAvailableUndoSteps(), 0)
			verify(!undoRedoManager.isModifiedFrom(documentModel))

			documentModel.note = "text"
			documentModel.modelChanged(null)
			undoRedoManager.flushSnapshot()
			compare(undoRedoManager.getAvailableUndoSteps(), 1)
			verify(undoRedoManager.isModifiedFrom(documentModel))
		}

		function test_explicitValue_data(){
			return [{tag: "false", value: false}, {tag: "zero", value: 0}]
		}

		function test_explicitValue(data){
			documentModel.note = data.value
			documentModel.modelChanged(null)
			undoRedoManager.flushSnapshot()
			verify(undoRedoManager.isModifiedFrom(documentModel))
			compare(undoRedoManager.getAvailableUndoSteps(), 1)
			undoRedoManager.doUndo()
			compare(documentModel.note, undefined)
			verify(!undoRedoManager.isModifiedFrom(documentModel))
			undoRedoManager.doRedo()
			compare(documentModel.note, data.value)
		}

		function test_redoRightAfterTypingKeepsTheText(){
			typeStep(Qt.Key_B)
			undoRedoManager.commandHandle("Undo")
			compare(documentModel.name, "a")

			nameField.forceActiveFocus()
			keyClick(Qt.Key_End)
			keyClick(Qt.Key_D)
			undoRedoManager.commandHandle("Redo")
			compare(documentModel.name, "ad")
			compare(nameField.text, "ad")
		}
	}
}
