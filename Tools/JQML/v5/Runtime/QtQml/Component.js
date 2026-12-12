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

class Component extends QtObject {
    constructor(parent = null, build = null){
        super(parent)
        this.$build = build
    }

    errorString(){ return this.$errorString || '' }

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
            engine.creatingRoot(obj)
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

module.exports = { Component, setInitialProperties }
