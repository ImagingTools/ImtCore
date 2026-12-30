import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcontrols 1.0

// iqt2d::CTubePolylineParamsGuiComp: the nodes of a TubePolyline2dShape with their tube ranges, and whether the tube
// polyline is closed
ShapeParamsEditorBase {
	id: tubePolylineParamsEditor

	property var tubePolyline: shapeModel && shapeModel.m_tubePolyline2d ? shapeModel.m_tubePolyline2d : null
	property bool isClosed: false
	property var nodeList: sourceItem ? sourceItem.nodeList : null

	function updateClosed(){
		let value = tubePolyline && tubePolyline.m_isClosed ? true : false
		if(isClosed !== value){
			isClosed = value
		}
	}

	function setClosed(value){
		if(readOnly || !tubePolyline || (tubePolyline.m_isClosed ? true : false) === value){
			return
		}

		tubePolyline.m_isClosed = value
		shapeModelEdited()
	}

	onModelRevisionChanged: {
		updateClosed()
	}

	onTubePolylineChanged: {
		updateClosed()
	}

	sourceComp: Component {
		Column {
			width: tubePolylineParamsEditor.width
			spacing: Style.marginS

			property alias nodeList: tubeNodeList

			CheckBoxElementView {
				width: tubePolylineParamsEditor.width
				name: qsTr("Closed")
				checkState: tubePolylineParamsEditor.isClosed ? Qt.Checked : Qt.Unchecked
				enabled: !tubePolylineParamsEditor.readOnly
				onClicked: {
					tubePolylineParamsEditor.setClosed(!tubePolylineParamsEditor.isClosed)
				}
			}

			ShapeNodeListEditor {
				id: tubeNodeList

				editor: tubePolylineParamsEditor
				nodeOwner: tubePolylineParamsEditor.tubePolyline
				isTube: true
			}
		}
	}
}
