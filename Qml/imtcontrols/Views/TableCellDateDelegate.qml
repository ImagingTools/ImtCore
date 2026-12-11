import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtcontrols 1.0

TableCellDelegateBase {
	id: delegateContainer

	property alias cellText: tableCellText

	property string fullText: ""
	property string shortText: ""

	onReused: {
		let value = delegateContainer.getValue()
		delegateContainer.fullText = Functions.dateTimeText(value)
		delegateContainer.shortText = Functions.dateText(value)
		delegateContainer.updateText()
	}

	// A narrow column shows the whole date rather than the date and a cut time; the width is estimated, a cell is not measured
	function updateText(){
		let fullWidth = delegateContainer.fullText.length * tableCellText.font.pixelSize * 0.6
		delegateContainer.cellText.text = fullWidth > tableCellText.width && delegateContainer.shortText !== "" ? delegateContainer.shortText : delegateContainer.fullText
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

		onWidthChanged: {
			delegateContainer.updateText()
		}
	}
}
