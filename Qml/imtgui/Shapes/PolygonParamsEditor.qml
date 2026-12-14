import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcontrols 1.0

// iqt2d::CPolygonParamsGuiComp (TPolygonBasedParamsGuiComp): the nodes of a Polygon2dShape. An open Polygon2d is a
// polyline (iview::CPolylineShape); "Closed" opens and closes it as the action of iqt2d::CPolylineParamsGuiComp
ShapeParamsEditorBase {
	id: polygonParamsEditor

	property var polygon: shapeModel && shapeModel.m_polygon2d ? shapeModel.m_polygon2d : null
	property bool isClosed: false
	property var nodeList: sourceItem ? sourceItem.nodeList : null

	function updateClosed(){
		let value = polygon && polygon.m_isClosed ? true : false
		if(isClosed !== value){
			isClosed = value
		}
	}

	function setClosed(value){
		if(readOnly || !polygon || (polygon.m_isClosed ? true : false) === value){
			return
		}

		polygon.m_isClosed = value
		shapeModelEdited()
	}

	onModelRevisionChanged: {
		updateClosed()
	}

	onPolygonChanged: {
		updateClosed()
	}

	sourceComp: Component {
		Column {
			width: polygonParamsEditor.width
			spacing: Style.marginS

			property alias nodeList: polygonNodeList

			CheckBoxElementView {
				width: polygonParamsEditor.width
				name: qsTr("Closed")
				checkState: polygonParamsEditor.isClosed ? Qt.Checked : Qt.Unchecked
				enabled: !polygonParamsEditor.readOnly
				onClicked: {
					polygonParamsEditor.setClosed(!polygonParamsEditor.isClosed)
				}
			}

			ShapeNodeListEditor {
				id: polygonNodeList

				editor: polygonParamsEditor
				nodeOwner: polygonParamsEditor.polygon
			}
		}
	}
}
