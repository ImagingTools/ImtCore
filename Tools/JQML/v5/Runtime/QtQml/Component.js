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

// Reject incomplete dynamic objects before bindings and completion handlers run.
// Delegates also receive initial values from their model context.
function validateRequired(obj, properties, context){
    if(!obj || context && context.$attachRequired) return obj
    for(let name of obj.constructor.$qmlRequired || []){
        if(properties && Object.prototype.hasOwnProperty.call(properties, name)) continue
        if(obj.$provided && obj.$provided.includes(name)) continue
        console.warn('Required property ' + name + ' was not initialized')
        obj.$destroyNow()
        return null
    }
    return obj
}

class Component extends QtObject {
    constructor(parent = null, build = null){
        super(parent)
        this.$build = build
    }

    errorString(){ return this.$errorString || '' }

    incubateObject(parent = null, properties = null, mode = 0){
        let status = Component.Loading, object = null
        const finish = () => {
            if(status !== Component.Loading) return
            try {
                if(!(this.$f & engine.DESTROYED) && !(parent && parent.$f & engine.DESTROYED)){
                    object = this.createObject(parent, properties)
                }
            } finally {
                status = object ? Component.Ready : Component.Error
                if(typeof incubator.onStatusChanged === 'function') incubator.onStatusChanged(status)
            }
        }
        const incubator = {
            get status(){ return status },
            get object(){ return object },
            onStatusChanged: null,
            forceCompletion: finish,
        }
        if(mode === 1) finish()
        else engine.postFunction(finish)
        return incubator
    }

    createObject(parent = null, properties = null, context = null){
        if(!this.$build) return null
        let obj = null
        let previous = engine.beginCreate()
        try {
            // a component of Qt.createComponent builds in the context it was made in
            let made = this.$cctx || null
            obj = made ? engine.buildIn(made, () => this.$build(parent, context)) : this.$build(parent, context)
            if(made && obj && !obj.$cctx) obj.$cctx = made
            // its context is a child of the component's one wherever the object goes: it ends with that context
            let creator = obj && obj.$own && (obj.$own.$p || made)
            if(creator) (creator.$made || (creator.$made = new Set())).add(obj)
            // a delegate made for a row of a model: its required properties take the row (QQmlDelegateModel)
            if(obj && context && context.$attachRequired) context.$attachRequired(obj)
            setInitialProperties(obj, properties)
            obj = validateRequired(obj, properties, context)
            if(obj) engine.creatingRoot(obj)
        } finally {
            engine.endCreate(previous)
        }
        return obj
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

module.exports = { Component, setInitialProperties, validateRequired }
