import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0;
import imtcontrols 1.0

ControlBase {
    id: containerTextEdit;

    decorator: Style.textEditDecorator

    property bool isDinamicHeight: true;

    property alias text: textEdit.text;
    property alias textInputFocus: textEdit.focus;
    property alias readOnly: textEdit.readOnly;
    property alias horizontalAlignment: textEdit.horizontalAlignment;
    //property alias maximumLength: textEdit.maximumLength;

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
	// The text and its placeholder start where they do in a text field
	property int margin: Style.marginM;

    property bool fontBold: false;

    property real placeHolderOpacity: 1;

    signal accepted();
    signal cancelled();
    signal textEdited();
    signal editingFinished();

    function decoratorChangedFunc(){
        decoratorChangedFuncBase();

        bindText.target = decorator_

        textEdit.setHeight();

        // Without a decorator the edit draws itself
        if(!decorator_ || decorator_.z < 0){
            // Not forceActiveFocus: another field may have got the active focus before this control was complete
            if(focus){
                textEdit.focus = true;
            }
        }
        else {
            decorator_.focus = focus;
        }
    }

    Keys.onPressed: {
        if (containerTextEdit.activeFocus){
            console.log("CustomTextEdit onPressed");

            if (event.key == Qt.Key_Escape){
                console.log("Key_Escape");
                containerTextEdit.cancelled();
            }
        }
    }

    function setFocus(value){
        //textEdit.focus = value;
        focus = value;
        if(!decorator_ || decorator_.z < 0){
            textEdit.focus = value;
            if(value){
                textEdit.forceActiveFocus()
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
        if (containerTextEdit.focus){
            if (!containerTextEdit.readOnly){
                textEdit.selectAll();
            }

            textEdit.forceActiveFocus();
        }

        if(decorator_ && decorator_.z >= 0){
            decorator_.focus = focus;
        }
    }



    Binding {
        id: bindText
        property: "text"
        value: containerTextEdit.text;
    }


    // Gives what was typed at once, without waiting for the pause after typing (event "CommitInput")
    function commitInput(){
        if (editingFinishedTimer.running){
            editingFinishedTimer.stop();
            containerTextEdit.editingFinished();
        }
    }

    Component.onDestruction: {
        Events.unSubscribeEvent("CommitInput", containerTextEdit.commitInput);
    }

    Timer {
        id: editingFinishedTimer;
        interval: 1000;

        onTriggered: {
            containerTextEdit.editingFinished();
        }
    }

    InputActions {
        id: inputActions;

        onCopyClicked: {
            textEdit.copy();
        }

        onCutClicked: {
            textEdit.cut();

            containerTextEdit.editingFinished();
        }

        onPasteClicked: {
            let oldText = textEdit.text;
            textEdit.paste();
            let newText = textEdit.text;
            if (oldText !== newText){
                containerTextEdit.editingFinished();
            }
        }

        onRemoveClicked: {
            if (textEdit.selectedText !== ""){
                textEdit.remove(textEdit.selectionStart, textEdit.selectionEnd);

                containerTextEdit.editingFinished();
            }
        }

        onSelectAllClicked: {
            textEdit.selectAll();
        }
    }


    Flickable{
        id: flick;

        anchors.fill: parent;

        contentWidth: width;
        contentHeight: textEdit.paintedHeight + 2*containerTextEdit.margin;
        clip: true;
        boundsBehavior: Flickable.StopAtBounds;

        function ensureVisible(r)
        {
            if (flick.contentY >= r.y)
                flick.contentY = r.y;
            else if (flick.contentY + flick.height  <= r.y + r.height + containerTextEdit.margin)
                flick.contentY = r.y + r.height - flick.height + 2*containerTextEdit.margin;
        }

        // A click anywhere in the box puts the cursor after the text: the edit itself is only as high as its text
        MouseArea {
            width: flick.width;
            height: Math.max(flick.height, flick.contentHeight);
            visible: !containerTextEdit.readOnly;
            cursorShape: Qt.IBeamCursor;

            onClicked: {
                textEdit.forceActiveFocus();
                textEdit.cursorPosition = textEdit.text.length;
            }
        }

        TextEdit {
            id: textEdit;

            anchors.left: parent.left;
            anchors.right: parent.right;
            anchors.top: parent.top;

            anchors.bottom: parent.bottom;
            anchors.bottomMargin: containerTextEdit.margin;

            anchors.topMargin: containerTextEdit.margin;
            anchors.leftMargin: containerTextEdit.margin;
            anchors.rightMargin: containerTextEdit.margin;

            color: containerTextEdit.fontColor;
            font.pixelSize: containerTextEdit.textSize;
            font.bold: containerTextEdit.fontBold;
            font.family: Style.fontFamily;


            // A box of a fixed height holds several lines: they start at its top
            verticalAlignment: containerTextEdit.isDinamicHeight ? TextInput.AlignVCenter : TextInput.AlignTop;
            selectionColor: Style.textSelectedColor;
            selectByMouse: true;
            wrapMode: TextEdit.WordWrap;
            clip: true;
            visible: !containerTextEdit.decorator_ || containerTextEdit.decorator_.z < 0;


            //for web, do not remove!!!
            onCursorRectangleChanged: {
                if(!containerTextEdit.isDinamicHeight){
                    flick.ensureVisible(textEdit.cursorRectangle);
                }
            }

            onHeightChanged: {
                setHeight();

            }

            function setHeight (){
                if(containerTextEdit.isDinamicHeight  && containerTextEdit.decorator_ && containerTextEdit.decorator_.z < 0){
                    var newHeigth = textEdit.height + 2*containerTextEdit.margin;
                    if(newHeigth !== containerTextEdit.height){
                        containerTextEdit.height = newHeigth;
                    }

                }
                if(containerTextEdit.decorator_ && containerTextEdit.decorator_.setHeight !== undefined){
                    containerTextEdit.decorator_.setHeight();
                }

            }

            onEditingFinished: {
                containerTextEdit.editingFinished();
            }


            onTextChanged:  {
                containerTextEdit.textEdited();

                editingFinishedTimer.restart();
                Events.subscribeEvent("CommitInput", containerTextEdit.commitInput);
                console.log("CustomTextEdit onTextEdited");
            }
        }
    }
}
