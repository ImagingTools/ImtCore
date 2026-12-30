import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtcontrols 1.0

ControlBase {
    id: container;

    decorator: Style.menuPanelButtonDecorator;

    property string text: "";
    // Short text on the entry, e.g. an unread count; empty shows none
    property string badge: "";
    property string iconSource: "";
	property string textColor: Style.textColor;
    property string fontName: "";

    property bool enabled:  true;
    property bool selected: false;
    property bool highlighted: ma.containsMouse && container.enabled;

    property real imageDecrease: 0.63;
    property real imageSelectedCoeff: 0.73;
	property real fontSize: Style.fontSizeS;

    property int contentWidth: 80;
    property int contentHeight: 80;

    property string decoratorSource;

    property alias subPagesCount: subPagesRepeater.count;

    property Item menuPanelRef: null;
    property alias mouseArea: ma;

    signal clicked;

	activeFocusOnTab: container.enabled;

	Keys.onPressed: {
		if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_Space){
			event.accepted = true;
			container.clicked();
		}
		else if (event.key === Qt.Key_Up || event.key === Qt.Key_Down){
			event.accepted = true;
			container.nextItemInFocusChain(event.key === Qt.Key_Down).forceActiveFocus();
		}
	}

	FocusRing {
		z: 1;
		anchors.leftMargin: Style.marginS;
		anchors.rightMargin: Style.marginS;
		active: container.activeFocus;
	}

    Rectangle {
        id: mainRect;

        anchors.top: container.top;

        width: container.width;
        height: container.height;

        color: "transparent";

        MouseArea{
            id: ma;
            objectName: "MouseArea"

            anchors.fill: parent;

            hoverEnabled: enabled;
            cursorShape: containsMouse ? Qt.PointingHandCursor : Qt.ArrowCursor;

            onClicked: {
                container.clicked();
            }
        }
    }

    Column {
        id: subPagesColumn;

        anchors.top: mainRect.bottom;

        visible: container.selected;

        width: parent.width;

        property int currentIndex: 0;

        Repeater {
            id: subPagesRepeater;

            delegate: SubMenuPanelButtonDecorator {
                id: subPageDelegate;

                width: subPagesColumn.width;
                height: container.height

                selected: subPagesColumn.currentIndex == model.index;
                title: model["name"]

                MouseArea{
                    anchors.fill: parent;

                    hoverEnabled: enabled;
                    cursorShape: containsMouse ? Qt.PointingHandCursor : Qt.ArrowCursor;

                    onClicked: {
                        subPagesColumn.currentIndex = model.index;
                    }
                }
            }
        }
    }
}
