import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtcontrols 1.0

TableCellDelegateBase {
	id: delegateContainer

	property alias cellText: tableCellText

	onReused: {
		tableCellText.text = Functions.dateTimeText(delegateContainer.getValue())
	}

	TableCellText {
		id: tableCellText

		anchors.left: parent.left
		anchors.leftMargin: delegateContainer && delegateContainer.rowDelegate ? delegateContainer.rowDelegate.textLeftMargin : 0
		anchors.right: parent.right
		anchors.rightMargin: delegateContainer && delegateContainer.rowDelegate ? delegateContainer.rowDelegate.textRightMargin : 0
		anchors.verticalCenter: parent.verticalCenter
		rowDelegate: delegateContainer ? delegateContainer.rowDelegate : null;
		columnIndex: delegateContainer ? delegateContainer.columnIndex : -1

		elide: Text.ElideMiddle
	}

	TooltipArea {
		text: tableCellText.text
		mouseArea: hoverArea
	}

	MouseArea {
		id: hoverArea
		anchors.fill: parent
		acceptedButtons: Qt.NoButton
		enabled: tableCellText.text !== "" && tableCellText.implicitWidth > tableCellText.width
	}
}
