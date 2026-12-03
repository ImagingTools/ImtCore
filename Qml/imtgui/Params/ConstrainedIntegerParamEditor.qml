import QtQuick 2.0
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtbaseImtBaseTypesSdl 1.0

ParamEditorBase {
	id: integerParamEditor

	typeId: ParamTypeIdsTypeMetaInfo.s_constrainedIntegerParam

	editorModelComp: Component {
		ConstrainedIntegerParam {}
	}

	property ConstrainedIntegerParam valueParam: editorModel
	property int bottomValue: integerParamEditor.valueParam && integerParamEditor.valueParam.m_minValue ? integerParamEditor.valueParam.m_minValue.m_value : -2147483647
	property int topValue: integerParamEditor.valueParam && integerParamEditor.valueParam.m_maxValue ? integerParamEditor.valueParam.m_maxValue.m_value : 2147483647

	sourceComp: Component {
		IntegerInputElementView {
			width: integerParamEditor.width
			name: integerParamEditor.name
			description: integerParamEditor.description
			controlWidth: Style.sizeHintXS
			text: integerParamEditor.valueParam ? integerParamEditor.valueParam.m_value : 0
			readOnly: integerParamEditor.readOnly
			bottomValue: integerParamEditor.bottomValue
			topValue: integerParamEditor.topValue
			showErrorWhenInvalid: true
			errorText: qsTr("Enter a whole number from %1 to %2").arg(integerParamEditor.bottomValue).arg(integerParamEditor.topValue)

			onEditingFinished: {
				if (integerParamEditor.valueParam){
					integerParamEditor.valueParam.m_value = value
				}
			}
		}
	}
}
