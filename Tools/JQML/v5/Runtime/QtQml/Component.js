const engine = require('../Core/engine')
const { QtObject } = require('../Core/QtObject')
const { defineType } = require('../Core/type')

function setInitialProperties(obj, properties){
    if(!obj || !properties) return
    for(let key in properties){
        let path = key.split('.')
        let target = obj
        for(let i = 0; i < path.length - 1 && target; i++) target = target[path[i]]
        let name = path[path.length - 1]
        let type = target && target.constructor && target.constructor.$type
        let aliases = target && target.constructor && target.constructor.$aliases
        let listAliases = target && target.constructor && target.constructor.$listAliases
        let prototype = target && Object.getPrototypeOf(target)
        let setter = false
        while(prototype && !setter){
            setter = !!Object.getOwnPropertyDescriptor(prototype, name)?.set
            prototype = Object.getPrototypeOf(prototype)
        }
        if(target && (type ? setter || type.propByName.has(name) || aliases && aliases[name] || listAliases && listAliases[name] : name in target)) target[name] = properties[key]
        else console.warn('Cannot assign to non-existent property "' + key + '"')
    }
}

// ---- Component: a creation function bound to the scope it was declared in ----------

// Synchronous createObject completes an invalid instance before discarding it.
// Loaders, incubation and delegate creation reject it before completion.
// Delegates also receive initial values from their model context.
function validateRequired(obj, properties, context, completeInvalid){
    if(!obj || context && context.$attachRequired && !context.$suppliesRequired) return obj
    const required = obj.constructor.$qmlRequired
    if(!required || !required.length) return obj
    const supplied = new Set([...(obj.$provided || []), ...Object.keys(properties || {})])
    for(let key of supplied){
        const alias = require('./AliasValue').resolveAliasTarget(obj, key)
        if(alias && alias[0] === obj && alias[2] === undefined) supplied.add(obj.constructor.$type.props[alias[1]].name)
    }
    for(let name of required){
        if(supplied.has(name) || context?.$suppliesRequired?.(name)) continue
        console.warn('Required property ' + name + ' was not initialized')
        if(!completeInvalid) obj.$destroyNow()
        return null
    }
    return obj
}

// Share a frame budget between independent jobs and slices of large trees.
const pending = new Set()
let scheduled = false

function incubate(build){
    pending.add(build)
    if(scheduled) return
    scheduled = true
    engine.postFunction(runPending)
}

// an asynchronous creation is under way
function isIncubating(){
    return scheduled
}

function runPending(){
    const start = Date.now()
    try {
        for(let build of pending){
            pending.delete(build)
            if(build() || Date.now() - start >= 5) break
        }
    } finally {
        scheduled = pending.size > 0
        if(scheduled){
            if(typeof requestAnimationFrame === 'function') requestAnimationFrame(() => engine.postFunction(runPending))
            else setTimeout(() => engine.postFunction(runPending), 0)
        }
    }
}

function buildClass(Class, parent, steps){
    return steps && Object.hasOwn(Class, '$incubate') ? Class.$incubate(parent) : new Class(parent)
}

function initialize(obj, made, properties, context, completeInvalid){
    if(made && obj && !obj.$cctx) obj.$cctx = made
    const creator = obj && obj.$own && (obj.$own.$p || made)
    if(creator) (creator.$made || (creator.$made = new Set())).add(obj)
    if(obj && context?.$attachRequired) context.$attachRequired(obj)
    setInitialProperties(obj, properties)
    obj = validateRequired(obj, properties, context, completeInvalid)
    if(obj) engine.creatingRoot(obj)
    return obj
}

// Builders yield allocated objects before assigning their parents. Retain the
// partial tree only for cancellation. Do not expose it through object or run
// completion callbacks until all ids and initial properties are available.
function startIncubation(component, parent, properties, mode){
    let status = Component.Loading, object = null, iterator, suspended, busy = false
    const partial = []
    const made = component.$cctx
    const cancelled = () => component.$f & engine.DESTROYED || parent && parent.$f & engine.DESTROYED
    function discard(){
        pending.delete(step)
        iterator?.return()
        for(let child of partial) if(!(child.$f & engine.DESTROYED)) child.$destroyNow()
        partial.length = 0
        suspended = iterator = null
        status = Component.Error
    }
    function step(force = false){
        if(busy || status !== Component.Loading) return
        busy = true
        pending.delete(step)
        const previous = engine.beginCreate(suspended)
        let more = false
        try {
            if(cancelled() || !component.$build){
                discard()
            } else {
                const advance = () => {
                    let result
                    if(!iterator){
                        result = component.$build(parent, null, true)
                        if(typeof result?.[Symbol.iterator] !== 'function' || typeof result.next !== 'function') return result
                        iterator = result
                    }
                    const start = Date.now()
                    do {
                        const next = iterator.next()
                        if(next.done) return next.value
                        partial.push(next.value)
                    } while(force || partial.length % 64 && Date.now() - start < 5)
                    more = true
                }
                const built = made ? engine.buildIn(made, advance) : advance()
                if(!more) object = initialize(built, made, properties, null)
            }
        } catch(error){
            discard()
            console.warn('Component: ' + error.message)
        } finally {
            if(more){
                suspended = engine.suspendCreate(previous)
                incubate(step)
            } else {
                engine.endCreate(previous)
                partial.length = 0
                iterator = suspended = null
                status = object ? Component.Ready : Component.Error
                if(typeof incubator.onStatusChanged === 'function') incubator.onStatusChanged(status)
            }
            busy = false
        }
        return more
    }
    const incubator = {
        get status(){ return status },
        get object(){ return object },
        onStatusChanged: null,
        forceCompletion(){ step(true) },
        $cancel(){ if(status === Component.Loading && !busy) discard() },
    }
    if(mode === 1) step(true)
    else if(component.$fileLoad) engine.postFunction(() => { if(status === Component.Loading) incubate(step) })
    else incubate(step)
    return incubator
}

class Component extends QtObject {
    constructor(parent = null, build = null){
        super(parent)
        this.$build = build
    }

    errorString(){ return this.$errorString || '' }

    incubateObject(parent = null, properties = null, mode = 0){
        return startIncubation(this, parent, properties, mode)
    }

    createObject(parent = null, properties = null, context = null, completeInvalid = !context){
        if(!this.$build) return null
        let obj = null
        let previous = engine.beginCreate()
        try {
            // a component of Qt.createComponent builds in the context it was made in
            let made = this.$cctx || null
            obj = made ? engine.buildIn(made, () => this.$build(parent, context)) : this.$build(parent, context)
            if(initialize(obj, made, properties, context, completeInvalid)) return obj
        } finally {
            engine.endCreate(previous)
        }
        if(obj && completeInvalid) obj.$destroyNow()
        return null
    }
}

defineType(Component, {
    props: {
        status: { kind: 'int', initial: 1, readonly: true },
        progress: { kind: 'real', initial: 1, readonly: true },
        url: { kind: 'string', readonly: true },
    },
})
Object.assign(Component, { Null: 0, Ready: 1, Loading: 2, Error: 3, PreferSynchronous: 0, Asynchronous: 1 })

module.exports = { Component, setInitialProperties, validateRequired, buildClass, startIncubation, isIncubating }
