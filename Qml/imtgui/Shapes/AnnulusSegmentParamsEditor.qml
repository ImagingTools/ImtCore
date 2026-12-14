import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcontrols 1.0

// iqt2d::CAnnulusSegmentParamsGuiComp: center, radii and angles of an AnnulusSegmentShape. The angles are radians in
// the model and degrees in the editor; an angle is written only if it differs in the shown decimal places (as there)
ShapeParamsEditorBase {
	id: annulusSegmentParamsEditor

	property var segment: shapeModel && shapeModel.m_annulusSegment ? shapeModel.m_annulusSegment : null
	property var center: segment ? segment.m_center : null

	sourceComp: Component {
		Column {
			width: annulusSegmentParamsEditor.width
			spacing: Style.marginS

			ShapeValueInput {
				editor: annulusSegmentParamsEditor
				sdlObject: annulusSegmentParamsEditor.center
				key: "m_x"
				label: qsTr("Center X")
			}

			ShapeValueInput {
				editor: annulusSegmentParamsEditor
				sdlObject: annulusSegmentParamsEditor.center
				key: "m_y"
				label: qsTr("Center Y")
			}

			ShapeValueInput {
				editor: annulusSegmentParamsEditor
				sdlObject: annulusSegmentParamsEditor.segment
				key: "m_innerRadius"
				label: qsTr("Inner radius")
				bottomValue: 0
			}

			ShapeValueInput {
				editor: annulusSegmentParamsEditor
				sdlObject: annulusSegmentParamsEditor.segment
				key: "m_outerRadius"
				label: qsTr("Outer radius")
				bottomValue: 0
			}

			ShapeValueInput {
				editor: annulusSegmentParamsEditor
				sdlObject: annulusSegmentParamsEditor.segment
				key: "m_beginAngle"
				valueKind: "angle"
				label: qsTr("Begin angle")
			}

			ShapeValueInput {
				editor: annulusSegmentParamsEditor
				sdlObject: annulusSegmentParamsEditor.segment
				key: "m_endAngle"
				valueKind: "angle"
				label: qsTr("End angle")
			}
		}
	}
}
