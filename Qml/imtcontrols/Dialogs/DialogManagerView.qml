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

	// True if an element outside the dialogs has the keyboard focus. The items around this view do not count:
	// they get the focus when a focused element is destroyed
	function isPageFocused(){
		let focusItem = Window.activeFocusItem;
		if (!focusItem){
			return false;
		}

		for (let item = focusItem; item; item = item.parent){
			if (item === container){
				return false;
			}
		}

		for (let item = container.parent; item; item = item.parent){
			if (item === focusItem){
				return false;
			}
		}

		return true;
	}

	ListModel{id: localViewModel; dynamicRoles: true}

	// The second click of a double click on a button that has closed its dialog: it is not meant for what was behind the dialog
	MouseArea {
		id: secondClickArea

		property real pressX: -1
		property real pressY: -1
		readonly property int clickDistance: 10

		anchors.fill: parent
		z: 1
		enabled: modalDialogs.count > 0 || secondClickTimer.running
		acceptedButtons: Qt.AllButtons
		// It lies over all pages, also while it is disabled: they show their own cursors
		cursorShape: undefined

		function isSamePlace(x, y){
			return Math.abs(x - secondClickArea.pressX) <= secondClickArea.clickDistance
					&& Math.abs(y - secondClickArea.pressY) <= secondClickArea.clickDistance
		}

		// Every other press goes on to the dialogs and the page
		onPressed: {
			mouse.accepted = secondClickTimer.running && secondClickArea.isSamePlace(mouse.x, mouse.y)
			secondClickArea.pressX = mouse.x
			secondClickArea.pressY = mouse.y

			for (let i = 0; i < modalDialogs.count; i++){
				modalDialogs.itemAt(i).markPress()
			}
		}
		onDoubleClicked: {}
	}

	Timer {
		id: secondClickTimer
		interval: Qt.styleHints.mouseDoubleClickInterval
	}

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

		onItemRemoved: {
			if (item.isPressTaken){
				secondClickTimer.restart()
			}
		}
		
		delegate: Item {
			id: dialogDelegate;
			
			property bool availableWhileSuspended: false

			anchors.fill: modalDialogs;
			visible: !container.dialogsHidden || dialogDelegate.availableWhileSuspended

			property int dialogIndex: -1;
			// The element that had the keyboard focus before the dialog
			property Item previousFocusItem: null;
			// A popup such as the list of a combo box leaves the focus where it is
			property bool takesFocus: false;
			// The last press was for this dialog. A tooltip lets the presses through to the page: closing it is no answer
			property bool isPressTaken: false;

			function markPress(){
				dialogDelegate.isPressTaken = backgroundArea.visible;
			}

			Component.onCompleted: {
				dialogDelegate.dialogIndex = model.index;
				dialogDelegate.previousFocusItem = Window.activeFocusItem;
				dialogLoader.sourceComponent = model.Component;
			}

			Component.onDestruction: {
				// Not when another dialog has been opened in its place or the answer has already moved the focus
				if (dialogDelegate.takesFocus && ModalDialogManager.count <= dialogDelegate.dialogIndex && !container.isPageFocused()){
					ModalDialogManager.restoreFocus(dialogDelegate.previousFocusItem);
				}
			}

			// Tab and Shift+Tab stay in the dialog: chainStart and chainEnd lie before and behind it in the focus chain
			Keys.onTabPressed: {
				chainStart.nextItemInFocusChain(true).forceActiveFocus();
			}

			Keys.onBacktabPressed: {
				chainEnd.nextItemInFocusChain(false).forceActiveFocus();
			}

			Item {
				id: chainStart;

				activeFocusOnTab: dialogDelegate.takesFocus;
				onActiveFocusChanged: {
					if (chainStart.activeFocus){
						chainEnd.nextItemInFocusChain(false).forceActiveFocus();
					}
				}
			}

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
					// Controls like SpinBox pass composed events on: nothing below the dialog may get them
					onDoubleClicked: {}
					onReleased: {}
					onPressAndHold: {}
					onPressed: {}
					onPositionChanged: {}
				}
			}
			
			Loader {
				id: dialogLoader;
				
				property real  mainWindowWidth: container.width;
				property real  mainWindowHeight: container.height;
				
				property real  mainWindowWidth_prev: 0;
				property real  mainWindowHeight_prev: 0;
				
				property real itemWidth: item ? item.width : 0;
				property real itemHeight: item ? item.height : 0;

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
					if (!dialogLoader.item){
						return;
					}

					if (dialogLoader.item.centered){
						dialogLoader.x = container.width/2 - dialogLoader.width/2;
						dialogLoader.y = container.height/2 - dialogLoader.height/2;
					}
					else {
						dialogLoader.keepInside();
					}
				}
				onItemHeightChanged: {
					if (dialogLoader.item && dialogLoader.item.centered){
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
					
					dialogDelegate.takesFocus = dialogLoader.item.forceFocus !== false && dialogLoader.item.noMouseArea !== true;

					// Not when a field of the dialog has taken the focus itself
					if (dialogDelegate.takesFocus && Window.activeFocusItem === dialogDelegate.previousFocusItem){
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

			Item {
				id: chainEnd;

				activeFocusOnTab: dialogDelegate.takesFocus;
				onActiveFocusChanged: {
					if (chainEnd.activeFocus){
						chainStart.nextItemInFocusChain(true).forceActiveFocus();
					}
				}
			}
		}
	}
}
