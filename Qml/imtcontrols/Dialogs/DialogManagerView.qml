import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtcontrols 1.0
import QtQuick.Window 2.2

Item {
	id: container;

	property bool isMainView: true

	// The main view hides the dialogs while the application is paused, so the message of the lost connection is not under them
	property bool dialogsHidden: container.isMainView && ModalDialogManager.suspended

	property ListModel dialogsModel: isMainView ? ModalDialogManager.modalDialogModels : localViewModel
	// A local view (one per ViewBase) must never render the global list: a dialog holding a ViewBase recreated itself endlessly.
	property bool completed: false
	
	Component.onCompleted: {
		if(visible && isMainView){
			ModalDialogManager.activeView = container;
		}

		completed = true
	}

	ListModel{id: localViewModel; dynamicRoles: true}

	// A dialog opened over an available one, such as its popup or its error message, is available too
	function isAvailableWhileSuspended(index, dialog){
		if (dialog.availableWhileSuspended === true){
			return true;
		}

		let dialogBelow = index > 0 ? modalDialogs.itemAt(index - 1) : null;

		return dialogBelow !== null && dialogBelow.availableWhileSuspended;
	}
	
	Repeater {
		id: modalDialogs;
		
		anchors.fill: parent;
		
		visible: container.dialogsModel && container.dialogsModel.count > 0;
		
		model: container.completed ? container.dialogsModel : null;
		
		delegate: Item {
			id: dialogDelegate;
			
			property bool availableWhileSuspended: false

			anchors.fill: modalDialogs;
			visible: !container.dialogsHidden || dialogDelegate.availableWhileSuspended
	
			Rectangle {
				id: background;

				anchors.fill: parent;
				
				color: Style.overlayBackgroundColor;
				visible: modalDialogs.visible;
				opacity: 0.4;
				
				property alias backgroundAreaItem: backgroundArea;
				MouseArea {
					id: backgroundArea;
					anchors.fill: parent;
					hoverEnabled: true;
					preventStealing: true;
					acceptedButtons: Qt.AllButtons
					
					onWheel: {
						wheel.accepted = true;
					}
					onClicked: {
						mouse.accepted = true;
					}
					onReleased: {}
					onPressAndHold: {}
					onPressed: {}
					onPositionChanged: {}
				}
			}
			
			Loader {
				id: dialogLoader;
				
				sourceComponent: model.Component;
				
				property real  mainWindowWidth: container.width;
				property real  mainWindowHeight: container.height;
				
				property real  mainWindowWidth_prev: 0;
				property real  mainWindowHeight_prev: 0;
				
				property real itemWidth: item.width;
				property real itemHeight: item.height;

				property bool isLast: model.index == modalDialogs.count - 1

				onIsLastChanged: {
					if(dialogLoader.item && dialogLoader.item.escapeEnabled !==undefined){
						dialogLoader.item.escapeEnabled = isLast
					}
				}
				
				clip: false;
				
				onMainWindowWidthChanged: {
					let doNotCorrectPosition = !dialogLoader.item ? false : dialogLoader.item.doNotCorrectPosition == undefined ? false : dialogLoader.item.doNotCorrectPosition;
					let centered = !dialogLoader.item ? false : dialogLoader.item.centered == undefined ? false : dialogLoader.item.centered;
					let pinned = !dialogLoader.item ? false : dialogLoader.item.pinned == undefined ? false : dialogLoader.item.pinned;
					if(dialogLoader.item && !doNotCorrectPosition){
						if(dialogLoader.item && centered){
							dialogLoader.x = container.width/2 - dialogLoader.width/2;
							dialogLoader.y = container.height/2 - dialogLoader.height/2;
						}
						else if(dialogLoader.item && !centered && !pinned){
							let deltaWidth = mainWindowWidth - mainWindowWidth_prev;
							mainWindowWidth_prev = mainWindowWidth;
							dialogLoader.x += deltaWidth;
						}
					}
					
				}
				onMainWindowHeightChanged: {
					var doNotCorrectPosition = !dialogLoader.item ? false : dialogLoader.item.doNotCorrectPosition == undefined ? false : dialogLoader.item.doNotCorrectPosition;
					let centered = !dialogLoader.item ? false : dialogLoader.item.centered == undefined ? false : dialogLoader.item.centered;
					let pinned = !dialogLoader.item ? false : dialogLoader.item.pinned == undefined ? false : dialogLoader.item.pinned;
					if(dialogLoader.item && !doNotCorrectPosition){
						if(dialogLoader.item && centered){
							dialogLoader.x = container.width/2 - dialogLoader.width/2;
							dialogLoader.y = container.height/2 - dialogLoader.height/2;
						}
						else if(dialogLoader.item && !centered && !pinned){
							var deltaHeight = mainWindowHeight - mainWindowHeight_prev;
							mainWindowHeight_prev = mainWindowHeight;
							dialogLoader.y += deltaHeight/2;
						}
					}
				}
				
				// A popup opened at a button near the right edge stays in the window
				function keepInside(){
					if (!dialogLoader.item || dialogLoader.item.centered){
						return;
					}
					let overflow = dialogLoader.x + dialogLoader.item.x + dialogLoader.item.width - container.width;
					if (overflow > 0){
						dialogLoader.item.x = Math.max(-dialogLoader.x, dialogLoader.item.x - overflow);
					}
				}

				onItemWidthChanged: {
					if (dialogLoader.item.centered){
						dialogLoader.x = container.width/2 - dialogLoader.width/2;
						dialogLoader.y = container.height/2 - dialogLoader.height/2;
					}
					else {
						dialogLoader.keepInside();
					}
				}
				onItemHeightChanged: {
					if (dialogLoader.item.centered){
						dialogLoader.x = container.width/2 - dialogLoader.width/2;
						dialogLoader.y = container.height/2 - dialogLoader.height/2;
					}
				}
				
				onLoaded: {
					dialogDelegate.availableWhileSuspended = container.isAvailableWhileSuspended(model.index, dialogLoader.item);

					ModalDialogManager.topItem = dialogLoader.item;
					ModalDialogManager.backgroundItem = background;
					
					dialogLoader.item.root = ModalDialogManager;

					if(dialogLoader.item.escapeEnabled !==undefined){
						dialogLoader.item.escapeEnabled = isLast
					}
					
					if (dialogLoader.item.onBackgroundClicked){
						backgroundArea.clicked.connect(dialogLoader.item.onBackgroundClicked);
					}
					
					if (dialogLoader.item.hiddenBackground != undefined && dialogLoader.item.hiddenBackground){
						background.opacity = 0;
					}
					
					if(dialogLoader.item.noMouseArea != undefined && dialogLoader.item.noMouseArea){
						backgroundArea.visible = false;
					}
					
					for (let key in model.Parameters){
						dialogLoader.item[key] = model.Parameters[key];
					}

					let uuid = UuidGenerator.generateUUID()
					if (dialogLoader.item.uuid !==undefined){
						if(dialogLoader.item.uuid == ""){
							dialogLoader.item.uuid = uuid
							ModalDialogManager.itemUuidList.push(uuid)
						}
						else {
							ModalDialogManager.itemUuidList.push(dialogLoader.item.uuid)
						}
					}
					else {
						ModalDialogManager.itemUuidList.push(uuid)
					}
					
					if (dialogLoader.item.centered){
						dialogLoader.x = container.width/2 - dialogLoader.width/2;
						dialogLoader.y = container.height/2 - dialogLoader.height/2;
					}
					else {
						dialogLoader.keepInside();
					}
					
					if (dialogLoader.item.started){
						dialogLoader.item.started();
					}
					
					if (dialogLoader.item.forceFocus === undefined || dialogLoader.item.forceFocus){
						dialogLoader.item.forceActiveFocus();
					}
					
					if (dialogLoader.item.finished && model.Component){
						if (ModalDialogManager.dialogCallback[model.Component]){
							dialogLoader.item.finished.connect(ModalDialogManager.dialogCallback[model.Component]);
						}
					}
					
					dialogLoader.mainWindowWidth_prev = container.width;
					dialogLoader.mainWindowHeight_prev = container.height;
				}
			}
		}
	}
}
