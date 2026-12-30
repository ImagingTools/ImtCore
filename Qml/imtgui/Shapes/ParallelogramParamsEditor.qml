import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcontrols 1.0

// A Parallelogram2dShape (i2d::CParallelogram): the corner at the translation and both axes. iqt2d has no editor for
// it; it takes the place of iqt2d::CQuadrangleParamsGuiComp, as the SDL scheme has no quadrangle.
ShapeParamsEditorBase {
	id: parallelogramParamsEditor

	property var parallelogram: shapeModel && shapeModel.m_parallelogram ? shapeModel.m_parallelogram : null
	property var translation: parallelogram ? parallelogram.m_translation : null
	property var axisX: parallelogram ? parallelogram.m_axisX : null
	property var axisY: parallelogram ? parallelogram.m_axisY : null

	sourceComp: Component {
		Column {
			width: parallelogramParamsEditor.width
			spacing: Style.marginS

			ShapeValueInput {
				editor: parallelogramParamsEditor
				sdlObject: parallelogramParamsEditor.translation
				key: "m_x"
				label: qsTr("Corner X")
			}

			ShapeValueInput {
				editor: parallelogramParamsEditor
				sdlObject: parallelogramParamsEditor.translation
				key: "m_y"
				label: qsTr("Corner Y")
			}

			ShapeValueInput {
				editor: parallelogramParamsEditor
				sdlObject: parallelogramParamsEditor.axisX
				key: "m_x"
				label: qsTr("Axis X: X")
			}

			ShapeValueInput {
				editor: parallelogramParamsEditor
				sdlObject: parallelogramParamsEditor.axisX
				key: "m_y"
				label: qsTr("Axis X: Y")
			}

			ShapeValueInput {
				editor: parallelogramParamsEditor
				sdlObject: parallelogramParamsEditor.axisY
				key: "m_x"
				label: qsTr("Axis Y: X")
			}

			ShapeValueInput {
				editor: parallelogramParamsEditor
				sdlObject: parallelogramParamsEditor.axisY
				key: "m_y"
				label: qsTr("Axis Y: Y")
			}
		}
	}
}
