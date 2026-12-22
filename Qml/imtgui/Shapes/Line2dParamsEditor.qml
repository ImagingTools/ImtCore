import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcontrols 1.0

// iqt2d::CLine2dParamsGuiComp: both points of a Line2dShape
ShapeParamsEditorBase {
	id: line2dParamsEditor

	property var line: shapeModel && shapeModel.m_line ? shapeModel.m_line : null
	property var point1: line ? line.m_point1 : null
	property var point2: line ? line.m_point2 : null

	sourceComp: Component {
		Column {
			width: line2dParamsEditor.width
			spacing: Style.marginS

			ShapeValueInput {
				editor: line2dParamsEditor
				sdlObject: line2dParamsEditor.point1
				key: "m_x"
				label: qsTr("Point 1 X")
			}

			ShapeValueInput {
				editor: line2dParamsEditor
				sdlObject: line2dParamsEditor.point1
				key: "m_y"
				label: qsTr("Point 1 Y")
			}

			ShapeValueInput {
				editor: line2dParamsEditor
				sdlObject: line2dParamsEditor.point2
				key: "m_x"
				label: qsTr("Point 2 X")
			}

			ShapeValueInput {
				editor: line2dParamsEditor
				sdlObject: line2dParamsEditor.point2
				key: "m_y"
				label: qsTr("Point 2 Y")
			}
		}
	}
}
