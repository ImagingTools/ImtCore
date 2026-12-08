import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0

TableCellDelegateBase {
	id: delegateContainer

	property alias cellText: tableCellText

	onReused: {
		let value = delegateContainer.getValue()
		delegateContainer.cellText.text = value ? Qt.formatDateTime(new Date(String(value)), "dd.MM.yyyy hh:mm:ss") : ""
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
	}
}
