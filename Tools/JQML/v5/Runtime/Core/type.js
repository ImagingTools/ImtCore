// Type layout: properties and signals get numbers once per class (inherited numbering),
// accessors are defined on the prototype; values live in the per-object array $v.
const kinds = require('./values')
const engine = require('./engine')

class TypeInfo {
    constructor(base){
        this.props = base ? base.props.slice() : []
        this.propByName = new Map(base ? base.propByName : [])
        this.signals = base ? base.signals.slice() : []
        this.signalByName = new Map(base ? base.signalByName : [])
        this.handlers = base ? base.handlers.slice() : []
        this.signalArgs = base ? base.signalArgs.slice() : []
        this.initial = base ? base.initial.slice() : []
        this.initialFactories = base ? base.initialFactories.slice() : []
        this.groups = base ? base.groups.slice() : []   // ids of the grouped properties
        this.varIds = base ? base.varIds.slice() : []   // ids of the guarded properties (QtObject guards)
    }

    addSignal(name, args = []){
        let id = this.signals.length
        this.signals.push(name)
        this.signalByName.set(name, id)
        this.handlers.push(null)
        this.signalArgs.push(args)
        return id
    }
}

// QObjectWrapper::method_connect: the receiver of a connection is the object of a signal, else the given this object. A
// function, a function declared in a QML object too, has none and stays connected while the sender lives (checked in Qt 6.8)
function ownerOf(fn, thisObject){
    if(fn && fn.$receiver) return fn.$receiver
    return thisObject && thisObject.$f !== undefined ? thisObject : null
}

// A method of a type of the runtime read from its object as a value (let f = timer.start): bound to the object as a
// QObjectMethod is (QV4::QObjectMethod keeps the object and the method). The bound function is made once for the object
// and the method, so it is the same value each time (Qt.callLater takes the calls of it as one); its object is the
// receiver of a connection to it and the guard of Qt.callLater. A function that is a value of a property, a QML method
// (bound already) or a signal (its facade) is returned as it is
function isObjectMethod(obj, key, fn){
    if(!obj || typeof obj !== 'object' || obj.$f === undefined || typeof key !== 'string') return false
    if(fn.$receiver || fn.$scopeObject || Object.prototype.hasOwnProperty.call(obj, key)) return false
    let Class = obj.constructor
    if(Class.$type && Class.$type.propByName.has(key)) return false
    return !(Class.$qmlAliases && Class.$qmlAliases.includes(key))
}

function methodValue(obj, key){
    let value = obj[key]
    if(typeof value !== 'function' || !isObjectMethod(obj, key, value)) return value
    let methods = obj.$methods
    if(!methods) methods = obj.$methods = new Map()
    let bound = methods.get(value)
    if(!bound){
        bound = value.bind(obj)
        bound.$receiver = obj
        methods.set(value, bound)
    }
    return bound
}

// the names of the methods of the types of the runtime (their prototypes), for the compiler: a member read with one of
// these names, not called, becomes JQ.methodValue(obj, name)
function methodNames(types){
    let names = new Set()
    let seen = new Set()
    for(let key of Object.keys(types)){
        let Class = types[key]
        if(typeof Class !== 'function') continue
        for(let proto = Class.prototype; proto && proto !== Object.prototype && !seen.has(proto); proto = Object.getPrototypeOf(proto)){
            seen.add(proto)
            for(let name of Object.getOwnPropertyNames(proto)){
                if(name === 'constructor' || name[0] === '$' || name[0] === '_') continue
                let descriptor = Object.getOwnPropertyDescriptor(proto, name)
                if(typeof descriptor.value === 'function') names.add(name)
            }
        }
    }
    return names
}

// spec.props: { name: kindName | { kind, initial, effect, get, set, group } }
// spec.signals: [names]; spec.handlers: { signalName: (obj, a, b) => {} } — chained after the base handler
// obj.done(1, 'x') emits, obj.done.connect(fn) / disconnect(fn) subscribe; the callable is made on first use
function defineSignalAccessor(Class, name, id){
    if(Object.getOwnPropertyDescriptor(Class.prototype, name)) return
    Object.defineProperty(Class.prototype, name, {
        get(){
            // Keep a single exported signal inline until a second one is used.
            let facades = this.$facades
            let facade
            if(typeof facades === 'function'){
                if(facades.$signal === id) return facades
                this.$facades = facades = new Map([[facades.$signal, facades]])
            } else if(facades) facade = facades.get(id)
            if(!facade){
                let obj = this
                facade = function(...args){ engine.emitArgs(obj, id, args) }
                facade.$receiver = obj
                facade.connect = (receiver, fn) => {
                    if(typeof receiver === 'function') return engine.connect(obj, id, receiver, null, undefined, ownerOf(receiver, null))
                    fn = typeof fn === 'string' ? receiver[fn] : fn
                    return engine.connect(obj, id, fn, receiver, undefined, ownerOf(fn, receiver))
                }
                facade.disconnect = (receiver, fn) => {
                    if(typeof receiver === 'function') return engine.disconnect(obj, id, receiver)
                    fn = typeof fn === 'string' ? receiver[fn] : fn
                    return engine.disconnect(obj, id, fn, receiver)
                }
                if(facades) facades.set(id, facade)
                else {
                    facade.$signal = id
                    this.$facades = facade
                }
            }
            return facade
        },
        configurable: true,
    })
}

// names of the classes defined so far: a QML type of the bundle is loaded once its class is (Qt.createComponent)
const definedNames = new Set()

function isDefined(name){
    return definedNames.has(name)
}

// the list of a list<T> property as JavaScript sees it (QmlListWrapper): an array whose changes (push, splice, an
// index or the length written) are changes of the property
const LIST_MUTATORS = new Set(['push', 'pop', 'shift', 'unshift', 'splice', 'reverse', 'sort', 'fill', 'copyWithin'])
const listViews = new WeakMap()
function listOf(owner, array, signal){
    let view = listViews.get(array)
    if(view) return view
    let inMethod = 0
    let changed = () => { if(!(owner.$f & engine.DESTROYED)) engine.emit(owner, signal, array, array) }
    view = new Proxy(array, {
        get(target, key){
            let value = target[key]
            if(typeof key === 'string' && LIST_MUTATORS.has(key) && typeof value === 'function'){
                return function(...args){
                    inMethod++
                    let result
                    try {
                        result = value.apply(target, args)
                    } finally {
                        inMethod--
                    }
                    changed()
                    return result === target ? view : result
                }
            }
            return value
        },
        set(target, key, value){
            target[key] = value
            if(!inMethod) changed()
            return true
        },
        deleteProperty(target, key){
            // QQmlListProperty does not expose array slots as deletable properties.
            if(typeof key === 'string' && /^(0|[1-9]\d*)$/.test(key)) return true
            return Reflect.deleteProperty(target, key)
        },
    })
    listViews.set(array, view)
    return view
}

function defineType(Class, spec = {}){
    definedNames.add(Class.name)
    let base = Object.getPrototypeOf(Class).$type || null
    let type = new TypeInfo(base)

    for(let name of Object.keys(spec.props || {})){
        let def = spec.props[name]
        if(typeof def === 'string') def = { kind: def }
        let isGroup = 'group' in def
        let kind = isGroup ? null : kinds[def.kind]
        if(!isGroup && !kind) throw new Error('unknown property kind ' + def.kind + ' of ' + Class.name + '.' + name)

        let id = type.props.length
        let signal = type.addSignal(name + 'Changed')
        defineSignalAccessor(Class, name + 'Changed', signal)
        Class['SIGNAL_' + name + 'Changed'] = signal
        let prop = {
            id: id,
            name: name,
            signal: signal,
            kind: isGroup ? 'group' : def.kind,
            coerce: kind ? kind.coerce : null,
            effect: def.effect || null,
            group: def.group || null,
            readonly: !!def.readonly,
            // QQmlVMEMetaObject guards the objects held by the properties a QML document declares, not by C++ ones (anchors.fill)
            guarded: !!spec.qml && def.kind === 'var',
        }
        type.props.push(prop)
        type.propByName.set(name, prop)
        type.initial.push(isGroup ? null : ('initial' in def ? def.initial : kind.initial))
        if(kind && kind.create) type.initialFactories.push([id, kind.create])
        if(isGroup) type.groups.push(id)
        if(prop.guarded) type.varIds.push(id)

        if(isGroup){
            let Group = def.group
            Object.defineProperty(Class.prototype, name, {
                get(){ return this.$v[id] || (this.$v[id] = new Group(this)) },
                set(value){
                    let group = this.$v[id] || (this.$v[id] = new Group(this))
                    for(let key in value) group[key] = value[key]
                },
                configurable: true,
            })
        } else {
            Object.defineProperty(Class.prototype, name, {
                get: def.get || (['point', 'size', 'rect'].includes(def.kind) ? function(){
                    if(this.$pending) engine.flushPending(this, id)
                    engine.track(this, signal)
                    if(!this.$geometryViews) this.$geometryViews = new Map()
                    if(!this.$geometryViews.has(id)){
                        let owner = this
                        let fields = def.kind === 'point' ? ['x', 'y'] : def.kind === 'size' ? ['width', 'height'] : ['x', 'y', 'width', 'height']
                        this.$geometryViews.set(id, new Proxy({}, {
                            get(target, key){
                                let value = owner.$v[id]
                                let result = value && value[key]
                                return typeof result === 'function' ? result.bind(value) : result
                            },
                            set(target, key, value){
                                if(!fields.includes(key)) return false
                                let current = owner.$v[id]
                                let copy = Object.assign(Object.create(Object.getPrototypeOf(current)), current)
                                copy[key] = Number(value)
                                owner.$assign(id, copy)
                                return true
                            },
                            has(target, key){ return key in (owner.$v[id] || {}) },
                            ownKeys(){ return Reflect.ownKeys(owner.$v[id] || {}) },
                            getOwnPropertyDescriptor(target, key){
                                let value = owner.$v[id]
                                if(value && Object.prototype.hasOwnProperty.call(value, key)) return { configurable: true, enumerable: true, value: value[key], writable: true }
                            },
                        }))
                    }
                    return this.$geometryViews.get(id)
                } : def.kind === 'list' ? function(){
                    if(this.$pending) engine.flushPending(this, id)
                    engine.track(this, signal)
                    // each object its own empty list
                    let value = this.$v[id] || (this.$v[id] = [])
                    return listOf(this, value, signal)
                } : function(){
                    if(this.$pending) engine.flushPending(this, id)
                    engine.track(this, signal)
                    return this.$v[id]
                }),
                set: def.set || (def.readonly
                    ? function(){ throw new TypeError('Cannot assign to read-only property "' + name + '"') }
                    : function(value){ this.$assign(id, value) }),
                configurable: true,
            })
        }
        Class[name.toUpperCase()] = id
    }

    // 'clicked' or 'clicked(mouse)'
    for(let decl of spec.signals || []){
        let match = /^([\w.]+)(?:\((.*)\))?$/.exec(decl)
        let name = match[1]
        let args = match[2] ? match[2].split(',').map(a => a.trim()).filter(Boolean) : []
        let id = type.addSignal(name, args)
        Class['SIGNAL_' + name] = id
        if(name.indexOf('.') < 0) defineSignalAccessor(Class, name, id)
    }

    for(let name of Object.keys(spec.handlers || {})){
        let id = type.signalByName.get(name)
        if(id === undefined) throw new Error('unknown signal ' + name + ' of ' + Class.name)
        let own = spec.handlers[name]
        let inherited = type.handlers[id]
        type.handlers[id] = inherited ? (obj, a, b) => { inherited(obj, a, b); own(obj, a, b) } : own
    }

    Class.$type = type
    if(typeof Class.$defined === 'function') Class.$defined(Class, type, Object.keys(spec.props || {}))
    return Class
}

// A property the base class lets write and the class makes read-only, like Qt (Text.implicitWidth): a JavaScript write
// throws; Class.$readonlyNames tells the compiler
function makeReadonly(Class, name){
    let descriptor = null
    for(let proto = Class.prototype; proto && !descriptor; proto = Object.getPrototypeOf(proto)) descriptor = Object.getOwnPropertyDescriptor(proto, name)
    Object.defineProperty(Class.prototype, name, {
        get: descriptor.get,
        set(){ throw new TypeError('Cannot assign to read-only property "' + name + '"') },
        configurable: true,
    })
    if(!Object.prototype.hasOwnProperty.call(Class, '$readonlyNames')) Class.$readonlyNames = new Set(Class.$readonlyNames || [])
    Class.$readonlyNames.add(name)
}

// A property that a derived QML type declares again overrides the property of its base, and the code of the base keeps
// its own (QQmlPropertyCache: the name is resolved in the context of the file the code is written in). The compiler
// gives that code the object as its file sees it: scopedView(obj, Class) reads and writes the properties and aliases of
// the names Class knows with the accessors of Class; every other name, the change signals too, is the object's own (Qt
// connects root.nameChanged and a Connections of the base to the property of the derived type).
const scopedDescriptors = new WeakMap()     // Class -> name -> accessor descriptor of Class, or null

function scopedDescriptor(Class, name){
    let byName = scopedDescriptors.get(Class)
    if(!byName) scopedDescriptors.set(Class, byName = new Map())
    let descriptor = byName.get(name)
    if(descriptor !== undefined) return descriptor
    descriptor = null
    let type = Class.$type
    if(type && typeof name === 'string' && (type.propByName.has(name) || (Class.$qmlAliases && Class.$qmlAliases.includes(name)))){
        for(let proto = Class.prototype; proto; proto = Object.getPrototypeOf(proto)){
            let own = Object.getOwnPropertyDescriptor(proto, name)
            if(!own) continue
            if(own.get) descriptor = own
            break
        }
    }
    byName.set(name, descriptor)
    return descriptor
}

const scopedHandlers = new WeakMap()        // Class -> Proxy handler

function scopedHandler(Class){
    let handler = scopedHandlers.get(Class)
    if(handler) return handler
    handler = {
        get(target, name){
            let descriptor = scopedDescriptor(Class, name)
            return descriptor ? descriptor.get.call(target) : target[name]
        },
        set(target, name, value){
            let descriptor = scopedDescriptor(Class, name)
            if(!descriptor) target[name] = value
            else if(descriptor.set) descriptor.set.call(target, value)
            else throw new TypeError('Cannot assign to read-only property "' + name + '"')
            return true
        },
    }
    scopedHandlers.set(Class, handler)
    return handler
}

// an object of Class itself has no property of a derived type: it is its own view
function scopedView(obj, Class){
    if(!obj || typeof obj !== 'object' || !Class || obj.constructor === Class || !(obj instanceof Class)) return obj
    let views = obj.$scopedViews || (obj.$scopedViews = new Map())
    let view = views.get(Class)
    if(!view) views.set(Class, view = new Proxy(obj, scopedHandler(Class)))
    return view
}

// the type a Binding of a file resolves the property of target in: the type of the file for the root of its component
// (the compiler sets $ctxRoot and $ctxType), the type of target otherwise
function contextType(owner, target){
    return (owner.$ctxType && owner.$ctxRoot === target ? owner.$ctxType : target.constructor).$type
}

module.exports = { defineType, TypeInfo, isDefined, makeReadonly, scopedView, contextType, isObjectMethod, methodValue, methodNames }
