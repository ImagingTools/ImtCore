// The runtime, exposed as window.JQ: the QML types by name and what generated code calls.
const engine = require('./Core/engine')
const { defineType, scopedView, methodValue, methodNames, forIn, directName, hideMethod, connectTo, disconnectFrom } = require('./Core/type')
const { QtObject, GroupObject, QtBinding } = require('./Core/QtObject')
const { setRootProvider } = require('./Core/Resources')
const { Qt, callLaterMember } = require('./Qt/Qt')
const { files, load } = require('./QtQml/files')
const { Component } = require('./QtQml/Component')
const { Timer } = require('./QtQml/Timer')
const { Connections } = require('./QtQml/Connections')
const { Binding } = require('./QtQml/Binding')
const { aliasValue, withAliasField, bindAliasField, resolveAliasTarget } = require('./QtQml/AliasValue')
const { ListModel } = require('./QtQml/Models/ListModel')
const { Instantiator } = require('./QtQml/Models/Instantiator')
const { ItemSelectionModel } = require('./QtQml/Models/ItemSelectionModel')
const { TableModel, TableModelColumn } = require('./QtQml/Models/TableModel')
const { Item, Anchors } = require('./QtQuick/Item')
const { FocusScope } = require('./QtQuick/FocusScope')
const { Keys } = require('./QtQuick/Keys')
const { KeyNavigation } = require('./QtQuick/KeyNavigation')
require('./QtQuick/KeyDelivery')
require('./QtQuick/LayoutMirroring')
const { Rectangle, Border } = require('./QtQuick/Rectangle')
const { Gradient, GradientStop } = require('./QtQuick/Gradient')
const { Text } = require('./QtQuick/Text')
const { Font } = require('./QtQuick/Font')
const { TextInput } = require('./QtQuick/TextInput')
const { TextEdit } = require('./QtQuick/TextEdit')
const { Image } = require('./QtQuick/Image')
const { Canvas } = require('./QtQuick/Canvas')
const { MouseArea, MouseDrag } = require('./QtQuick/MouseArea')
const { DropArea } = require('./QtQuick/DropArea')
const { Drag } = require('./QtQuick/Drag')
const { Flickable } = require('./QtQuick/Flickable')
const { Column } = require('./QtQuick/Column')
const { Row } = require('./QtQuick/Row')
const { Flow } = require('./QtQuick/Flow')
const { Repeater } = require('./QtQuick/Repeater')
const { Loader } = require('./QtQuick/Loader')
const { ListView } = require('./QtQuick/ListView')
const { GridView } = require('./QtQuick/GridView')
const { TableView } = require('./QtQuick/TableView')
const { TreeView } = require('./QtQuick/TreeView')
const { HorizontalHeaderView, VerticalHeaderView, HeaderViewDelegate, HorizontalHeaderViewDelegate, VerticalHeaderViewDelegate } = require('./QtQuick/Controls/HeaderView')
const { TableViewDelegate, TreeViewDelegate } = require('./QtQuick/Controls/ViewDelegates')
const { SelectionRectangle } = require('./QtQuick/Controls/SelectionRectangle')
const { DelegateModel, DelegateModelGroup, Package } = require('./QtQml/Models/DelegateModel')
const { TreeModel } = require('./QtQml/Models/TreeModel')
const { DelegateChooser, DelegateChoice } = require('./QtQml/Models/DelegateChooser')
const { Shortcut, StandardKey } = require('./QtQuick/Shortcut')
const { IntValidator } = require('./QtQuick/IntValidator')
const { DoubleValidator } = require('./QtQuick/DoubleValidator')
const { RegularExpressionValidator, RegExpValidator } = require('./QtQuick/RegularExpressionValidator')
const { FontLoader } = require('./QtQuick/FontLoader')
const { State } = require('./QtQuick/State')
const { PropertyChanges, AnchorChanges, ParentChange } = require('./QtQuick/PropertyChanges')
const { StateChangeScript } = require('./QtQuick/StateChangeScript')
const { Transition } = require('./QtQuick/Transition')
const { StateGroup } = require('./QtQuick/StateGroup')
const { Animation } = require('./QtQuick/Animation')
const { PauseAnimation } = require('./QtQuick/PauseAnimation')
const { PropertyAnimation } = require('./QtQuick/PropertyAnimation')
const { NumberAnimation } = require('./QtQuick/NumberAnimation')
const { ColorAnimation } = require('./QtQuick/ColorAnimation')
const { RotationAnimation } = require('./QtQuick/RotationAnimation')
const { SmoothedAnimation } = require('./QtQuick/SmoothedAnimation')
const { XAnimator, YAnimator, ScaleAnimator, RotationAnimator, OpacityAnimator } = require('./QtQuick/Animators')
const { PropertyAction } = require('./QtQuick/PropertyAction')
const { ScriptAction } = require('./QtQuick/ScriptAction')
const { SequentialAnimation } = require('./QtQuick/SequentialAnimation')
const { ParallelAnimation } = require('./QtQuick/ParallelAnimation')
const { Behavior } = require('./QtQuick/Behavior')
const { Easing } = require('./QtQuick/Easing')
const { EasingGroup } = require('./QtQuick/EasingGroup')
const { LayoutAttached } = require('./QtQuick/Layouts/Layout')
const { RowLayout } = require('./QtQuick/Layouts/RowLayout')
const { ColumnLayout } = require('./QtQuick/Layouts/ColumnLayout')
const { GridLayout } = require('./QtQuick/Layouts/GridLayout')
const { StackLayout } = require('./QtQuick/Layouts/StackLayout')
const { FlexboxLayout } = require('./QtQuick/Layouts/FlexboxLayout')
const { LayoutItemProxy } = require('./QtQuick/Layouts/LayoutItemProxy')
const { Window } = require('./QtQuick/Window/Window')
const { FileDialog } = require('./QtQuick/Dialogs/FileDialog')
const { FolderDialog } = require('./QtQuick/Dialogs/FolderDialog')
const { Settings } = require('./QtCore/Settings')
const { QmlWebSocket } = require('./QtWebSockets/WebSocket')
const { DropShadow } = require('./Qt5Compat/GraphicalEffects/DropShadow')
const { TestCase } = require('./QtTest/TestCase')
const { SignalSpy } = require('./QtTest/SignalSpy')

require('./Core/ValueTypes').installConsole()

// Builds a component: bindings are evaluated and onCompleted handlers run once the whole tree exists.
function create(build){
    let previous = engine.beginCreate()
    try {
        let root = build()
        engine.creatingRoot(root)
        return root
    } finally {
        engine.endCreate(previous)
    }
}

// a handler written on a grouped attached property (Keys.onPressed) runs with the item as its object
// x.createQmlObject(...) written in QML (compiler/expr.js): when x is Qt, the object is created in the context of the
// call (QV4 callingQmlContext): the calling file, its scope and the names of the ids; any other x is called as is
function callCreateQmlObject(target, fileQt, scope, ids, ...args){
    if(target && target.$isQt === true) return Qt.$createQmlObject(fileQt.$base || '', scope, ids, ...args)
    return target.createQmlObject(...args)
}

// x.createComponent(...) written in QML: a component of Qt is made in the context of the call (its creation context)
function callCreateComponent(target, scope, ...args){
    let component = target.createComponent(...args)
    if(target && target.$isQt === true && component && component.$build !== undefined) component.$cctx = scope
    return component
}

function handleGroup(group, signal, fn, scope, owner){
    return engine.subscribe(new engine.Link(group, signal, 0, fn, owner, scope))
}

// property alias: the alias' change signal follows the target property
function forward(source, sourceSignal, target, targetSignal){
    engine.connect(source, sourceSignal, (a, b) => engine.emit(target, targetSignal, a, b))
}

// scopeClass: the type of the file of the alias when source is the root of its component and a derived type declares
// the property again (scopedView)
function forwardAliasProperty(source, name, target, targetSignal, scopeClass){
    if(!source?.constructor?.$type) return
    // In Qt a font subproperty shares the notifier of the enclosing QFont.
    const font = source instanceof Font
    if(font) source.$valueAliasObserved = true
    const signal = font ? Font.SIGNAL_valueChanged : (scopeClass || source.constructor).$type.signalByName.get(name + 'Changed')
    if(signal !== undefined) forward(source, signal, target, targetSignal)
}

function aliasTarget(target, name, forList = false, scopeClass = null){
    let prop = (scopeClass || target.constructor).$type.propByName.get(name)
    if(forList){
        if(prop?.kind === 'list') return [target, name, true]
        return target.constructor.$listAliases?.[name]?.(target) || target.constructor.$aliases?.[name]?.(target, true)
    }
    return prop ? [target, prop.id] : target.constructor.$aliases[name](target)
}

function aliasFieldTarget(target, name, field, kind){
    return [...aliasTarget(target, name), field, kind]
}

function readAliasField(target, name, field, kind){
    return aliasValue(target[name], kind)[field]
}

function writeAliasField(target, name, field, kind, next){
    const [owner, id] = aliasTarget(target, name)
    if(next instanceof QtBinding){
        bindAliasField(owner, id, field, kind, next.fn, null, target)
        return
    }
    owner.$removeBindings(id, field, true)
    owner.$write(id, withAliasField(aliasValue(owner.$v[id], kind), field, next))
}

// Binding written on an alias goes to the aliased property, evaluated with the alias owner as self, or with the object
// whose document writes it (subAssign)
function bindAlias(owner, name, fn, scope, self = owner){
    let [target, id, field, kind] = owner.constructor.$aliases[name](owner)
    if(field === undefined) return target.$bind(id, fn, scope, self)
    return bindAliasField(target, id, field, kind, fn, scope, self)
}

// QML methods are bound to their object, also when read as a value: obj.ping.connect(handler).
// The bound function is made on first access and kept on the object.
function defineMethod(Class, name, fn, params){
    let direct = directName(name)
    Object.defineProperty(Class.prototype, direct, { value: fn, configurable: true, writable: true })
    if(!Object.prototype.hasOwnProperty.call(Class, '$qmlMethods')) Class.$qmlMethods = new Set()
    Class.$qmlMethods.add(name)
    if(params){
        if(!Object.prototype.hasOwnProperty.call(Class, '$methodParams')) Class.$methodParams = Object.assign({}, Class.$methodParams)
        Class.$methodParams[name] = params
    }
    Object.defineProperty(Class.prototype, name, {
        get(){
            // kept in a map: a property of the object per method would make most objects slow dictionaries
            let values = this.$methodValues || (this.$methodValues = new Map())
            let bound = values.get(direct)
            if(bound) return bound
            bound = fn.bind(this)
            // the object is the scope of the method (its QML context): Qt.callLater drops its call once the object is gone
            bound.$scopeObject = this
            values.set(direct, bound)
            return bound
        },
        set(value){
            if(!this.$methodValues) this.$methodValues = new Map()
            this.$methodValues.set(direct, value)
            this[direct] = value
        },
        configurable: true,
    })
}

// Parent for the children of obj: the target of a default property alias of Class, or obj itself
function defaultParent(Class, obj){
    return Class.$defaultParent ? Class.$defaultParent(obj) : obj
}
// a child of a type whose default property is an alias of an object property (pane.contentItem): assigned to it
// an object declared in an alias (media: Item {}): appended to the list of an alias of data / children / resources
// (QQmlObjectCreator appends to a list property), else the value of the alias
function aliasAssign(obj, name, child, array = false){
    let list = aliasTarget(obj, name, true)
    if(!list){
        obj[name] = array ? child.map(item => ownValue(obj, item)) : child
        return
    }
    let [owner, prop, typed] = list
    let items = array ? child : [child]
    if(typed){
        const target = owner[prop]
        for(const item of items) target.push(ownValue(owner, item))
        return
    }
    for(const item of items){
        if(item?.$setParent && (prop !== 'children' || item.$isItem)) item.$setParent(owner)
    }
}

// an object made as the value of a property (`property QtObject helper: QtObject {}`, `model: ListModel {}`): its
// QObject parent is the object it was made for (QQmlObjectCreator), which destroys it; no visual parent
function ownValue(owner, value){
    if(!value || !(value instanceof QtObject) || value.$parent || value.$valueOwner || value === owner) return value
    value.$valueOwner = owner
    let list = owner.$valueObjects || (owner.$valueObjects = [])
    list.push(value)
    return value
}

function defaultAssign(Class, obj, child){
    Class.$defaultAssign(obj, child)
}

// The properties of the root context (QQmlContext::setContextProperty of a main.cpp): the objects of the
// contextProperties of the config, made before the root object
const rootContext = {}

function setContextProperty(name, module, type){
    let Class = load(qmlModule(module)[type])
    rootContext[name] = create(() => new Class(null))
}

// A name the compiler could not resolve: the context chain from the scope up through the scopes the
// components were created in (QQmlContext parents). Each context: delegate roles, model / index / modelData, its ids
// ($s.$i, codegen scopeNames), the properties of its object (the scope root); then the root context
function ctx(s, name){
    let found = lookup(s, name)
    if(found === MISSING) throw new ReferenceError(name + ' is not defined')
    return found
}

// `typeof name`: undefined for a name that is nowhere (compiler/expr.js)
function ctxValue(s, name){
    let found = lookup(s, name)
    return found === MISSING ? undefined : found
}

const MISSING = {}

function lookup(s, name){
    for(let scope = s; scope;){
        let c = scope.$ctx
        if(c){
            if(name === 'model') return c.model
            if(name === 'index') return c.index
            if(name === 'modelData') return c.modelData
            if(c.$row && typeof c.$row === 'object' && name in c.$row) return c.$role(name)
        }
        let names = scope.$i
        if(names && Object.prototype.hasOwnProperty.call(names.ids, name)) return scope[names.ids[name]]
        let object = scope[0]
        if(object && typeof object === 'object' && name[0] !== '$' && name in object) return object[name]
        if(scope.$p) scope = scope.$p
        else scope = scope[0] && scope[0].$cctx || null
    }
    if(name in rootContext) return rootContext[name]
    return MISSING
}

// `value as Type` of QML (a type assertion, Qt 6): the value when it is an instance of the type, else null
function as(value, Type){
    if(value === null || value === undefined) return null
    if(typeof Type !== 'function') return value
    return value instanceof Type ? value : null
}

// The nearest model context up the context chain: a component declared in a delegate and created by a Loader
// sees the delegate's model, index and roles
function mctx(s){
    for(let scope = s; scope;){
        if(scope.$ctx) return scope.$ctx
        if(scope.$p) scope = scope.$p
        else scope = scope[0] && scope[0].$cctx || null
    }
    return null
}

// A name of a delegate the compiler did not find: a role of the model, else a name of the contexts above (an id of
// the document the view is in: QQmlContextWrapper looks the role up in the delegate's context, then goes up)
function mrole(s, name){
    let c = mctx(s)
    if(c && c.$row && typeof c.$row === 'object' && name in c.$row) return c.$role(name)
    let found = lookup(s, name)
    if(found !== MISSING) return found
    if(c) return c.$role(name)
    throw new ReferenceError(name + ' is not defined')
}

const modules = {}      // module -> type name -> class
const scripts = {}      // url of a JavaScript resource -> its script (compiler/scripts.js)

// A JavaScript resource: factory(Qt, the context scope, ...its imports) makes an instance and returns its qualifier
// pure: made on its first use (compiler/scripts.js isPure), any other script with each document instance
function script(url, library, factory, imports, pure = false){
    return { url, library, factory, imports, pure, shared: null }
}

// QQmlScriptData::scriptValueForContext: a .pragma library script has one instance, any other one per document
// instance (s: the scope of the document), made on its first use
function si(ref, s){
    if(ref.library || !s) return ref.shared || (ref.shared = instantiate(ref, null))
    let made = s.$js || (s.$js = new Map())
    let instance = made.get(ref)
    if(!instance){
        instance = instantiate(ref, s)
        made.set(ref, instance)
    }
    return instance
}

// the scripts of a document instance, made with its context (QQmlObjectCreator::init): refs or lists of them
function sis(s, refs){
    for(let ref of refs){
        if(Array.isArray(ref)) sis(s, ref)
        else if(!ref.pure) si(ref, s)
    }
}

const moduleScripts = {}    // module -> its qmldir scripts

// a script imported by a script: a library is shared, another script gets an instance of its own in the same context
function instantiate(ref, s){
    let imports = ref.imports().map(i => i && i.factory ? (i.library ? si(i, null) : instantiate(i, s)) : i)
    // `this` at the top level of a script is the global object: a UMD library (moment.js) sets its name there
    return ref.factory.call(globalThis, Qt.$at(ref.url), s, ...imports)
}

// a free name of a script: the importing context, then the global object
function sctx(s, name){
    let found = s ? lookup(s, name) : MISSING
    if(found !== MISSING) return found
    if(name in globalThis) return globalThis[name]
    throw new ReferenceError(name + ' is not defined')
}

function sctxValue(s, name){
    let found = s ? lookup(s, name) : MISSING
    if(found !== MISSING) return found
    return globalThis[name]
}

// `name = value` of a script: a property of an object of the importing context, else a global
function sset(s, name, value){
    for(let scope = s; scope;){
        let object = scope[0]
        if(object && typeof object === 'object' && name[0] !== '$' && name in object){
            object[name] = value
            return value
        }
        if(scope.$p) scope = scope.$p
        else scope = scope[0] && scope[0].$cctx || null
    }
    globalThis[name] = value
    return value
}
const namespaces = {}

function qmlModule(name){
    return modules[name] || (modules[name] = {})
}

// `import imtcontrols 1.0 as ImtControls`: ImtControls.X is the type X of that module; '' is a Qt module
function ns(name){
    if(!namespaces[name]){
        let types = qmlModule(name)
        namespaces[name] = new Proxy(types, {
            has(target, key){ return typeof key === 'string' && !!(types[key] || JQ.types[key]) },
            get(target, key){
                if(typeof key !== 'string') return undefined
                let Class = load(types[key]) || JQ.types[key]
                if(Class && Class.$singleton) return singleton(Class)
                return Class
            },
        })
    }
    return namespaces[name]
}

// `icon.width: 16` where icon is an alias or a property holding an object: the object's property is
// assigned or bound (the expression keeps the owner as its scope object); a plain value is rebuilt
function subAssign(owner, name, entries, scope){
    let target = owner[name]
    if(target && target.constructor && target.constructor.$type && target.$v){
        for(let [key, isExpression, value] of entries){
            let prop = target.constructor.$type.propByName.get(key)
            // an alias of the type of the object: table.cacheBuffer, an alias of the property of a view inside the table
            if(!prop && resolveAliasTarget(target, key)){
                if(isExpression) bindAlias(target, key, value, scope, owner)
                else target[key] = value
                continue
            }
            if(!prop){
                engine.reportError('Cannot assign to non-existent property "' + key + '"', owner.constructor.name + '.' + name)
                continue
            }
            if(prop.group){
                engine.reportError('Cannot assign to group property "' + key + '"', owner.constructor.name + '.' + name)
                continue
            }
            if(isExpression) target.$bind(prop.id, value, scope, owner)
            else target[key] = value
        }
        return
    }
    let prop = owner.constructor.$type.propByName.get(name)
    if(!prop){
        engine.reportError('Cannot assign to non-existent property "' + name + '"', owner.constructor.name)
        return
    }
    let base = target && typeof target === 'object' ? target : {}
    let build = (self, s) => {
        let value = Object.assign(Object.create(Object.getPrototypeOf(base)), base)
        for(let [key, isExpression, v] of entries) value[key] = isExpression ? v.call(self, self, s) : v
        return value
    }
    if(entries.some(entry => entry[1])) owner.$bind(prop.id, build, scope)
    else owner[name] = build(owner, scope)
}

// pragma Singleton types: one instance, created on first use. It is the instance from its construction on: its own
// bindings and Component.onCompleted, run before the creation ends, read the singleton through its name
function singleton(Class){
    if(!Object.prototype.hasOwnProperty.call(Class, '$instance')) create(() => Class.$instance = new Class(null))
    return Class.$instance
}

const Translations = require('./Core/Translations')

function translateIn(context, text, disambiguation, n){
    return Translations.translate(Translations.catalogOf(Qt.uiLanguage), context, text, disambiguation, n)
}

// qsTr of a QML document: in the context of its file (compiler/codegen.js)
const trFunctions = new Map()
function qsTrIn(context){
    let fn = trFunctions.get(context)
    if(!fn) trFunctions.set(context, fn = (text, disambiguation, n) => translateIn(context, text, disambiguation, n))
    return fn
}

// c.a = v, item.color.r = v: a component of a color written (compiler/valueWrites.js). A color is a string that does
// not change: the new color goes where the value came from (the variable, or the property of obj); another value gets
// the member as JavaScript gives it
function cset(value, name, v, assign){
    let color = require('./Core/color').setComponent(value, name, v)
    if(color === null) value[name] = v
    else if(assign) assign(color)
    return v
}
function csetm(obj, key, name, v){
    let value = obj[key]
    let color = require('./Core/color').setComponent(value, name, v)
    if(color === null) value[name] = v
    else obj[key] = color
    return v
}

const JQ = {
    sv: scopedView, forIn, directName, hideMethod, connectTo, disconnectFrom, cset, csetm, qsTrIn, forward, forwardAliasProperty, bindAlias, aliasTarget, aliasFieldTarget, readAliasField, writeAliasField, handleGroup, callCreateQmlObject, files, scripts, script, si, sis, moduleScripts, make: engine.make, inContext: engine.inContext, callCreateComponent, sctx, sctxValue, sset, singleton, defineMethod, defaultParent, defaultAssign, aliasAssign, ownValue, ctx, ctxValue, mctx, mrole, as, ns, qmlModule, subAssign, rootContext, setContextProperty,
    engine, defineType, create,
    batch: engine.batch,
    stats: engine.stats,
    Qt,
    Promise: require('./Core/QmlPromise').QmlPromise,
    // Qt.callLater(obj.name, ...) in the code of a QML document (codegen)
    qtCallLaterMember: (obj, key, ...args) => callLaterMember(obj, key, args),
    // obj.name of a method of a type, read as a value in the code of a QML document (codegen): bound to obj
    methodValue,
    // the names the compiler reads with methodValue
    methodNames: () => methodNames(module.exports.types),
    // QML types by name
    types: {
        QtObject, Component, Timer, Connections, Binding, ListModel, Instantiator, ItemSelectionModel, TableModel, TableModelColumn, TreeModel,
        Item, Anchors, FocusScope, Keys, KeyNavigation, Rectangle, Border, Gradient, GradientStop, Text, Font, TextInput, TextEdit, Image, AnimatedImage: require('./QtQuick/Image').AnimatedImage, BorderImage: require('./QtQuick/BorderImage').BorderImage, Canvas,
        MouseArea, MouseDrag, DropArea, Drag, Flickable, Column, Row, Flow, Grid: require('./QtQuick/Grid').Grid, Repeater, Loader, ListView, GridView, TableView, TreeView, HorizontalHeaderView, VerticalHeaderView, HeaderViewDelegate, TableViewDelegate, TreeViewDelegate, SelectionRectangle, DelegateModel, DelegateModelGroup, Package, Shortcut, StandardKey,
        DelegateChooser, DelegateChoice, ObjectModel: require('./QtQml/Models/ObjectModel').ObjectModel,
        TextSelection: require('./QtQuick/TextSelection').TextSelection, TextDocument: require('./QtQuick/TextDocumentType').TextDocument,
        IntValidator, DoubleValidator, RegularExpressionValidator, RegExpValidator, FontLoader,
        State, PropertyChanges, AnchorChanges, ParentChange, StateChangeScript, Transition, StateGroup,
        AnchorAnimation: require('./QtQuick/LayoutAnimations').AnchorAnimation,
        ParentAnimation: require('./QtQuick/LayoutAnimations').ParentAnimation,
        Animation, PauseAnimation, PropertyAnimation, NumberAnimation, ColorAnimation, RotationAnimation, SmoothedAnimation, SpringAnimation: require('./QtQuick/SpringAnimation').SpringAnimation,
        XAnimator, YAnimator, ScaleAnimator, RotationAnimator, OpacityAnimator, PropertyAction, ScriptAction,
        SequentialAnimation, ParallelAnimation, Behavior, Easing, EasingGroup,
        Accessible: require('./QtQuick/Accessible').Accessible,
        EnterKey: require('./QtQuick/Accessible').EnterKey,
        Screen: require('./QtQuick/Screen').Screen,
        PathView: require('./QtQuick/PathView').PathView,
        ColorDialog: require('./QtQuick/Dialogs/ColorDialog').ColorDialog,
        StandardPaths: require('./QtCore/StandardPaths').StandardPaths,
        ...require('./QtQuick/Path'),
        ...(({ Shape, ShapePath, ShapeGradient, LinearGradient, RadialGradient, ConicalGradient }) => ({ Shape, ShapePath, ShapeGradient, LinearGradient, RadialGradient, ConicalGradient }))(require('./QtQuick/Shapes')),
        ...require('./QtQuick/Touch'),
        ShaderEffect: require('./QtQuick/ShaderEffect').ShaderEffect,
        ...(({ PointerDevice, PointerHandler, TapHandler, PointHandler, HoverHandler, DragHandler, WheelHandler }) => ({ PointerDevice, PointerHandler, TapHandler, PointHandler, HoverHandler, DragHandler, WheelHandler }))(require('./QtQuick/PointerHandlers')),
        ...(({ PlaceholderText, ColorImage, IconImage, IconLabel, PaddedRectangle, ColorType }) => ({ PlaceholderText, ColorImage, IconImage, IconLabel, PaddedRectangle, Color: ColorType }))(require('./QtQuick/Controls/impl')),
        MultiEffect: require('./QtQuick/Effects').MultiEffect, ShaderEffectSource: require('./QtQuick/Effects').ShaderEffectSource,
        ...(({ SortFilterProxyModel, ValueFilter, FunctionFilter, RoleSorter, StringSorter, FunctionSorter }) => ({ SortFilterProxyModel, ValueFilter, FunctionFilter, RoleSorter, StringSorter, FunctionSorter }))(require('./QtQml/Models/SortFilterProxyModel')),
        Translate: require('./QtQuick/Transform').Translate, Scale: require('./QtQuick/Transform').Scale, Rotation: require('./QtQuick/Transform').Rotation, Matrix4x4: require('./QtQuick/Transform').Matrix4x4,
        LayoutAttached, RowLayout, ColumnLayout, GridLayout, StackLayout, LayoutItemProxy, FlexboxLayout,
        WorkerScript: require('./QtQml/WorkerScript').WorkerScript, Window, FileDialog, FolderDialog, Settings, WebSocket: QmlWebSocket, DropShadow, TestCase, SignalSpy,
        // the Locale of QML: Locale.ShortFormat, the type of Qt.locale()
        Locale: require('./Qt/Locale').Locale,
        ...require('./QtPositioning/Coordinate'),
        ...require('./QtLocation/Map'),
        // QtQuick.Controls (Basic) and QtQuick.Templates ('T.Button')
        ...require('./QtQuick/Controls/index').types(),
        'T.HeaderViewDelegate': HeaderViewDelegate,
        // the table controls have no style of their own: the templates are the same types (QtQuick.Templates 6.12)
        'T.HorizontalHeaderView': HorizontalHeaderView, 'T.VerticalHeaderView': VerticalHeaderView,
        'T.TableViewDelegate': TableViewDelegate, 'T.TreeViewDelegate': TreeViewDelegate, 'T.SelectionRectangle': SelectionRectangle,
        HorizontalHeaderViewDelegate, VerticalHeaderViewDelegate,
        SplitHandle: require('./QtQuick/Controls/SplitView').SplitHandle, 'T.SplitHandle': require('./QtQuick/Controls/SplitView').SplitHandle,
    },
    mouse: require('./QtQuick/PointerDelivery'),
    keys: require('./QtQuick/KeyDelivery'),
    keyEvent: require('./QtQuick/KeyEvent'),
    shortcut: require('./QtQuick/Shortcut'),
    flickable: require('./QtQuick/Flickable'),
    translations: require('./Core/Translations'),
    // the translation catalogs the compiler embeds into a bundle (compiler/translations.js)
    addTranslations: Translations.addEmbedded,
    textLayout: require('./QtQuick/TextLayout'),
    // window.qmlTest, the API of the tests: the start-up code of a bundle publishes it (compiler/index.js)
    publishTestApi: (root) => require('./QmlTest/TestApi').publish(root, JQ.types),
    QtObject, GroupObject, Item, Anchors, Rectangle, Text, MouseArea, Column, Row, Component, Timer, FocusScope,
}

// QtLocation and QtPositioning are imported QML modules. The namespace functions/constructors are
// exposed through the same module lookup as their creatable QML types.
Object.assign(qmlModule('QtPositioning'), require('./QtPositioning/Coordinate'))
Object.assign(qmlModule('QtLocation'), require('./QtLocation/Map'))

if(typeof globalThis !== 'undefined'){
    // the translations of Qt.uiLanguage; a binding with qsTr follows it (QQmlEngine::retranslate)
    // qsTr(sourceText, disambiguation, n), qsTranslate(context, sourceText, disambiguation, n), qsTrId(id, n): the
    // message of the context (a qsTr of a JavaScript file has none: any context), with n its numerus form and %n
    globalThis.qsTr = (text, disambiguation, n) => translateIn(null, text, disambiguation, n)
    globalThis.qsTranslate = (context, text, disambiguation, n) => translateIn(context, text, disambiguation, n)
    globalThis.qsTrId = (id, n) => Translations.translateId(Translations.catalogOf(Qt.uiLanguage), id, n)
    if(!globalThis.QT_TRANSLATE_NOOP) globalThis.QT_TRANSLATE_NOOP = (context, text) => text
    if(!globalThis.QT_TRID_NOOP) globalThis.QT_TRID_NOOP = (id) => id
    if(!globalThis.QT_TR_NOOP) globalThis.QT_TR_NOOP = (text) => text
}

require('./Qt/Locale').install()
if(typeof XMLHttpRequest !== 'undefined') require('./QtQml/XMLHttpRequest').install(XMLHttpRequest)
require('./Core/color').installComponents()

if(!String.prototype.arg){
    // QString::arg: replaces the lowest-numbered %N
    Object.defineProperty(String.prototype, 'arg', {
        value: function(...args){
            let result = String(this)
            for(let value of args){
                let match = result.match(/%(\d+)/g)
                if(!match) break
                let lowest = match.map(m => parseInt(m.slice(1))).sort((a, b) => a - b)[0]
                result = result.split('%' + lowest).join(value === undefined || value === null ? '' : String(value))
            }
            return result
        },
        configurable: true,
        writable: true,
    })
}

Qt.$types = JQ.types
Qt.$qmlModules = modules
Qt.$qmlScripts = scripts

JQ.rootPath = ''

setRootProvider(() => JQ.rootPath)

if(typeof window !== 'undefined') window.JQ = JQ

module.exports = JQ
