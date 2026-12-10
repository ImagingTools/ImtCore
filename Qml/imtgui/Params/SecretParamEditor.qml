import QtQuick 2.0
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtbaseImtBaseTypesSdl 1.0

// The secret is never shown: an empty text keeps it, an entered one replaces it
ParamEditorBase {
	id: secretParamEditor
	
	typeId: ParamTypeIdsTypeMetaInfo.s_secretParam
	
	editorModelComp: Component {
		SecretParam {}
	}
	
	property SecretParam secretParam: editorModel
	property int controlWidth: Style.sizeHintXS

	sourceComp: Component {
		TextInputElementView {
			width: secretParamEditor.width
			name: secretParamEditor.name
			description: secretParamEditor.description
			controlWidth: secretParamEditor.controlWidth
			echoMode: TextInput.Password
			placeHolderText: secretParamEditor.secretParam && secretParamEditor.secretParam.m_isSet ? qsTr("The password is set. Leave empty to keep it.") : qsTr("Not set")
			text: secretParamEditor.secretParam ? secretParamEditor.secretParam.m_text : ""
			readOnly: secretParamEditor.readOnly
			onEditingFinished: {
				if (secretParamEditor.secretParam){
					secretParamEditor.secretParam.m_text = text
				}
			}
		}
	}
}
