import QtQuick 2.15

FocusScope {
    id: controlBase;
    
    width: decorator_ ? decorator_.width : 0;
    height: decorator_ ? decorator_.height : 0;

    property Component decorator;
    property var decorator_ : null;

    property alias bindWidthAlias: bindWidth;
    property alias bindHeightAlias: bindHeight;

    property bool widthFromDecorator: false;
    property bool heightFromDecorator: false;

    onDecoratorChanged: {
        decoratorChangedFunc();
    }

    function decoratorChangedFunc(){
        decoratorChangedFuncBase();
        setBindTargets();
    }

    function decoratorChangedFuncBase(){
        if(decorator_){
            decorator_.destroy();
            decorator_ = null;
        }

        if(decorator == null || decorator == undefined){
            return;
        }

        decorator_ = decorator.createObject(controlBase);
        decorator_.baseElement = controlBase;
    }

    function setBindTargets(){
        if (!widthFromDecorator){
            bindWidth.target = decorator_;
        }

        if (!heightFromDecorator){
            bindHeight.target = decorator_;
        }
    }

    Binding {
        id: bindWidth
        property: "width"
        // The decorator goes with the control: giving it back its own size while both are destroyed re-runs its bindings
        restoreMode: Binding.RestoreNone
        value: controlBase.width;
    }

    Binding {
        id: bindHeight
        property: "height"
        restoreMode: Binding.RestoreNone
        value: controlBase.height;
    }
}


