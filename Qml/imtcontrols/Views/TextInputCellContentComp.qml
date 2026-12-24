import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtcontrols 1.0

TableCellDelegateBase {
	id: tableCellDelegateBase;
	
	signal editingFinished(string text)
	
	onReused: {
		if (rowIndex >= 0){
			let valueModel = getValue();
			textInput.text = valueModel
			textLabel.text = valueModel
		}
	}
	
	Text {
		id: textLabel;
		textFormat: Text.PlainText;
		
		anchors.verticalCenter: parent.verticalCenter;
		
		width: parent.width;
		
		elide: Text.ElideRight;
		wrapMode: Text.NoWrap;
		
		clip: true;
		
		color: Style.textColor;
		font.family: Style.fontFamily;
		font.pixelSize: Style.fontSizeM;
	}
	
	CustomTextField {
		id: textInput;
		
		anchors.verticalCenter: parent.verticalCenter;
		
		width: parent.width;
		height: 25;
		autoEditingFinished: false;
		
		visible: false;
		
		onEditingFinished: {
			textInput.visible = false;
			textLabel.text = textInput.text;
			tableCellDelegateBase.setValue(textInput.text);
			
			tableCellDelegateBase.editingFinished(textInput.text)
		}
	}
	
	MouseArea {
		id: ma;
		
		z: textInput.z + 1;
		
		anchors.fill: parent;
		
		onClicked: {
			mouse.accepted = true;
		}
		
		onDoubleClicked: {
			mouse.accepted = true;
			textInput.visible = true;
			textInput.forceActiveFocus();
		}
	}
}
