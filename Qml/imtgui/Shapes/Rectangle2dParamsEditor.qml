import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcontrols 1.0

// iqt2d::CRectangleParamsGuiComp: left, top, right and bottom of a Rectangle2dShape
ShapeParamsEditorBase {
	id: rectangle2dParamsEditor

	property var rectangle: shapeModel && shapeModel.m_rectangle2d ? shapeModel.m_rectangle2d : null
	property var topLeft: rectangle ? rectangle.m_topLeft : null
	property var bottomRight: rectangle ? rectangle.m_bottomRight : null

	sourceComp: Component {
		Column {
			width: rectangle2dParamsEditor.width
			spacing: Style.marginS

			ShapeValueInput {
				editor: rectangle2dParamsEditor
				sdlObject: rectangle2dParamsEditor.topLeft
				key: "m_x"
				label: qsTr("Left")
			}

			ShapeValueInput {
				editor: rectangle2dParamsEditor
				sdlObject: rectangle2dParamsEditor.topLeft
				key: "m_y"
				label: qsTr("Top")
			}

			ShapeValueInput {
				editor: rectangle2dParamsEditor
				sdlObject: rectangle2dParamsEditor.bottomRight
				key: "m_x"
				label: qsTr("Right")
			}

			ShapeValueInput {
				editor: rectangle2dParamsEditor
				sdlObject: rectangle2dParamsEditor.bottomRight
				key: "m_y"
				label: qsTr("Bottom")
			}
		}
	}
}
