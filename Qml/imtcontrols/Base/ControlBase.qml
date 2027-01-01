import QtQuick 2.15
import Acf 1.0
import imtcontrols 1.0

FocusScope {
    id: controlBase;
    
    width: decorator_ ? decorator_.width : 0;
    height: decorator_ ? decorator_.height : 0;

    property Component decorator;
    property var decorator_ : null;
    // The decorator that follows the size of the control, see bindWidth
    property var sizedDecorator_ : null;
    // No decorator is created before the control is complete, see onDecoratorChanged
    property bool isCompleted_: false;

    property alias bindWidthAlias: bindWidth;
    property alias bindHeightAlias: bindHeight;

    property bool widthFromDecorator: false;
    property bool heightFromDecorator: false;

    // While a delegate of a Repeater with an array or a number as its model is being created, Qt makes every name looked
    // up in its context (Math, Style, ids) an undefined property of the model data. So the first decorator waits for
    // Component.onCompleted
    onDecoratorChanged: {
        if (controlBase.isCompleted_){
            decoratorChangedFunc();
        }
    }

    Component.onCompleted: {
        controlBase.isCompleted_ = true;
        decoratorChangedFunc();
    }

    onActiveFocusChanged: {
        if (controlBase.activeFocus){
            Functions.showInView(controlBase, Style.marginM);
        }
    }

    // Called when the control is complete and on each later change of the decorator. A control that sets up its decorator
    // overrides it and calls decoratorChangedFuncBase first: in its onDecoratorChanged decorator_ may not exist yet
    function decoratorChangedFunc(){
        decoratorChangedFuncBase();
    }

    function decoratorChangedFuncBase(){
        sizedDecorator_ = null;

        if(decorator_){
            decorator_.destroy();
            decorator_ = null;
        }

        if(decorator == null || decorator == undefined){
            return;
        }

        decorator_ = decorator.createObject(controlBase);
        decorator_.baseElement = controlBase;

        // Only now, when the control has taken the size of the new decorator: before it the control is empty
        // and would write its zero size into the decorator
        sizedDecorator_ = decorator_;
    }

    // The targets are bound and not set with the decorator: widthFromDecorator may be read only after it, and one size
    // written into the decorator would cut its own binding, e.g. a button would not grow with its text any more
    Binding {
        id: bindWidth
        target: controlBase.widthFromDecorator ? null : controlBase.sizedDecorator_
        property: "width"
        // The decorator goes with the control: giving it back its own size while both are destroyed re-runs its bindings
        restoreMode: Binding.RestoreNone
        value: controlBase.width;
    }

    Binding {
        id: bindHeight
        target: controlBase.heightFromDecorator ? null : controlBase.sizedDecorator_
        property: "height"
        restoreMode: Binding.RestoreNone
        value: controlBase.height;
    }
}


