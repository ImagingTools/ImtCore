const engine = require('../../Core/engine')
const { QtObject } = require('../../Core/QtObject')
const { defineType } = require('../../Core/type')
const { ListModel, RoleCell } = require('./ListModel')

// ---- delegate context: index, modelData and the roles of one row ------------------------

class ModelContext extends QtObject {
    constructor(row, index, modelData){
        super(null)
        this.$row = row
        this.$view = null
        this.$cells = null
        this.$v[ModelContext.INDEX] = index
        this.$v[ModelContext.MODELDATA] = modelData
    }

    // unqualified role name in a delegate: `text: name`. Every role notifies on its own, like the role
    // properties of QQmlDMAbstractItemModelData do on dataChanged(roles)
    $role(name){
        if(!this.$cells) this.$cells = new Map()
        let cell = this.$cells.get(name)
        if(!cell) this.$cells.set(name, cell = new RoleCell())
        engine.track(cell, RoleCell.SIGNAL_changed)
        return this.$row ? this.$row[name] : undefined
    }

    // QQmlDelegateModel with required properties: the required properties of the delegate get the row (the roles by
    // their name, index, modelData, model) when it is made, and again when the row, its data or its index change
    $suppliesRequired(name){
        if(name === 'index' || name === 'modelData' || name === 'model') return true
        if(this.$row && typeof this.$row === 'object' && Object.hasOwn(this.$row, name)) return true
        return this.$view?.$model?.$roles?.has(name) || false
    }

    $attachRequired(item){
        let names = item && item.constructor && item.constructor.$qmlRequired
        if(!names || !names.length) return
        this.$requiredItem = item
        this.$requiredNames = names
        this.$applyRequired(null)
    }

    $applyRequired(roles){
        let item = this.$requiredItem
        if(!item || item.$f & engine.DESTROYED) return
        for(let name of this.$requiredNames){
            let value
            if(name === 'index') value = this.$v[ModelContext.INDEX]
            else if(name === 'modelData') value = this.$v[ModelContext.MODELDATA]
            else if(name === 'model') value = this.model
            else if(this.$row && typeof this.$row === 'object' && name in this.$row){
                if(roles && !roles.includes(name)) continue
                value = this.$row[name]
            } else continue
            if(item[name] !== value) item[name] = value
        }
    }

    $write(id, value){
        let old = this.$v[id]
        super.$write(id, value)
        if((id === ModelContext.INDEX || id === ModelContext.MODELDATA) && old !== this.$v[id]) this.$applyRequired(null)
    }

    $rowChanged(roles){
        this.$applyRequired(roles)
        engine.emitArgs(this, ModelContext.SIGNAL_rowChanged, [])
        if(!this.$cells) return
        if(!roles){
            for(let cell of Array.from(this.$cells.values())) engine.emitArgs(cell, RoleCell.SIGNAL_changed, [])
            return
        }
        for(let role of roles){
            let cell = this.$cells.get(role)
            if(cell) engine.emitArgs(cell, RoleCell.SIGNAL_changed, [])
        }
    }

    // `model.name`, `model.index`
    get model(){
        if(!this.$model){
            let ctx = this
            this.$model = new Proxy({}, {
                get(target, key){
                    if(key === 'index') return ctx.index
                    if(key === 'modelData') return ctx.modelData
                    // the model object of a list accessor (an array, a number) gives its modelData for "" (QQmlDMListAccessorData)
                    if(key === '' && !ctx.$row) return ctx.modelData
                    return ctx.$role(key)
                },
                set(target, key, value){
                    if(ctx.$view && ctx.$view.$model instanceof ListModel) ListModel.prototype.setProperty.call(ctx.$view.$model, ctx.$v[ModelContext.INDEX], key, value)
                    else if(ctx.$row) ctx.$row[key] = value
                    return true
                },
                has(target, key){
                    if(key === 'index' || key === 'modelData') return true
                    if(key === '' && !ctx.$row) return true
                    return !!ctx.$row && key in Object(ctx.$row)
                },
            })
        }
        return this.$model
    }
}

defineType(ModelContext, {
    props: { index: 'int', modelData: 'var' },
    signals: ['rowChanged'],
})

function modelRows(model){
    // an ObjectModel (QQmlObjectModel): its items, which the views show themselves
    if(model && model.$isObjectModel) return { count: model.$items.length, row: () => null, data: (i) => model.$items[i], object: (i) => model.$items[i] }
    if(model instanceof ListModel) return { count: model.$rows.length, row: (i) => model.$rows[i], data: (i) => model.$rows[i] }
    // SortFilterProxyModel: the rows of its source it shows
    if(model && model.$isProxyModel) return model.$rowsView()
    if(typeof model === 'number') return { count: Math.max(0, Math.floor(model)), row: () => null, data: (i) => i }
    if(Array.isArray(model)) return { count: model.length, row: (i) => (model[i] && typeof model[i] === 'object' ? model[i] : null), data: (i) => model[i] }
    if(model && typeof model.length === 'number') return { count: model.length, row: (i) => model[i], data: (i) => model[i] }
    return { count: 0, row: () => null, data: () => undefined }
}

// QQuickItemView::setModel, QQuickRepeater::setModel: a new value equal to the model is no change (QVariant compares
// JS values by content), the delegates stay. seen: the pairs met before, an object of a -> the one of b or a Set of
// them. A pair met again is the same as far as it was compared (a difference ends the comparison), so values that hold
// themselves or share their objects are walked once.
function sameModel(a, b, seen = new Map()){
    if(a === b) return true
    if(!a || !b || typeof a !== 'object' || typeof b !== 'object') return false
    let met = seen.get(a)
    if(met === undefined) seen.set(a, b)
    else if(met instanceof Set){
        if(met.has(b)) return true
        met.add(b)
    } else {
        if(met === b) return true
        seen.set(a, new Set([met, b]))
    }
    if(Array.isArray(a)){
        if(!Array.isArray(b) || a.length !== b.length) return false
        return a.every((item, i) => sameModel(item, b[i], seen))
    }
    let proto = Object.getPrototypeOf(a)
    if((proto !== Object.prototype && proto !== null) || proto !== Object.getPrototypeOf(b)) return false
    let keys = Object.keys(a)
    return keys.length === Object.keys(b).length && keys.every(key => key in b && sameModel(a[key], b[key], seen))
}

// QQuickItemView::setModel, QQuickRepeater::setModel: the model a JS value is set as is a QVariant copy of it, so a
// new value is compared with the content the model had when it was set, not with what its objects hold since. A page
// that writes into the objects of its model and sets them again in a new array gets its delegates made again.
// copies: an object -> its copy. An object is copied once, the copy holds itself where the value does.
const modelCopies = new WeakMap()
function copyModel(value, depth, copies = new Map()){
    if(!value || typeof value !== 'object' || depth > 64) return value
    let copy = copies.get(value)
    if(copy) return copy
    if(Array.isArray(value)){
        copies.set(value, copy = new Array(value.length))
        for(let i = 0; i < value.length; i++) copy[i] = copyModel(value[i], depth + 1, copies)
        return copy
    }
    let proto = Object.getPrototypeOf(value)
    if(proto !== Object.prototype && proto !== null) return value
    copies.set(value, copy = Object.create(proto))
    for(let key of Object.keys(value)) copy[key] = copyModel(value[key], depth + 1, copies)
    return copy
}
// whether value set as the model of owner (old before) is another model; keeps the copy to compare the next one with
function modelChanged(owner, value, old){
    if(sameModel(value, modelCopies.has(owner) ? modelCopies.get(owner) : old)) return false
    if(value && typeof value === 'object' && (Array.isArray(value) || Object.getPrototypeOf(value) === Object.prototype)) modelCopies.set(owner, copyModel(value, 0))
    else modelCopies.delete(owner)
    return true
}

// QQmlChangeSet move (rowsMoved): count entries of each array from from go to to (where they start afterwards)
function moveEntries(arrays, from, to, count){
    for(let array of arrays){
        let moved = array.splice(from, count)
        let tail = array.splice(to)
        for(let i = 0; i < moved.length; i++) array.push(moved[i])
        for(let i = 0; i < tail.length; i++) array.push(tail[i])
    }
}

// the index a row has after a move
function movedIndex(i, from, to, count){
    if(i >= from && i < from + count) return to + (i - from)
    let j = i < from ? i : i - count
    return j >= to ? j + count : j
}

function createDelegate(delegate, parent, ctx){
    const model = ctx.$view?.$model
    if(model?.$obtain && delegate === model.delegate) return model.$obtain(parent, ctx)
    return delegate.createObject(parent, null, ctx)
}

function releaseDelegate(item){
    if(item.$releaseDelegate) item.$releaseDelegate()
    else item.$releaseLater()
}

module.exports = { createDelegate, releaseDelegate, sameModel, modelChanged, ModelContext, modelRows, moveEntries, movedIndex }
