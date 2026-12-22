import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcontrols 1.0

// iqt2d::CPolylineParamsGuiComp (TPolygonBasedParamsGuiComp): the nodes of a Polyline2dShape or a Spline2dShape
ShapeParamsEditorBase {
	id: polylineParamsEditor

	property var polyline: !shapeModel ? null : shapeModel.m_polyline2d ? shapeModel.m_polyline2d : shapeModel.m_spline2d ? shapeModel.m_spline2d : null
	property var nodeList: sourceItem ? sourceItem.nodeList : null

	sourceComp: Component {
		Column {
			width: polylineParamsEditor.width
			spacing: Style.marginS

			property alias nodeList: polylineNodeList

			ShapeNodeListEditor {
				id: polylineNodeList

				editor: polylineParamsEditor
				nodeOwner: polylineParamsEditor.polyline
			}
		}
	}
}
