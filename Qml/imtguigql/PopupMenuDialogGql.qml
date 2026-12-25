import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtcontrols 1.0


PopupMenuDialog {
	id: popup;

	opacity: 0;

	property string commandId: "";
	property string dataProviderState: ""
	property string filterText: "";

	property var comboDecorator: null;
	property var textField_: null;

	property bool hasLoading: true;

	signal editSignal();
	signal clearSignal();

	onFilterTextChanged: {
		if(popup.textField_ && popup.textField_.text !== popup.filterText){
			popup.textField_.text = popup.filterText
		}
	}

	onHeightChanged: {
		popup.setY();
	}

	onDecorator_Changed: {
		if(!popup.decorator_){
			return
		}

		popup.forceActiveFocus()
		popup.decorator_.topContentLoaderSourceComp = searchField
	}

	function setY(){
	}

	function requestNextBatch(){
	}

	function setTextFocus(focus){
		if(popup.textField_){
			popup.textField_.setFocus(focus);
		}
	}

	function onKeyboardUp(){
		popup.setTextFocus(false)

		popup.hoverBlocked = true;
		if(popup.selectedIndex > 0){
			popup.selectedIndex--;
			popup.decorator_.contentYCorrection(false);
		}
	}

	function onKeyboardDown(){
		popup.setTextFocus(false)

		popup.hoverBlocked = true;

		let elementCount = popup.model.getItemsCount()
		if(popup.selectedIndex >= elementCount - 1){
			popup.createAdditionalQuery();
		}
		else{
			popup.selectedIndex++;
			popup.decorator_.contentYCorrection(true);
		}
	}

	Component {
		id: searchField

		CustomTextField {
			id: filterField;

			z: 100;
			width: popup.width;
			height: popup.comboDecorator ? popup.comboDecorator.height : Style.controlHeightM;
			margin: Style.marginM;
			radius: popup.decorator_ ? popup.decorator_.radius : Style.buttonRadius;
			anchors.top: parent.top;
			anchors.left: parent.left;
			textSize: popup.textSize;
			fontColor: popup.fontColor;
			text: popup.filterText

			Component.onCompleted: {
				popup.textField_ = filterField;

				// The text is typed right after the list is opened
				filterField.forceInputFocus();
			}

			onAccepted: {
				popup.close();
			}

			onTextChanged: {
				// The field is recreated when the popup flips, and its initial text is not a user edit.
				if (popup.filterText === text){
					return;
				}

				popup.filterText = text

				popup.editSignal();
			}

			Binding {
				target: filterField
				property: "text"
				value: popup.filterText
			}

			Button{
				id: clearButton;

				anchors.verticalCenter: filterField.verticalCenter;
				anchors.right: filterField.right;
				anchors.rightMargin: Style.marginXS;

				width: height;
				height: 12;
				z: filterField.z + 1

				decorator: Component{IconButtonDecorator{}}

				iconSource: "../../../" + Style.getIconPath("Icons/Close", Icon.State.On, Icon.Mode.Normal);

				visible: filterField.text !== "";
				enabled: visible;

				onClicked: {
					popup.filterText = "";
					popup.editSignal();
					popup.clearSignal();
				}
			}
		}
	}
}
