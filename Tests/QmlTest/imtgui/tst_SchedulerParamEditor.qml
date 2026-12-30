import QtQuick 2.12
import QtTest 1.12
import imtgui 1.0
import imtbaseImtBaseTypesSdl 1.0

TestCase {
	id: testCase

	name: "SchedulerParamEditor"
	when: windowShown

	Component {
		id: editorComp

		SchedulerParamEditor {
			width: 500
			editorModel: SchedulerParam {
				m_interval: 86400
			}
		}
	}

	function test_keyboardInterval(){
		let editor = createTemporaryObject(editorComp, testCase.parent)
		waitForRendering(editor)
		let combo = findChild(editor, "ComboBox")
		verify(combo !== null)
		compare(combo.currentIndex, 1)
		combo.forceActiveFocus()
		keyClick(Qt.Key_Up)
		compare(combo.currentIndex, 0)
		compare(editor.schedulerParam.m_interval, 0)
		keyClick(Qt.Key_Down)
		compare(editor.schedulerParam.m_interval, 86400)

		editor.schedulerParam.m_interval = 3600
		compare(combo.currentIndex, -1)
		compare(editor.schedulerParam.m_interval, 3600)
	}
}
