const engine = require('./engine')
const { defineType } = require('./type')

// set for one $write: animations write past the Behavior of the property (BypassInterceptor)
let bypassInterceptor = false
function writeBypassingInterceptor(obj, id, value){
    bypassInterceptor = true
    obj.$write(id, value)
    bypassInterceptor = false
}

// Qt.binding(fn) result; assigning it to a property creates a binding instead of a value
class QtBinding {
    constructor(fn){
        this.fn = fn
    }
}

// Base of every QML object: property values in $v, subscribers in $subs,
// active bindings chained in $bindings, tree in $parent/$children.
class QtObject {
    constructor(parent = null){
        this.$v = this.constructor.$type.initial.slice()
        for(let [id, create] of this.constructor.$type.initialFactories) this.$v[id] = create()
        this.$f = 0
        this.$subs = null
        this.$bindings = null
        this.$parent = null
        this.$children = null
        this.$scope = null
        if(parent) this.$setParent(parent)
    }

    // Assignment from QML code: breaks the binding of the property.
    // Assignment from QML code breaks the binding of the property, except when it happens while that
    // binding is updating (a handler of its own change notification, WebDiff_137)
    $assign(id, value){
        if(value instanceof QtBinding){
            let fn = value.fn
            this.$bind(id, (self) => fn.call(self))
            return
        }
        this.$removeBindings(id, undefined, true)
        this.$write(id, value)
    }

    // Write without touching the binding (used by bindings and the runtime).
    $write(id, value, allowTail){
        // a Behavior on the property gets the write instead (QQmlPropertyValueInterceptor)
        let skip = bypassInterceptor
        bypassInterceptor = false
        if(!skip && this.$icpt !== undefined && this.$icpt[id]){
            this.$icpt[id].$intercept(value)
            return
        }
        // parent is a property for bindings (parent: someItem); writing it reparents the object
        if(id === 1){
            this.$setParent(value === undefined ? null : value)
            return
        }
        const type = this.constructor.$type
        let prop = type.props[id]
        // the group of another object (font: control.font): shown by this one, which is told of its changes (a group
        // keeps its $users: Font.js lays them out again) and follows it now
        if(prop.group && value instanceof prop.group && value.$owner !== this){
            let old = this.$v[id]
            if(old === value) return
            if(old && old.$users && old.$owner !== this) old.$users.delete(this)
            ;(value.$users || (value.$users = new Set())).add(this)
            this.$v[id] = value
            if(this.$updateImplicitSize) this.$updateImplicitSize()
            engine.emit(this, prop.signal, old, value)
            return
        }
        // a value of a grouped value type (sourceSize: Qt.size(48, 48)) is a write of each of its fields
        if(prop.group && value && typeof value === 'object' && !(value instanceof prop.group)){
            this[prop.name].$writeValue(value)
            return
        }
        if(prop.coerce){
            try {
                value = prop.coerce(value)
            } catch(error) {
                engine.writeError(this, id, error, this.constructor.name + '.' + prop.name)
                return
            }
        }
        let old = this.$v[id]
        if(old === value || (old !== old && value !== value)) return
        this.$v[id] = value
        if(prop.guarded){
            if(old instanceof QtObject) unguard(old, this, id)
            if(value instanceof QtObject) guard(value, this, id)
        }
        if(prop.effect){
            if(this.$effects) this.$effects.add(prop.effect)
            else prop.effect(this, value, old)
        }
        if(this.$subs || type.handlers[prop.signal]) return engine.emitArgs(this, prop.signal, null, old, value, allowTail)
    }

    $bind(id, fn, scope, self = this){
        return this.$bindProperty(id, fn, scope, self)
    }

    $bindProperty(id, fn, scope, self, field){
        this.$removeBindings(id, field)
        let binding = new engine.Binding(this, id, fn, scope, self)
        if(field !== undefined) binding.field = field
        binding.next = this.$bindings
        this.$bindings = binding
        engine.scheduleBinding(binding)
        return binding
    }

    // A whole-property assignment replaces every field binding. A field assignment
    // replaces its own binding or the binding of the whole value.
    $removeBindings(id, field, keepUpdating = false){
        let previous = null
        let binding = this.$bindings
        while(binding){
            const next = binding.next
            if(binding.prop === id && (field === undefined || binding.field === undefined || field === binding.field)
                && !(keepUpdating && engine.isUpdating(binding))){
                if(previous) previous.next = next
                else this.$bindings = next
                binding.next = null
                engine.disposeBinding(binding)
                if(binding.field === undefined) return
            } else previous = binding
            binding = next
        }
    }

    $findBinding(id){
        for(let binding = this.$bindings; binding; binding = binding.next){
            if(binding.prop === id) return binding
        }
        return null
    }

    $bindingSnapshot(id, field){
        const bindings = []
        for(let binding = this.$bindings; binding; binding = binding.next){
            if(binding.prop === id && (field === undefined || binding.field === undefined || field === binding.field)){
                bindings.push({ fn: binding.fn, scope: binding.scope, self: binding.self, field: binding.field })
            }
        }
        return bindings.length ? bindings.reverse() : null
    }

    $restoreBindings(id, bindings){
        for(const binding of bindings){
            if(binding.field === undefined) this.$bind(id, binding.fn, binding.scope, binding.self)
            else this.$bindProperty(id, binding.fn, binding.scope, binding.self, binding.field)
        }
    }

    $takeBinding(id, exact){
        let previous = null
        for(let binding = this.$bindings; binding; binding = binding.next){
            if(binding.prop === id && (!exact || binding === exact)){
                if(previous) previous.next = binding.next
                else this.$bindings = binding.next
                binding.next = null
                return binding
            }
            previous = binding
        }
        return null
    }

    // Handler of one of this object's signals, declared in QML (onXxx:)
    $on(signal, fn, scope){
        return engine.connectHandler(this, signal, fn, scope === undefined ? this.$scope : scope)
    }

    // QObjectWrapper::virtualGetOwnProperty: the properties, signals and methods of the object are its own
    hasOwnProperty(name){
        if(Object.prototype.hasOwnProperty.call(this, name)) return true
        if(typeof name !== 'string' || name[0] === '$' || name === 'constructor') return false
        for(let proto = Object.getPrototypeOf(this); proto && proto !== Object.prototype; proto = Object.getPrototypeOf(proto)){
            if(Object.prototype.hasOwnProperty.call(proto, name)) return true
        }
        return false
    }

    // attached Component object: obj.Component.destruction.connect(fn)
    get Component(){
        return this.$attachedComponent || (this.$attachedComponent = { completed: this.completed, destruction: this.destruction })
    }

    get children(){
        return this.$children ? this.$children.slice() : []
    }

    $setParent(parent, initial = false){
        let old = this.$parent
        if(old === parent) return
        if(this.$f & engine.LEFT_PARENT) this.$f &= ~engine.LEFT_PARENT
        else if(old && old.$children){
            // children leave from the last one when a parent destroys them, a Repeater clears or a view releases
            let children = old.$children
            let last = children.length - 1
            if(children[last] === this) children.length = last
            else if(children[last - 1] === this){
                // Repeater is the last sibling after its delegates.
                children[last - 1] = children[last]
                children.length = last
            } else {
                let index = children.indexOf(this)
                if(index >= 0) children.splice(index, 1)
            }
        }
        this.$parent = parent
        if(parent){
            let children = parent.$children
            // most objects have a few children: not the 16 slots push() would reserve
            if(!children) parent.$children = [this]
            else if(children.length < 8) parent.$children = [...children, this]
            else children.push(this)
        }
        let previousInitial = this.$initialParentChange
        this.$initialParentChange = initial
        try {
            this.$parentChanged(old, parent)
        } finally {
            this.$initialParentChange = previousInitial
        }
        // an object that is not an item (an Action in a Menu): a parent that takes such children
        if(parent && !this.$isItem && parent.$childObjectAdded) parent.$childObjectAdded(this)
        engine.emit(this, QtObject.SIGNAL_parentChanged, old, parent)
    }

    $parentChanged(old, parent){}

    $componentComplete(){
        this.$f |= engine.COMPLETED
    }

    $complete(){
        this.$f |= engine.COMPLETED
        engine.emit(this, QtObject.SIGNAL_completed)
    }

    // QObject::destroy(int delay): deleted after delay milliseconds, or after the current event
    destroy(delay){
        if(typeof delay === 'number' && delay > 0) setTimeout(() => engine.queueDelete(this), delay)
        else engine.queueDelete(this)
    }

    // A view lets go of a delegate (QQmlDelegateModelItem::destroyObject clears the delegate's context) or a Loader of
    // its item (QQuickLoaderPrivate::clear, recursively): those bindings and handlers stop at once, the object is
    // deleted later, so the other handlers of the signal that caused it still run (QQuickRepeater::clear releases
    // the items first and unparents them after that)
    $releaseLater(hide = false, recursive = false){
        if(this.$f & engine.DESTROYED) return
        // QQmlContextData::clearContext emits Component.onDestruction of the context first
        let own = this.$ownScope()
        if(own) emitContextDestruction(this, own)
        engine.clearScope(own, recursive)
        if(recursive){
            for(let key in this){
                if(key.startsWith('$s_')) engine.clearScope(this[key], true)
            }
        }
        if(hide && this.constructor.VISIBLE !== undefined) this.$write(this.constructor.VISIBLE, false)
        if(this.$parent) this.$setParent(null)
        engine.queueDelete(this)
    }

    // the context the object was created in as a component root: its body, or its document when built from a file
    $ownScope(){
        return this.$own || (this.constructor.$scopeKey ? this[this.constructor.$scopeKey] : null) || null
    }

    $destroyNow(){
        if(this.$f & engine.DESTROYED) return
        // qdeclarativeelement_destructor: the context the object owns emits Component.onDestruction while its bindings
        // still run, then QQmlData::markAsDeleted goes down the tree and stops them
        if(!(this.$f & engine.DELETING)){
            let own = this.$ownScope()
            if(own) invalidateContext(this, own)
            markAsDeleted(this)
        }
        // QQmlData::destroyed fires the guards before ~QObject deletes the children
        dropHolder(this)
        releaseGuards(this)
        if(this.$idScope) releaseId(this, this.$idScope)
        // the objects made as values of its properties go first, then the children
        let values = this.$valueObjects
        if(values){
            this.$valueObjects = null
            for(let i = values.length - 1; i >= 0; i--) if(values[i].$valueOwner === this) values[i].$destroyNow()
        }
        if(this.$children){
            for(let i = this.$children.length - 1; i >= 0; i--) this.$children[i].$destroyNow()
        }
        for(let binding = this.$bindings; binding; binding = binding.next) engine.disposeBinding(binding)
        this.$bindings = null
        // grouped properties (anchors, font, border) are not children: their bindings would stay subscribed and keep the object
        let groups = this.constructor.$type.groups
        for(let i = 0; i < groups.length; i++){
            let group = this.$v[groups[i]]
            if(group) group.$destroyNow()
        }
        engine.dropSubscribers(this)
        engine.dropConnections(this)
        if(this.$parent && !(this.$parent.$f & engine.DESTROYED)) this.$setParent(null)
        this.$f |= engine.DESTROYED
        let creator = this.$own && (this.$own.$p || this.$cctx)
        if(creator && creator.$made) creator.$made.delete(this)
        this.$disposeNative()
    }

    $disposeNative(){}
}

// QQmlVMEMetaObject guards the object a var (or object typed) property holds: its destruction sets the property to
// null and notifies, so the bindings on it see the change. target.$guards: holder, slot pairs, one per property that
// holds it ($write guards only a changed value); a guard goes when the property takes another value or the holder is destroyed.
// An object many others hold (the owner of the rows of a list) keeps them in a Map: holder -> its slot, or an array of them.
const MANY_GUARDS = 128

function guard(target, holder, slot){
    let guards = target.$guards
    if(!guards) target.$guards = [holder, slot]
    else if(Array.isArray(guards)){
        guards.push(holder, slot)
        if(guards.length < MANY_GUARDS) return
        let map = target.$guards = new Map()
        for(let i = 0; i < guards.length; i += 2) addGuard(map, guards[i], guards[i + 1])
    } else addGuard(guards, holder, slot)
}

function addGuard(map, holder, slot){
    let slots = map.get(holder)
    map.set(holder, slots === undefined ? slot : Array.isArray(slots) ? [...slots, slot] : [slots, slot])
}

function unguard(target, holder, slot){
    let guards = target.$guards
    if(!guards) return
    if(!Array.isArray(guards)){
        let slots = guards.get(holder)
        if(slots === slot) guards.delete(holder)
        else if(Array.isArray(slots)){
            let rest = slots.filter(other => other !== slot)
            guards.set(holder, rest.length === 1 ? rest[0] : rest)
        }
        return
    }
    for(let i = guards.length - 2; i >= 0; i -= 2){
        if(guards[i] !== holder || guards[i + 1] !== slot) continue
        let last = guards.length - 2
        guards[i] = guards[last]
        guards[i + 1] = guards[last + 1]
        guards.length = last
        return
    }
}

// QQmlData::markAsDeleted: the object, then its children from the last one; a context met on the way emits its
// destruction first (setQueuedForDeletion -> deepClearContextObject)
function markAsDeleted(object){
    let stack = [object]
    while(stack.length){
        let current = stack.pop()
        let own = current.$ownScope()
        if(own) invalidateContext(current, own)
        current.$f |= engine.DELETING
        let children = current.$children
        if(children) for(let i = 0; i < children.length; i++) stack.push(children[i])
        let values = current.$valueObjects
        if(values) for(let i = 0; i < values.length; i++) if(values[i].$valueOwner === current) stack.push(values[i])
    }
}

// QQmlContextData::emitDestruction, once per context: its objects in the reverse order of Component.onCompleted,
// then the contexts made in it from the newest; an object belongs to the nearest context owner up its tree
function emitContextDestruction(owner, scope){
    if(scope.$destructed) return
    scope.$destructed = true
    let owners = []
    emitOwnDestruction(owner, owners)
    if(scope.$made) for(let made of scope.$made) owners.push(made)
    if(owners.length > 1) owners.sort((a, b) => (b.$ownScope().$n || 0) - (a.$ownScope().$n || 0))
    for(let i = 0; i < owners.length; i++) emitContextDestruction(owners[i], owners[i].$ownScope())
}

// QQmlContextData::invalidate: the bindings of the context and of the contexts made in it stop, objects living elsewhere too
function invalidateContext(owner, scope){
    emitContextDestruction(owner, scope)
    engine.clearScope(scope, true)
}

function emitOwnDestruction(object, owners){
    // the objects made as values of its properties first, the last declared first (Qt: extra, then helper; the
    // properties are written from the last declared one)
    let values = object.$valueObjects
    if(values){
        for(let i = 0; i < values.length; i++){
            let value = values[i]
            if(value.$valueOwner !== object || (value.$f & engine.DESTROYED)) continue
            if(value.$ownScope()) owners.push(value)
            else emitOwnDestruction(value, owners)
        }
    }
    let children = object.$children
    if(children){
        for(let i = 0; i < children.length; i++){
            let child = children[i]
            if(child.$ownScope()) owners.push(child)
            else emitOwnDestruction(child, owners)
        }
    }
    engine.emit(object, QtObject.SIGNAL_destruction)
}

// QQmlContextData id guard: the id of a destroyed object reads null; the bindings of a context living on, and of the
// contexts below it, are evaluated again (those reading the id see the change, the others keep their values)
function releaseId(object, scope){
    for(let i = 1; i < scope.length; i++){
        if(scope[i] === object) scope[i] = null
    }
    let root = scope[0]
    if(!root || root.$f & (engine.DESTROYED | engine.DELETING)) return
    let bindings = []
    let stack = [root]
    while(stack.length){
        let current = stack.pop()
        for(let binding = current.$bindings; binding; binding = binding.next){
            for(let s = binding.scope, depth = 0; s && depth < 64; s = engine.parentScope(s), depth++){
                if(s === scope){
                    bindings.push(binding)
                    break
                }
            }
        }
        let children = current.$children
        if(children) for(let i = 0; i < children.length; i++) stack.push(children[i])
    }
    engine.beginUpdate()
    try {
        for(let binding of bindings) engine.runBinding(binding)
    } finally {
        engine.endUpdate()
    }
}

// a destroyed holder lets go of the objects its var properties hold
function dropHolder(holder){
    let ids = holder.constructor.$type.varIds
    for(let i = 0; i < ids.length; i++){
        let value = holder.$v[ids[i]]
        if(value instanceof QtObject) unguard(value, holder, ids[i])
    }
}

function releaseGuards(target){
    let guards = target.$guards
    if(!guards) return
    target.$guards = null
    if(!Array.isArray(guards)) guards = [...guards].flatMap(([holder, slots]) => [slots].flat().flatMap(slot => [holder, slot]))
    for(let i = 0; i < guards.length; i += 2){
        let holder = guards[i], slot = guards[i + 1]
        // QQmlVMEVariantQObjectPtr::objectDestroyedImpl: a holder that is being deleted is not told
        if(holder.$f & engine.DELETING || holder.$v[slot] !== target) continue
        holder.$v[slot] = null
        engine.emit(holder, holder.constructor.$type.props[slot].signal, target, null)
    }
}

defineType(QtObject, {
    props: {
        objectName: 'string',
        parent: {
            kind: 'var',
            get(){
                if(this.$pending) engine.flushPending(this, 1)
                engine.track(this, QtObject.SIGNAL_parentChanged)
                return this.$parent
            },
            set(parent){ this.$assign(1, parent) },
        },
    },
    signals: ['completed', 'destruction'],
})

// Grouped properties (anchors, font, border): owned by an object, created on first access.
class GroupObject extends QtObject {
    constructor(owner){
        super(null)
        this.$owner = owner
    }

    // a whole value written to the group (sourceSize: Qt.size(48, 24)): each field, then the effect of the changed ones
    // once, as one write of a value type property emits one change of it
    $writeValue(value){
        let effects = this.$effects = new Set()
        try {
            for(let key in value) this[key] = value[key]
        } finally {
            this.$effects = null
        }
        for(let effect of effects) effect(this)
    }
}

defineType(GroupObject)

module.exports = { QtObject, GroupObject, QtBinding, writeBypassingInterceptor }
