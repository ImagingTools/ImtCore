import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtcontrols 1.0

ItemDelegate {
	id: popupMenuDelegate;
	objectName: popupMenuDelegate.itemId === "" ? "PopupMenuDelegate" : "PopupItem_" + popupMenuDelegate.itemId
	readonly property string itemId: String(model.item ? model.item.m_id : model.Id ? model.Id : model.id ? model.id : "")
	
	decorator: Style.popupItemDelegateDecorator;
	
	property bool selected: false;

	property bool isSeparator: popupMenuDelegate.itemId === "";
	
	// Reference to the control in which the delegate is declared
	property Item containerItem: null;
	property Item rootItem: null;
	property int contentLeftMargin: Style.marginM;

	enabled: (model.item && model.item.m_enabled !==undefined && model.item.m_enabled !==null && model.item.m_enabled == false) ? false : true;
	
	onHeightChanged: {
		internal.checkSeparator();
	}
	
	onIsSeparatorChanged: {
		internal.checkSeparator();
	}
	
	QtObject {
		id: internal;
		
		// The height of the item while it is made a separator, 0 while it is not one
		property real itemHeight: 0;

		// A row added to a model has no data yet when its delegate is made (JQML 5 makes it at once): it looks
		// like a separator until the data comes, and gets its height and its mouse area back then.
		function checkSeparator(){
			if (popupMenuDelegate.isSeparator){
				if (popupMenuDelegate.height !== 5){
					internal.itemHeight = popupMenuDelegate.height;
				}
				popupMenuDelegate.mouseArea.visible = false;
				popupMenuDelegate.height = 5;
			}
			else if (internal.itemHeight > 0){
				let height = internal.itemHeight;
				internal.itemHeight = 0;
				popupMenuDelegate.mouseArea.visible = true;
				popupMenuDelegate.height = height;
			}
		}
	}
}
