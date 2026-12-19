import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcontrols 1.0

// The node table of iqt2d::TPolygonBasedParamsGuiComp: one row per node, a node is selected by its header.
// Insert adds a node at (0, 0) before the selected node (or at the end), Remove removes the selected node.
// For a tube polyline (CTubePolylineParamsGuiComp) a node also has its tube range.
Column {
	id: shapeNodeListEditor

	// The ShapeParamsEditorBase the list belongs to
	property var editor: null
	// The SDL object that owns the node array (Polygon2d, Polyline2d, Spline2d or TubePolyline2d)
	property var nodeOwner: null
	// TubePolyline2d: the nodes are TubeNode items with point, tubeMin and tubeMax
	property bool isTube: false

	property int nodeCount: 0
	property int currentNodeIndex: -1
	property bool isReadOnly: editor ? editor.readOnly : true

	width: editor ? editor.width : 0
	spacing: Style.marginS

	function getNodeArray(){
		if(!nodeOwner){
			return null
		}

		let nodeArray = isTube ? nodeOwner.m_nodes : nodeOwner.m_points

		return nodeArray ? nodeArray : null
	}

	function getNode(index){
		let nodeArray = getNodeArray()
		if(!nodeArray || index < 0 || index >= nodeArray.count){
			return null
		}

		return nodeArray.get(index).item
	}

	// The point (Point2d) of a node
	function getNodePoint(index){
		let node = getNode(index)
		if(!node){
			return null
		}

		return isTube ? node.m_point : node
	}

	function refreshCount(){
		let nodeArray = getNodeArray()
		let count = nodeArray ? nodeArray.count : 0
		if(currentNodeIndex >= count){
			currentNodeIndex = -1
		}

		if(nodeCount !== count){
			nodeCount = count
		}
	}

	// As TPolygonBasedParamsGuiComp::OnInsertNode: a node at (0, 0) before the selected node, else at the end
	function insertNode(){
		let nodeArray = getNodeArray()
		if(!nodeArray || isReadOnly){
			return false
		}

		let node = null
		if(isTube){
			node = nodeOwner.createNodesArrayElement()
			node.emplacePoint()
			node.m_point.m_x = 0
			node.m_point.m_y = 0
			// i2d::CTubeNode: tube range -10 .. 10
			node.m_tubeMin = -10
			node.m_tubeMax = 10
		}
		else{
			node = nodeOwner.createPointsArrayElement()
			node.m_x = 0
			node.m_y = 0
		}

		editor.beginModelChanges()
		if(currentNodeIndex >= 0 && currentNodeIndex < nodeArray.count){
			nodeArray.insertElement(currentNodeIndex, node)
		}
		else{
			nodeArray.appendElement(node)
		}
		editor.endModelChanges()
		refreshCount()

		return true
	}

	// As TPolygonBasedParamsGuiComp::OnRemoveNode: the selected node
	function removeNode(){
		let nodeArray = getNodeArray()
		if(!nodeArray || isReadOnly || currentNodeIndex < 0 || currentNodeIndex >= nodeArray.count){
			return false
		}

		editor.beginModelChanges()
		nodeArray.removeElement(currentNodeIndex)
		editor.endModelChanges()
		currentNodeIndex = -1
		refreshCount()

		return true
	}

	onNodeOwnerChanged: {
		currentNodeIndex = -1
		refreshCount()
	}

	Connections {
		target: shapeNodeListEditor.editor
		ignoreUnknownSignals: true
		function onModelRevisionChanged(){
			shapeNodeListEditor.refreshCount()
		}
	}

	Component.onCompleted: {
		refreshCount()
	}

	Repeater {
		id: nodeRepeater

		model: shapeNodeListEditor.nodeCount

		delegate: Column {
			id: nodeDelegate

			width: shapeNodeListEditor.width
			spacing: Style.marginXS

			property int nodeIndex: index
			property bool isCurrent: shapeNodeListEditor.currentNodeIndex === nodeIndex
			// Found again on every change of the model (the elements of the array can be replaced)
			property var nodeItem: shapeNodeListEditor.editor && shapeNodeListEditor.editor.modelRevision >= 0 && shapeNodeListEditor.nodeCount > 0
								   ? shapeNodeListEditor.getNode(nodeIndex) : null
			property var pointItem: nodeItem ? (shapeNodeListEditor.isTube ? nodeItem.m_point : nodeItem) : null

			Rectangle {
				id: nodeHeader

				width: nodeDelegate.width
				height: Style.controlHeightS
				radius: Style.buttonRadius
				color: nodeDelegate.isCurrent ? Style.selectedColor : "transparent"

				Text {
					anchors.verticalCenter: parent.verticalCenter
					anchors.left: parent.left
					anchors.leftMargin: Style.marginM
					text: qsTr("Node") + " " + (nodeDelegate.nodeIndex + 1)
					color: Style.textColor
					font.family: Style.fontFamily
					font.pixelSize: Style.fontSizeM
				}

				MouseArea {
					anchors.fill: parent
					onClicked: {
						shapeNodeListEditor.currentNodeIndex = nodeDelegate.isCurrent ? -1 : nodeDelegate.nodeIndex
					}
				}
			}

			ShapeValueInput {
				editor: shapeNodeListEditor.editor
				sdlObject: nodeDelegate.pointItem
				key: "m_x"
				label: qsTr("X")
			}

			ShapeValueInput {
				editor: shapeNodeListEditor.editor
				sdlObject: nodeDelegate.pointItem
				key: "m_y"
				label: qsTr("Y")
			}

			ShapeValueInput {
				visible: shapeNodeListEditor.isTube
				editor: shapeNodeListEditor.editor
				sdlObject: shapeNodeListEditor.isTube ? nodeDelegate.nodeItem : null
				key: "m_tubeMin"
				label: qsTr("Tube min")
			}

			ShapeValueInput {
				visible: shapeNodeListEditor.isTube
				editor: shapeNodeListEditor.editor
				sdlObject: shapeNodeListEditor.isTube ? nodeDelegate.nodeItem : null
				key: "m_tubeMax"
				label: qsTr("Tube max")
			}
		}
	}

	Row {
		spacing: Style.marginM
		visible: !shapeNodeListEditor.isReadOnly

		Button {
			id: insertButton

			text: qsTr("Insert")
			onClicked: {
				shapeNodeListEditor.insertNode()
			}
		}

		Button {
			id: removeButton

			text: qsTr("Remove")
			enabled: shapeNodeListEditor.currentNodeIndex >= 0
			onClicked: {
				shapeNodeListEditor.removeNode()
			}
		}
	}
}
