import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcontrols 1.0

// iqt2d::CPosition2dParamsGuiComp: the position of a Point2dShape (pin) or a StarShape
ShapeParamsEditorBase {
	id: position2dParamsEditor

	property var position: shapeModel && shapeModel.m_point ? shapeModel.m_point : null

	sourceComp: Component {
		Column {
			width: position2dParamsEditor.width
			spacing: Style.marginS

			ShapeValueInput {
				editor: position2dParamsEditor
				sdlObject: position2dParamsEditor.position
				key: "m_x"
				label: qsTr("X")
			}

			ShapeValueInput {
				editor: position2dParamsEditor
				sdlObject: position2dParamsEditor.position
				key: "m_y"
				label: qsTr("Y")
			}
		}
	}
}
