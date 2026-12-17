import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcontrols 1.0

// iqt2d::CAnnulusParamsGuiComp: center and both radii of an AnnulusShape
ShapeParamsEditorBase {
	id: annulusParamsEditor

	property var annulus: shapeModel && shapeModel.m_annulus ? shapeModel.m_annulus : null
	property var center: annulus ? annulus.m_center : null

	sourceComp: Component {
		Column {
			width: annulusParamsEditor.width
			spacing: Style.marginS

			ShapeValueInput {
				editor: annulusParamsEditor
				sdlObject: annulusParamsEditor.center
				key: "m_x"
				label: qsTr("Center X")
			}

			ShapeValueInput {
				editor: annulusParamsEditor
				sdlObject: annulusParamsEditor.center
				key: "m_y"
				label: qsTr("Center Y")
			}

			ShapeValueInput {
				editor: annulusParamsEditor
				sdlObject: annulusParamsEditor.annulus
				key: "m_innerRadius"
				label: qsTr("Inner radius")
				bottomValue: 0
			}

			ShapeValueInput {
				editor: annulusParamsEditor
				sdlObject: annulusParamsEditor.annulus
				key: "m_outerRadius"
				label: qsTr("Outer radius")
				bottomValue: 0
			}
		}
	}
}
