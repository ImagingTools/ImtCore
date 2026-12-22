import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcontrols 1.0

// iqt2d::CAffineTransformationParamsGuiComp: the translation of an AffineTransformation2dShape and a reset.
// As there, a changed translation resets the transformation to it (CAffineTransformation2d::Reset(translation): no
// rotation, no scaling), and Reset sets the identity.
ShapeParamsEditorBase {
	id: affineTransformationParamsEditor

	property var transformation: shapeModel && shapeModel.m_transformation ? shapeModel.m_transformation : null
	property var translation: transformation ? transformation.m_translation : null

	// CAffineTransformation2d::Reset(translation); the translation in logical coordinates
	function resetTransformation(translationX, translationY){
		if(readOnly || !transformation){
			return false
		}

		beginModelChanges()
		transformation.m_translation.m_x = translationX
		transformation.m_translation.m_y = translationY
		transformation.m_axisX.m_x = 1
		transformation.m_axisX.m_y = 0
		transformation.m_axisY.m_x = 0
		transformation.m_axisY.m_y = 1
		endModelChanges()

		return true
	}

	// The translation given in display units
	function setTranslation(displayX, displayY){
		if(!translation){
			return false
		}

		if(!isValueChanged(translation, "m_x", displayX, "length") && !isValueChanged(translation, "m_y", displayY, "length")){
			return false
		}

		return resetTransformation(getModelValue(displayX, "length"), getModelValue(displayY, "length"))
	}

	sourceComp: Component {
		Column {
			id: affineColumn

			width: affineTransformationParamsEditor.width
			spacing: Style.marginS

			// The translation is written as a whole (Reset), not as single values
			function applyTranslation(){
				if(!translationXInput.acceptableInput || !translationYInput.acceptableInput){
					translationXInput.refresh()
					translationYInput.refresh()

					return
				}

				affineTransformationParamsEditor.setTranslation(translationXInput.value, translationYInput.value)
			}

			ShapeValueInput {
				id: translationXInput

				editor: affineTransformationParamsEditor
				sdlObject: affineTransformationParamsEditor.translation
				key: "m_x"
				label: qsTr("Translation X")
				writesModel: false
				onEditingFinished: {
					affineColumn.applyTranslation()
				}
			}

			ShapeValueInput {
				id: translationYInput

				editor: affineTransformationParamsEditor
				sdlObject: affineTransformationParamsEditor.translation
				key: "m_y"
				label: qsTr("Translation Y")
				writesModel: false
				onEditingFinished: {
					affineColumn.applyTranslation()
				}
			}

			ButtonElementView {
				width: affineTransformationParamsEditor.width
				name: qsTr("Transformation")
				text: qsTr("Reset")
				buttonEnabled: !affineTransformationParamsEditor.readOnly
				onClicked: {
					affineTransformationParamsEditor.resetTransformation(0, 0)
				}
			}
		}
	}
}
