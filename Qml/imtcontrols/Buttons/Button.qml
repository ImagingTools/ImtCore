import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtcontrols 1.0

ControlBase {
	id: baseButton;
	objectName: text.replace(/\s/g, '') + "Button"

	decorator: Style.buttonDecorator

	property string text: ""
	// "default" | "primary" | "danger", see ButtonDecorator
	property string variant: "default"
	property string iconSource: ""
	property string tooltipText: "";
	property color textColor: Style.textColor;

	property bool down: false
	property bool hoverEnabled: true
	property bool hovered: enabled && hoverEnabled ? ma.containsMouse : false;
	property bool checkable: false;
	property bool checked: false;
	property bool enabled: true;

	property bool isMenuButton: false;

	property int focusPolicy: Qt.WheelFocus;
	property int focusReason: -1;

	property alias mouseArea: ma;
	property IconProperties icon: buttonIcon;
	property FontProperties font: buttonFont;

	signal clicked();
	signal doubleClicked();
	signal pressed();
	signal released();
	signal entered(real mouseX, real mouseY);
	signal exited(real mouseX, real mouseY);
	signal positionChanged(real mouseX, real mouseY);
	signal toggled();
	signal closeTooltip();

	QtObject {
		id: _private
		function onClicked(){
			if (baseButton.checkable){
				baseButton.checked = !baseButton.checked
				baseButton.toggled()
			}
			baseButton.closeTooltip();
			baseButton.clicked();
		}
	}

	IconProperties{
		id: buttonIcon;
	}

	FontProperties{
		id: buttonFont;
	}

	onDecoratorChanged: {
		if(focus){
			forceActiveFocus()
		}
	}

	// Every policy except these two includes Qt.TabFocus
	activeFocusOnTab: baseButton.enabled && baseButton.focusPolicy !== Qt.NoFocus && baseButton.focusPolicy !== Qt.ClickFocus;

	Keys.onPressed: {
		if (!baseButton.enabled)
			return
		if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_Space){
			event.accepted = true
			_private.onClicked()
		}
	}

	MouseArea{
		id: ma;
		objectName: "MouseArea"

		anchors.fill: parent;

		z: 10;

		enabled: baseButton.enabled;
		hoverEnabled: enabled;
		cursorShape: containsMouse ? Qt.PointingHandCursor : Qt.ArrowCursor;

		onClicked: {
			if (baseButton.enabled){
				_private.onClicked()
			}
		}

		onDoubleClicked: {
			baseButton.doubleClicked();
		}

		onPressed: {
			baseButton.down = true
			baseButton.pressed();
		}

		onReleased: {
			baseButton.down = false
			baseButton.released();
		}

		onEntered: {
			if (baseButton){
				baseButton.entered(mouseX, mouseY);
			}
		}

		onExited: {
			if (baseButton){
				baseButton.exited(mouseX, mouseY);
				baseButton.down = false
			}
		}

		onPositionChanged: {
			if (baseButton){
				baseButton.positionChanged(ma.mouseX, ma.mouseY);
			}
		}

		onCanceled: {
			baseButton.down = false
		}
	}
}
