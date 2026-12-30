import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcontrols 1.0

// iqt2d::CCircleParamsGuiComp (TCircleBasedParamsGuiComp): center and radius of a CircleShape; for an
// OrientedCircleShape also the orientation (i2d::COrientedCircle::IsOrientedOutside)
ShapeParamsEditorBase {
	id: circleParamsEditor

	property var circle: !shapeModel ? null : shapeModel.m_circle ? shapeModel.m_circle : shapeModel.m_orientedCircle ? shapeModel.m_orientedCircle : null
	property var center: circle ? circle.m_center : null
	property bool isOriented: circle !== null && circle.m_isOrientedOutside !== undefined
	property bool isOrientedOutside: false

	function updateOrientation(){
		let value = isOriented && circle.m_isOrientedOutside ? true : false
		if(isOrientedOutside !== value){
			isOrientedOutside = value
		}
	}

	function setOrientedOutside(value){
		if(readOnly || !isOriented || (circle.m_isOrientedOutside ? true : false) === value){
			return
		}

		circle.m_isOrientedOutside = value
		shapeModelEdited()
	}

	onModelRevisionChanged: {
		updateOrientation()
	}

	onCircleChanged: {
		updateOrientation()
	}

	sourceComp: Component {
		Column {
			width: circleParamsEditor.width
			spacing: Style.marginS

			ShapeValueInput {
				editor: circleParamsEditor
				sdlObject: circleParamsEditor.center
				key: "m_x"
				label: qsTr("Center X")
			}

			ShapeValueInput {
				editor: circleParamsEditor
				sdlObject: circleParamsEditor.center
				key: "m_y"
				label: qsTr("Center Y")
			}

			ShapeValueInput {
				editor: circleParamsEditor
				sdlObject: circleParamsEditor.circle
				key: "m_radius"
				label: qsTr("Radius")
				bottomValue: 0
			}

			CheckBoxElementView {
				width: circleParamsEditor.width
				visible: circleParamsEditor.isOriented
				name: qsTr("Oriented outside")
				checkState: circleParamsEditor.isOrientedOutside ? Qt.Checked : Qt.Unchecked
				enabled: !circleParamsEditor.readOnly
				onClicked: {
					circleParamsEditor.setOrientedOutside(!circleParamsEditor.isOrientedOutside)
				}
			}
		}
	}
}
