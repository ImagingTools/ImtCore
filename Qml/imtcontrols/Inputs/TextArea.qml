import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0;
import imtcontrols 1.0

ControlBase {
    id: containerTextArea;

    decorator: Style.textAreaDecorator

    property bool isDinamicHeight: true;

	property string text: textArea.text;
    property alias textInputFocus: textArea.focus;
    property alias readOnly: textArea.readOnly;
    property alias horizontalAlignment: textArea.horizontalAlignment;
    //property alias maximumLength: textArea.maximumLength;

    //property alias borderWidth: mainRect.border.width;
    //property alias color: mainRect.color;

    property string placeHolderText;
    property string focusColor: Style.textSelectedColor;

    property string fontColor: Style.textColor;
    property string placeHolderFontColor: Style.placeHolderTextColor;

    property color borderColor:  Style.iconColorOnSelected;
    property string borderColorConst: "";

    property int radius: Style.textFieldRadius;
	property int textSize: Style.fontSizeM;
    property int placeHolderTextSize: textSize;
    property int echoMode: TextInput.Normal;
	property int margin: Style.marginXS;

    property bool fontBold: false;

    property real placeHolderOpacity: 1;
	property bool placeHolderVerticalCentered: true;

	property int editingFinishedInterval: 1000
	property bool notEmitEditingFinishedWhenFocusLost: false

    signal accepted();
    signal cancelled();
    signal textEdited();
    signal editingFinished();

    function decoratorChangedFunc(){
        decoratorChangedFuncBase();

        bindText.target = decorator_

        textArea.setHeight();

        if(!decorator_ || decorator_.z < 0){
            // Not forceActiveFocus: another field may have got the active focus before this control was complete
            if(focus){
                textArea.focus = true;
            }
        }
        else {
            decorator_.focus = focus;
        }
    }

    Keys.onPressed: {
        if (containerTextArea.activeFocus){
            console.log("TextArea onPressed");

            if (event.key == Qt.Key_Escape){
                console.log("Key_Escape");
                containerTextArea.cancelled();
            }
        }
    }

	onTextChanged: {
		textArea.text = text;
	}

    function setFocus(value){
        //textArea.focus = value;
        focus = value;
        if(!decorator_ || decorator_.z < 0){
            textArea.focus = value;
            if(value){
                textArea.forceActiveFocus()
            }
        }
        else {
            decorator_.focus = value;
            if(value){
                decorator_.forceActiveFocus()
            }
        }
    }

    function openInputAction(pointX, pointY){
        inputActions.open(pointX, pointY);
    }

    onFocusChanged: {
        if (containerTextArea.focus){
            if (!containerTextArea.readOnly){
                textArea.selectAll();
            }

            textArea.forceActiveFocus();
        }

        if(decorator_ && decorator_.z >= 0){
            decorator_.focus = focus;
        }
    }



    Binding {
        id: bindText
        property: "text"
        value: containerTextArea.text;
    }


    Timer {
        id: editingFinishedTimer;
		interval: containerTextArea.editingFinishedInterval;

        onTriggered: {
            containerTextArea.editingFinished();
        }
    }

    InputActions {
        id: inputActions;

        onCopyClicked: {
            textArea.copy();
        }

        onCutClicked: {
            textArea.cut();

            containerTextArea.editingFinished();
        }

        onPasteClicked: {
            let oldText = textArea.text;
            textArea.paste();
            let newText = textArea.text;
            if (oldText !== newText){
                containerTextArea.editingFinished();
            }
        }

        onRemoveClicked: {
            if (textArea.selectedText !== ""){
                textArea.remove(textArea.selectionStart, textArea.selectionEnd);

                containerTextArea.editingFinished();
            }
        }

        onSelectAllClicked: {
            textArea.selectAll();
        }
    }


    Flickable{
        id: flick;

        anchors.fill: parent;

        contentWidth: width;
        contentHeight: textArea.paintedHeight + 2*containerTextArea.margin;
        clip: true;
        boundsBehavior: Flickable.StopAtBounds;

        function ensureVisible(r)
        {
            if (flick.contentY >= r.y)
                flick.contentY = r.y;
            else if (flick.contentY + flick.height  <= r.y + r.height + containerTextArea.margin)
                flick.contentY = r.y + r.height - flick.height + 2*containerTextArea.margin;
        }

        TextEdit {
            id: textArea;
            objectName: "TextInput"

			anchors.left: flick.left;
			anchors.right: flick.right;
			anchors.top: flick.top;

			anchors.bottom: flick.bottom;
            anchors.bottomMargin: containerTextArea.margin;

            anchors.topMargin: containerTextArea.margin;
            anchors.leftMargin: containerTextArea.margin;
            anchors.rightMargin: containerTextArea.margin;

            color: containerTextArea.fontColor;
            font.pixelSize: containerTextArea.textSize;
            font.bold: containerTextArea.fontBold;
            font.family: Style.fontFamily;


            verticalAlignment: TextInput.AlignVCenter;
            selectionColor: Style.textSelectedColor;
            selectByMouse: true;
            wrapMode: TextEdit.WordWrap;
            clip: true;
            visible: !containerTextArea.decorator_ || containerTextArea.decorator_.z < 0;
            activeFocusOnTab: !textArea.readOnly;

            // In a form Tab moves to the next field instead of typing a tab character.
            Keys.onTabPressed: {
                let next = textArea.nextItemInFocusChain(true);
                if (next){
                    event.accepted = true;
                    next.forceActiveFocus();
                }
            }


            //for web, do not remove!!!
            onCursorRectangleChanged: {
                if(!containerTextArea.isDinamicHeight){
                    flick.ensureVisible(textArea.cursorRectangle);
                }
            }

            onHeightChanged: {
                setHeight();

            }

            function setHeight (){
                if(containerTextArea.isDinamicHeight  && containerTextArea.decorator_ && containerTextArea.decorator_.z < 0){
                    var newHeigth = textArea.height + 2*containerTextArea.margin;
                    if(newHeigth !== containerTextArea.height){
                        containerTextArea.height = newHeigth;
                    }

                }
                if(containerTextArea.decorator_ && containerTextArea.decorator_.setHeight !== undefined){
                    containerTextArea.decorator_.setHeight();
                }

            }

            onEditingFinished: {
				if(!containerTextArea.notEmitEditingFinishedWhenFocusLost){
					containerTextArea.editingFinished();
				}
            }


            onTextChanged:  {
				containerTextArea.text = text
                containerTextArea.textEdited();

                editingFinishedTimer.restart();
                console.log("TextArea onTextEdited");
            }
        }
    }
}
