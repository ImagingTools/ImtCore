import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtcontrols 1.0

Item {
    id: spinBox;
    
    width: 120;
    height: Style.controlHeightM;
    
    property var baseElement: null;
    
    property real value: !baseElement ? 0 : baseElement.startValue;
    
    property var numberReg: !baseElement ? /^.*$/ : baseElement.numberReg;
    
    property real startValue: !baseElement ? 0 : baseElement.startValue;
    property real from: !baseElement ? 0 : baseElement.from;
    property real to: !baseElement ? 99 : baseElement.to;
    property real stepSize: !baseElement ? 1 : baseElement.stepSize;
    
    property bool editable: !baseElement ? true : baseElement.editable;
    property bool wrap: !baseElement ? false : baseElement.wrap;
    
    property string icon: !baseElement ? "" : baseElement.icon;
    
    property string fontColor: Style.textColor
    property int fontSize: Style.fontSizeM;
    property bool textInputEnabled: true
    
    Component.onCompleted: {
        numberTextField.text = String(startValue);
    }
    
    onStartValueChanged: {
        numberTextField.text = String(startValue);
    }
    
    Connections {
        target: spinBox.baseElement ? spinBox.baseElement : undefined
        function onValueChanged(){
            numberTextField.text = target.value
        }
    }
    
    Rectangle{
        id: mainRec;

        anchors.fill: parent;

        // A read-only spin box looks like a read-only text field
        color: spinBox.editable ? Style.inputBackgroundColor : Style.alternateBaseColor;
        radius: Style.textFieldRadius;
        border.width: 1;
        border.color: Style.inputBorderColor;
        
        Item {
            id: numberBlock;
            
            anchors.left: parent.left;
            
            width: parent.width - buttonsBlock.width;
            height: parent.height;
            
            CustomTextField {
                id: numberTextField;
                
                anchors.centerIn: parent;
                
                width: parent.width - Style.marginM;
                height: parent.height - 2*mainRec.border.width;
                fontColor: spinBox.fontColor;
                textSize: spinBox.fontSize;
                borderColorConst: "transparent";
                readOnly: !spinBox.editable || !spinBox.textInputEnabled;
                editingFinishedTimerInterval: 1000

                Keys.onUpPressed: {
                    if (spinBox.baseElement && spinBox.editable){
                        spinBox.baseElement.increase();
                    }
                }

                Keys.onDownPressed: {
                    if (spinBox.baseElement && spinBox.editable){
                        spinBox.baseElement.decrease();
                    }
                }

                onTextChanged: {
                    if (!spinBox.baseElement){
                        return
                    }

                    text = text.replace(",",".");
                }

                onEditingFinished: {
                    if (text === "" || text.search(spinBox.numberReg) < 0){
                       text = spinBox.baseElement.value
                    }
                    else{
                        let value = parseFloat(text)
                        if (value < spinBox.from || value > spinBox.to){
                            text = spinBox.baseElement.value
                        }
                        else{
                            spinBox.baseElement.value = value
                        }
                    }
                }

				BaseText{
					id: textSize

					anchors.left: parent.left
					anchors.leftMargin: numberTextField.textFieldLeftMargin

					visible: false

					text: numberTextField.text
				}

				BaseText{
					id: unitsText

					anchors.verticalCenter: parent.verticalCenter
					anchors.left: textSize.right
					anchors.leftMargin: Style.marginXS

					visible: !spinBox.baseElement ? false : spinBox.baseElement.units !== ""

					text: spinBox.baseElement ? spinBox.baseElement.units : ""
				}
            }
        }
        
        Rectangle{
            id: buttonsBlock;

            anchors.verticalCenter: parent.verticalCenter;
            anchors.right: parent.right;
            anchors.rightMargin: 2*mainRec.border.width;

            color: "transparent";
            // The step buttons are hidden while the value cannot be changed
            visible: spinBox.editable;
            width: spinBox.editable ? Style.buttonWidthS : 0;
            height: parent.height - 2*mainRec.border.width;
            
            Column {
                id: buttonColumn;
                
                anchors.left: parent.left;
                anchors.leftMargin: -mainRec.border.width;
                anchors.verticalCenter: parent.verticalCenter;
                spacing: -mainRec.border.width
                
                width: parent.width +  mainRec.border.width;
                
                Button {
                    id: upButton;
                    width: buttonColumn.width;
                    height: buttonsBlock.height/2 + mainRec.border.width/2;
                    iconSource: spinBox.icon;
                    rotation: 180
                    // The arrow keys of the field step the value, so the step buttons stay out of the Tab order
                    focusPolicy: Qt.NoFocus
                    enabled: !spinBox.editable ? false : !spinBox.baseElement ? true : spinBox.baseElement.value < spinBox.baseElement.to
					decorator: Component{IconButtonDecorator{
							icon.width: upButton.width - 2
							icon.height: upButton.height -2
						}}

					onClicked: {
                        if (spinBox.baseElement){
                            spinBox.baseElement.increase();
                        }
                    }
                }
                
                Button {
                    id: downButton;
                    
                    width: buttonColumn.width;
                    height: buttonsBlock.height/2 + mainRec.border.width/2;

                    iconSource: spinBox.icon;
                    focusPolicy: Qt.NoFocus

                    enabled: !spinBox.editable ? false : !spinBox.baseElement ? true : spinBox.baseElement.value > spinBox.baseElement.from
					decorator: Component{IconButtonDecorator{
							icon.width: downButton.width - 2
							icon.height: downButton.height -2
						}}

                    onClicked: {
                        if (spinBox.baseElement){
                            spinBox.baseElement.decrease();
                        }
                    }
                }
            }
        }
    }//mainRec
    
    Shortcut {
        sequence: "Down";
        enabled: spinBox.focus || numberTextField.activeFocus;
        onActivated: {
            if (spinBox.baseElement){
                spinBox.baseElement.decrease();
            }
        }
    }
    
    Shortcut {
        sequence: "Up";
        enabled: spinBox.focus || numberTextField.activeFocus;
        onActivated: {
            if (spinBox.baseElement){
                spinBox.baseElement.increase();
            }
        }
    }
    
    MouseArea{
        id: wheelMa;
        anchors.fill: parent;
        propagateComposedEvents: true;
        
        onClicked: {
            if(spinBox.editable){
                numberTextField.forceActiveFocus();
            }

            // Keep the click inside the input area so that underlying MouseAreas (e.g. table row) do not take the focus away
            mouse.accepted = spinBox.editable && mouse.x < buttonColumn.mapToItem(wheelMa, 0, 0).x;
        }
        
        onWheel: {
            if (!spinBox.baseElement){
                return
            }
            if(!spinBox.editable){
                return
            }
			spinBox.baseElement.wheel(wheel)
            if(wheel.angleDelta.y > 0){
                spinBox.baseElement.increase();
            }
            else {
                spinBox.baseElement.decrease();
            }
        }
    }
}
