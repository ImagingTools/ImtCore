import QtQuick 2.0
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtbaseImtBaseTypesSdl 1.0

ParamEditorBase {
	id: integerParamEditor
	
	typeId: ParamTypeIdsTypeMetaInfo.s_integerParam
	
	editorModelComp: Component {
		IntegerParam {}
	}
	
	property IntegerParam valueParam: editorModel

	sourceComp: Component {
		IntegerInputElementView {
			id: integerInput

			width: integerParamEditor.width
			name: integerParamEditor.name
			description: integerParamEditor.description
			controlWidth: Style.sizeHintXS
			text: integerParamEditor.valueParam ? integerParamEditor.valueParam.m_value : 0
			readOnly: integerParamEditor.readOnly
			// also emitted while typing: an invalid text is not saved
			onEditingFinished: {
				if (integerParamEditor.valueParam && integerInput.inputValid){
					integerParamEditor.valueParam.m_value = integerInput.value
				}
			}

			// the field shows the stored value again
			onInvalidInputDiscarded: {
				if (integerParamEditor.valueParam){
					integerInput.text = integerParamEditor.valueParam.m_value.toString()
				}
			}
		}
	}
}
