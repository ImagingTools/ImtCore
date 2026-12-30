import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtcontrols 1.0


ControlBase {
    id: customTooltip;

    decorator: Style.tooltipDecorator

    property string text: "";
    property int textFormat: Text.PlainText;

	property int componentWidth: Style.sizeHintXXS;
    property int tooltipWidth: customTooltip.fitToTextWidth ? forWidthText.width + 2.5*customTooltip.textMargin : Math.min(customTooltip.componentWidth, forWidthText.width + 2.5*customTooltip.textMargin);

	property int componentMinHeight: Style.controlHeightL;
    property int componentMargin: Style.marginM;

    property bool fitToTextWidth: false;
    property bool fitToHCenter: false;

    property int componentHeight: Math.max(customTooltip.componentMinHeight, forHeightText.height + 2*customTooltip.textMargin);


    property int fontPixelSize: Style.fontSizeM;
    property bool fontBold: false;
    property string fontColor: Style.textColor;
    property int textMargin: Style.marginXS;
    property int horizontalAlignment: Text.AlignHCenter;

	property int radius: Style.radiusM;
    property string color: Style.baseColor;
    property int borderWidth: 1;
    property string borderColor: Style.borderColor;

    property bool openST: false;
    property var _leaveHandle: null;
    property int waitingDuration: delay;
    property int delay: 500;
    property int timeout: -1;

    // Index this dialog from ModalDialogManager
    property int dialogIndex: -1;

    property real lineHeight: 1;

    property Component tooltipContentComp: hint;
    property Item targetItem: parent;


    Component.onDestruction: {
        customTooltip._unwatchPointerLeave();
        customTooltip.closeTooltip();
    }

    function openTooltipWithCoord(xX, yY){
        if(!customTooltip.openST){

            var point = mapToItem(null, xX, yY);

            open(xX, yY);
        }
    }

    function open(xX, yY){
        customTooltip.dialogIndex = ModalDialogManager.count;

        ModalDialogManager.openDialog(customTooltip.tooltipContentComp, {"x": xX, "y": yY});
        if (ModalDialogManager.backgroundItem){
            ModalDialogManager.backgroundItem.visible = false;
        }

        customTooltip.openST = true;
        customTooltip._watchPointerLeave();
    }

    // Close the tooltip when the pointer leaves the browser window (the web
    // runtime sends no `exited` to the owner in that case).
    // Started when the opening is scheduled (show) or performed directly (open), so a
    // pending delay is cancelled as well. Already watching: keep the subscription.
    function _watchPointerLeave(){
        if (customTooltip._leaveHandle){
            return;
        }

        customTooltip._leaveHandle = PointerLeaveWatcher.watch(function(){
            pauseOpenTooltip.stop();

            pauseCloseTooltip.stop();

            if(customTooltip.decorator_ && customTooltip.decorator_.hide !== undefined){
                customTooltip.decorator_.hide();
            }
            customTooltip.closeTooltip();
        });
    }

    function _unwatchPointerLeave(){
        PointerLeaveWatcher.unwatch(customTooltip._leaveHandle);
        customTooltip._leaveHandle = null;
    }

    function openTooltip(xX, yY){
        if(!customTooltip.openST){
            if (!ModalDialogManager.activeView){
                customTooltip._unwatchPointerLeave();
                return;
            }

            var point = customTooltip.targetItem ? customTooltip.targetItem.mapToItem(null, xX, yY) : mapToItem(null, xX, yY);
            var centeredAdd = customTooltip.fitToTextWidth ? customTooltip.fitToHCenter * (forWidthText.width/2 + customTooltip.textMargin + customTooltip.componentMargin) :
                                                             customTooltip.fitToHCenter * (customTooltip.tooltipWidth/2 + customTooltip.componentMargin);
            if(point.x > ModalDialogManager.activeView.width*2/3){
                if(customTooltip.fitToTextWidth){
                    point.x = point.x - forWidthText.width - 2*customTooltip.textMargin - customTooltip.componentMargin + centeredAdd;
                }
                else{
                    point.x = point.x - customTooltip.tooltipWidth - customTooltip.componentMargin + centeredAdd;
                }
            }
            else{
                point.x = point.x + customTooltip.componentMargin - centeredAdd;
            }

            if(point.y > ModalDialogManager.activeView.height*2/3){
                point.y = point.y - customTooltip.componentHeight - customTooltip.componentMargin;
            }
            else{
                point.y = point.y + 2*customTooltip.componentMargin;
            }

            open(point.x, point.y);
        }
    }

    function closeTooltip(){
        // A new opening may already be pending (show() during the close animation): it still
        // needs the pointer-leave listener to be cancelled.
        if(!pauseOpenTooltip.running){
            customTooltip._unwatchPointerLeave();
        }

        if(customTooltip.openST){
            ModalDialogManager.closeByComp(customTooltip.tooltipContentComp);

            customTooltip.openST = false;
        }
    }

    Text{
        id: forHeightText;

        visible: false;

        width: customTooltip.tooltipWidth - 2*customTooltip.textMargin;

        font.family: Style.fontFamily;
        font.pixelSize:  customTooltip.fontPixelSize;
        font.bold: customTooltip.fontBold;
        color: customTooltip.fontColor;

        horizontalAlignment: customTooltip.horizontalAlignment;
        verticalAlignment: Text.AlignVCenter;

        wrapMode: Text.WrapAtWordBoundaryOrAnywhere;

        textFormat: customTooltip.textFormat;
        text: customTooltip.text;
    }

    Text{
        id: forWidthText;

        visible: false;

        font.family: Style.fontFamily;
        font.pixelSize:  customTooltip.fontPixelSize;
        font.bold: customTooltip.fontBold;
        color: customTooltip.fontColor;

        textFormat: customTooltip.textFormat;
        text: customTooltip.text;
    }

    Component{
        id: hint;

        Rectangle{
            id: compRec;

            width: customTooltip.tooltipWidth;
            height: customTooltip.componentHeight;

            color: customTooltip.color;
            opacity: 0;
            border.color: customTooltip.borderColor;
            border.width: customTooltip.borderWidth;
            radius: customTooltip.radius;

            property Item root: null;
            // A tooltip is only looked at, as QQuickToolTip: opened by hovering, it
            // took the keys from whatever had them - the menu it hovered over, a
            // field being typed into (DialogManagerView gives a dialog focus unless
            // it says otherwise).
            property bool forceFocus: false;

            Component.onCompleted: {
               opacityAnimTo.start();
            }

            function closeAnimFunc(){
                opacityAnimFrom.start();
            }

            NumberAnimation {
                id: opacityAnimTo;

                target: compRec;
                property: "opacity";
                duration: 200
                from: 0; to: 1;
            }

            NumberAnimation {
                id: opacityAnimFrom;

                target: compRec;
                property: "opacity";
                duration: 200
                from: 1; to: 0;
            }

            Text{
                id: compText;
                objectName: customTooltip.objectName ? customTooltip.objectName + "Text" : "";

                anchors.verticalCenter: parent.verticalCenter;
                anchors.left: parent.left;
                anchors.leftMargin: customTooltip.textMargin;

                width: parent.width - 2*customTooltip.textMargin;

                font.family: Style.fontFamily;
                font.pixelSize:  customTooltip.fontPixelSize;
                font.bold: customTooltip.fontBold;
                color: customTooltip.fontColor;

                horizontalAlignment: customTooltip.fitToTextWidth ? Text.AlignLeft: customTooltip.horizontalAlignment;
                verticalAlignment: Text.AlignVCenter;

                wrapMode: customTooltip.fitToTextWidth ? Text.NoWrap : Text.WrapAtWordBoundaryOrAnywhere;

                textFormat: customTooltip.textFormat;
                text: customTooltip.text;

                lineHeight: customTooltip.lineHeight;
            }
        }
    }

    PauseAnimation {
        id: pauseOpenTooltip;

        duration: customTooltip.delay;
        property real x: 0;
        property real y: 0;
        onFinished: {
            if(customTooltip.decorator_ && customTooltip.decorator_.show !== undefined){
                customTooltip.decorator_.show(customTooltip.text, customTooltip.timeout);
            }
            else {
                customTooltip.openTooltip(pauseOpenTooltip.x, pauseOpenTooltip.y);
            }
        }
    }

    PauseAnimation {
        id: pauseCloseTooltip;

        duration: customTooltip.timeout > 0 ? customTooltip.timeout : 1;
        onFinished: {
            customTooltip.hide();
        }
    }


    PauseAnimation {
        id: closeAnim;

        duration: 200;
        onFinished: {
            customTooltip.closeTooltip();
        }
    }

    function show(xX, yY){
        pauseOpenTooltip.x = xX;
        pauseOpenTooltip.y = yY;
        pauseCloseTooltip.stop();
        if(customTooltip.timeout > 0){
            pauseCloseTooltip.start();
        }
        pauseOpenTooltip.restart();
        customTooltip._watchPointerLeave();
    }

    function hide(){
        pauseOpenTooltip.stop();
        pauseCloseTooltip.stop();

        // Nothing is displayed yet, so the pending opening is cancelled. An open tooltip
        // releases the subscription in closeTooltip().
        if(!customTooltip.openST){
            customTooltip._unwatchPointerLeave();
            return;
        }

        if(customTooltip.decorator_ && customTooltip.decorator_.hide !== undefined){
            customTooltip.decorator_.hide();
        }
        else {
            let item = ModalDialogManager.topItem;
            if(item && item.closeAnimFunc !== undefined){
                item.closeAnimFunc()
                closeAnim.start();
            }
            else{
                customTooltip.closeTooltip();
            }
        }
    }

}
