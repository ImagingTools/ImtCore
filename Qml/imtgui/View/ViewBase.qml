import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcontrols 1.0

Item {
	id: viewBase;

	property string viewTypeId
	property string viewId
	property var model: null
	
	property Component commandsControllerComp: null;
	property CommandsController commandsController: null;
	property bool commandsRequested: false;
	
	property Component commandsDelegateComp: Component {
		ViewCommandsDelegateBase {
			view: viewBase;
		}
	}
	
	property ViewCommandsDelegateBase commandsDelegate: null;
	
	property alias commandsView: headerViewLoader.item;
	property alias commandsViewComp: headerViewLoader.sourceComponent;
	
	property bool readOnly: false;

	property string contentColor: Style.baseColor

	property bool commandsPanelVisible: true
	// The panel takes its place only while it has something to show
	readonly property bool commandsPanelShown: viewBase.commandsPanelVisible && viewBase.commandsController !== null
											   && headerViewLoader.item !== null && headerViewLoader.item.hasVisibleCommands !== false
	property bool commandsSeparatorVisible: true
	property int commandsPanelHeight: Style.controlHeightM + 2 * Style.marginM

	property real viewContentY: viewContent.y
	property real viewContentRightMargin: 0

	property bool hasLeftPanel: false

	property alias dialogManagerView: localView
	property alias leftPanelAlias: leftPanel

	// Skeleton: after showSkeleton() covers the content until the next GUI update has been laid out.
	property bool skeletonEnabled: true
	property Component skeletonComp: Component {
		SkeletonFormView {}
	}
	property bool contentReady: true
	readonly property bool skeletonVisible: viewBase.skeletonEnabled && !viewBase.contentReady && viewBase.loadError === ""

	// Why the content could not be read. It is shown instead of the content: an empty form would look like the data
	property string loadError: ""
	signal reloadRequested()

	// The skeleton or the message covers the content. It takes no keys then either: Tab would lead into a field nobody
	// sees, and the data that arrive later would meet what was typed there
	readonly property bool contentCovered: viewBase.skeletonVisible || viewBase.loadError !== ""

	signal commandsModelChanged(var commandsModel)
	signal commandActivated(string commandId)
	signal commandActivatedWithParams(string commandId, var params)
	signal modelDataChanged(var view, var model)
	signal guiUpdated(var view, var model)
	signal guiVisibleChanged(var view, bool visible)

	onModelChanged: {
		doUpdateGui()
	}

	Connections {
		target: viewBase.model
		function onModelChanged(){
			if (viewBase.internal__.blockingUpdateModel){
				return
			}

			viewBase.modelDataChanged(viewBase, viewBase.model)
		}
	}
	
	Connections {
		target: viewBase.commandsDelegate
		function onCommandActivated(commandId){
			viewBase.commandActivated(commandId)
		}
	}
	
	Component {
		id: commandsDecoratorComp;
		
		CommandsPanel {
			onCommandActivated: {
				if (viewBase.commandsDelegate){
					viewBase.commandsDelegate.commandHandle(commandId, params);
				}
			}
			
			onCommandsReady: {
				viewBase.commandsModelChanged(commandsModel)
			}
		}
	}
	
	function setAlertPanel(alertPanelComp){
		alertPanel.sourceComponent = alertPanelComp;
	}
	
	Loader {
		id: alertPanel;
		anchors.top: parent.top;
		anchors.left: parent.left;
		anchors.right: parent.right;
		height: visible ? Style.controlHeightL: 0;
		visible: alertPanel.item != null && alertPanel.item !== undefined;
		objectName: "ViewBase";
	}
	
	Item {
		id: headerViewItem;
		anchors.top: alertPanel.bottom;
		anchors.left: parent.left;
		anchors.right: parent.right;
		height: visibleState ? viewBase.commandsPanelHeight : 0;
		visible: visibleState

		objectName: "ViewBase";
		property bool visibleState: viewBase.commandsPanelShown

		Loader {
			id: headerViewLoader;
			anchors.verticalCenter: parent.verticalCenter;
			width: parent.width;
			sourceComponent: commandsDecoratorComp;
			onLoaded: {
				if (viewBase.commandsController){
					viewBase.commandsController.commandsView = item;
				}
			}
		}
	}
	
	Rectangle {
		id: separator;
		anchors.top: headerViewItem.bottom;
		width: parent.width;
		height: visibleState ? 1 : 0;
		color: Style.borderColor;
		opacity: 0.5
		visible: visibleState
		property bool visibleState: viewBase.commandsPanelShown

		objectName: "ViewBase";
	}
	
	Rectangle{
		id: leftPanel
		anchors.left: parent.left
		anchors.top: separator.bottom
		anchors.bottom: parent.bottom
		width: viewBase.hasLeftPanel ? 0.5 * Style.sizeHintBXS : 0
		color: viewBase.contentColor
		clip: true
		enabled: !viewBase.contentCovered

		objectName: "ViewBase";
	}

	Rectangle {
		id: viewContent;
		anchors.top: separator.bottom;
		anchors.left: leftPanel.right;
		anchors.right: parent.right;
		anchors.rightMargin: viewBase.viewContentRightMargin
		anchors.bottom: parent.bottom;
		enabled: !viewBase.contentCovered;
		objectName: "ViewBase";
		color: viewBase.contentColor;
	}

	Loader {
		id: skeletonLoader
		anchors.top: separator.bottom
		anchors.left: parent.left
		anchors.right: parent.right
		anchors.bottom: parent.bottom
		z: 999
		objectName: "ViewBase"
		active: viewBase.skeletonVisible
		sourceComponent: viewBase.skeletonComp
	}

	Rectangle {
		id: loadErrorPanel
		anchors.fill: skeletonLoader
		z: 999
		objectName: "ViewBase"
		visible: viewBase.loadError !== ""
		color: viewBase.contentColor

		MouseArea {
			anchors.fill: parent
			hoverEnabled: true
			onWheel: wheel.accepted = true
		}

		Column {
			anchors.centerIn: parent
			width: Math.min(parent.width - 2 * Style.marginXL, Style.sizeHintM)
			spacing: Style.marginL

			BaseText {
				objectName: "LoadErrorText"
				width: parent.width
				horizontalAlignment: Text.AlignHCenter
				wrapMode: Text.Wrap
				text: viewBase.loadError
			}

			Button {
				objectName: "ReloadButton"
				anchors.horizontalCenter: parent.horizontalCenter
				widthFromDecorator: true
				text: qsTr("Try again")
				onClicked: viewBase.reloadRequested()
			}
		}
	}

	// One more frame so the editor is shown only after it has been laid out.
	Timer {
		id: contentReadyTimer
		interval: 0
		repeat: false

		onTriggered: {
			viewBase.contentReady = true
		}
	}

	function showContent(){
		contentReadyTimer.stop()
		viewBase.contentReady = true
	}

	function showLoadError(message){
		contentReadyTimer.stop()
		viewBase.contentReady = false
		viewBase.loadError = message
	}

	function showSkeleton(){
		contentReadyTimer.stop()
		viewBase.loadError = ""
		viewBase.contentReady = false
	}

	DialogManagerView{
		id: localView
		anchors.fill: parent
		z: 1000
		isMainView:false
		objectName: "ViewBase";
	}
	
	Component.onCompleted: {
		for (let i = 0; i < viewBase.children.length; i++){
			if (viewBase.children[i].objectName !== "ViewBase"){
				let element = viewBase.children[i];
				element.parent = viewContent;
				i--;
			}
		}
		
		if (commandsControllerComp){
			commandsController = commandsControllerComp.createObject(viewBase);
			commandsController.view = viewBase;
			requestCommands()
		}
		
		if (commandsDelegateComp){
			commandsDelegate = commandsDelegateComp.createObject(viewBase);
		}
	}
	
	onCommandsDelegateChanged: {
		if (commandsDelegate){
			commandsDelegate.view = viewBase;
		}
	}
	
	onReadOnlyChanged: {
		setReadOnly(readOnly);
	}
	
	onVisibleChanged: {
		requestCommands()

		guiVisibleChanged(viewBase, visible)
	}
	
	Connections {
		target: viewBase.commandsController;
		function onTypeIdChanged(){
			viewBase.requestCommands()
		}

		function onCommandsReceived(typeId, commands){
			viewBase.commandsView.commandsModel = commands
			
			if (viewBase.visible || viewBase.internal__.restoreCommandStates){
				viewBase.internal__.updateStatesFromCache()
				viewBase.internal__.restoreCommandStates = false
			}
		}
	}

	function requestCommands(){
		if (!commandsController || !visible || commandsRequested || commandsController.typeId === ""){
			return
		}

		commandsRequested = true;
		commandsController.getCommands()
	}
	
	// The commands are read again for another language or other permissions, their states stay.
	// A hidden view reads them when it is shown.
	function refreshCommands(){
		viewBase.internal__.cacheCommandsState()

		if (viewBase.visible && viewBase.commandsController){
			viewBase.commandsController.getCommands()
		}
		else{
			viewBase.internal__.restoreCommandStates = true
			viewBase.commandsRequested = false
		}
	}

	// The permissions of the user have changed while the view is open
	signal accessUpdated()

	function updateAccess(){
		viewBase.refreshCommands()
		viewBase.setReadOnly(viewBase.readOnly)
		viewBase.accessUpdated()
	}

	ApplicationEvents {
		onLocalizationChanged: {
			viewBase.refreshCommands()
		}
	}


	function setReadOnly(readOnly){
	}
	
	// for override
	function updateGui(){}
	
	// for override
	function updateModel(){}
	
	// Update representation model from GUI
	function doUpdateModel()
	{
		if (!model || !viewBase.internal__){
			return;
		}
		
		if (readOnly || viewBase.internal__.blockingUpdateModel || viewBase.internal__.blockingUpdateGui){
			return;
		}
		
		console.debug("doUpdateModel", model);
		
		if (model.beginChanges !== undefined){
			model.beginChanges();
		}
		
		viewBase.internal__.blockingUpdateGui = true;
		
		updateModel();
		
		if (model.endChanges !== undefined){
			model.endChanges();
		}

		viewBase.internal__.blockingUpdateGui = false;
	}

	// Update GUI from representation model
	function doUpdateGui()
	{
		console.debug("doUpdateGui");
		if (!model || !viewBase.internal__){
			return;
		}
		
		if (viewBase.internal__.blockingUpdateGui || viewBase.internal__.blockingUpdateModel){
			return;
		}
		
		viewBase.internal__.blockingUpdateModel = true;
		
		updateGui();
		
		viewBase.internal__.blockingUpdateModel = false;

		if (!viewBase.contentReady){
			contentReadyTimer.restart()
		}

		guiUpdated(this, model)
	}
	
	function setBlockingUpdateModel(value){
		viewBase.internal__.blockingUpdateModel = value;
	}
	
	function setBlockingUpdateGui(value){
		if (viewBase.internal__){
			viewBase.internal__.blockingUpdateGui = value;
		}
	}
	
	function guiIsBlocked(){
		if (!viewBase.internal__){
			return false
		}

		return viewBase.internal__.blockingUpdateGui;
	}
	
	property QtObject internal__: QtObject {
		property bool restoreCommandStates: false;
		property bool blockingUpdateGui: false;
		property bool blockingUpdateModel: false;

		property var commandStates: ({})
		
		function cacheCommandsState(){
			commandStates = {}
			if (viewBase.commandsController){
				let commandIds = viewBase.commandsController.getCommandIds()
				for (let i = 0; i < commandIds.length; i++){
					let commandId = commandIds[i]
					commandStates[commandId] = viewBase.commandsController.commandIsEnabled(commandId)
				}
			}
		}
		
		function updateStatesFromCache(){
			if (viewBase.commandsController){
				let keys = Object.keys(commandStates)
				for (let i = 0; i < keys.length; i++){
					let commandId = keys[i]
					let state = commandStates[commandId]
					
					viewBase.commandsController.setCommandIsEnabled(commandId, state)
				}
			}
		}
	}
}


