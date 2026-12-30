const engine = require('../Core/engine')
const { defineType } = require('../Core/type')
const { ListModel } = require('../QtQml/Models/ListModel')
const { createDelegate, releaseDelegate, ModelContext, modelRows, modelChanged, moveEntries } = require('../QtQml/Models/ModelContext')
const { Item } = require('./Item')

// ---- Repeater: delegates go to the parent right after the Repeater --------------------------

class Repeater extends Item {
    constructor(parent = null){
        super(parent)
        this.$items = []
        this.$contexts = []
        this.$model = null
        if(this.$dom) this.$dom.style.display = 'none'
        // delegates are created when the component is complete, like QQuickRepeater::componentComplete
        engine.scheduleComponentComplete(this)
    }

    itemAt(index){ return this.$items[index] || null }

    $viewDelegate(){
        return this.$v[Repeater.DELEGATE] || (this.$model && this.$model.$isDelegateModel && this.$model.delegate)
    }

    $sync(){
        let model = this.$v[Repeater.MODEL]
        if(model !== this.$model){
            if(this.$model && this.$model.$removeView) this.$model.$removeView(this)
            this.$model = model
            if(model && model.$addView) model.$addView(this)
        }
        this.$rebuild()
    }

    $clear(){
        for(let i = this.$items.length - 1; i >= 0; i--){
            let item = this.$items[i]
            engine.emitArgs(this, Repeater.SIGNAL_itemRemoved, [i, item])
            // an item of an ObjectModel stays the model's (QQmlObjectModel::release)
            if(!this.$objectItems) releaseDelegate(item)
        }
        this.$items = []
        this.$contexts = []
    }

    $rebuild(){
        this.$clear()
        let delegate = this.$viewDelegate()
        let parent = this.$parent
        this.$objectItems = !!(this.$model && this.$model.$isObjectModel)
        if((!delegate && !this.$objectItems) || !parent || this.$f & engine.DESTROYED){
            this.$write(Repeater.COUNT, 0)
            return
        }
        let rows = modelRows(this.$model)
        for(let i = 0; i < rows.count; i++) this.$create(i, rows)
        this.$write(Repeater.COUNT, this.$items.length)
        for(let i = 0; i < this.$items.length; i++) engine.emitArgs(this, Repeater.SIGNAL_itemAdded, [i, this.$items[i]])
    }

    $create(index, rows){
        let delegate = this.$viewDelegate()
        let ctx = new ModelContext(rows.row(index), index, rows.data(index))
        ctx.$view = this
        // an ObjectModel: its item itself, put in the parent of the Repeater
        let item = rows.object ? rows.object(index) : createDelegate(delegate, this.$parent, ctx)
        if(item && rows.object && item.$parent !== this.$parent) item.$setParent(this.$parent)
        if(!item) return null
        this.$placeAfter(item, index, this.$items[index])
        this.$items.splice(index, 0, item)
        this.$contexts.splice(index, 0, item.$delegateContext || ctx)
        return item
    }

    // Children order (and DOM order) of the parent: delegate 0, delegate 1, ..., Repeater (QQuickRepeater::initItem: an
    // item is stacked after the one before it, else before the next one, else before the Repeater)
    $placeAfter(item, index, next = this.$items[index + 1]){
        // a delegate another item took (a Container makes it one of its items): not among the Repeater's siblings
        if(item.$parent !== this.$parent) return
        let siblings = this.$parent.$children
        let prev = index > 0 ? this.$items[index - 1] : null
        let last = siblings.length - 1, at
        // a delegate made at the end, after the one before it: the Repeater goes after it (children and DOM)
        if(siblings[last] === item && siblings[last - 1] === this && (!prev || siblings[last - 2] === prev) && !next){
            siblings[last - 1] = item
            siblings[last] = this
            at = last - 1
        } else {
            let from = siblings.indexOf(item)
            if(from >= 0) siblings.splice(from, 1)
            let to = prev && siblings.includes(prev) ? siblings.indexOf(prev) + 1 : siblings.indexOf(next && siblings.includes(next) ? next : this)
            siblings.splice(to, 0, item)
            at = to
        }
        if(item.$dom && this.$parent.$dom){
            let nextDom = null
            for(let i = at + 1; i < siblings.length && !nextDom; i++) nextDom = siblings[i].$dom || null
            const node = item.$dom, parent = this.$parent.$dom
            if(node.parentNode === parent && node.nextSibling === nextDom) return
            // A delegate can focus an input in Component.onCompleted. Removing and
            // reinserting its subtree would blur that input without changing QML focus.
            if(node.parentNode === parent && parent.moveBefore){
                parent.moveBefore(node, nextDom)
            } else {
                const doc = node.ownerDocument
                const active = doc && doc.activeElement
                const field = active && active.$item
                const restore = field && field.$input === active && node.contains(active)
                parent.insertBefore(node, nextDom)
                if(restore && field.activeFocus && doc.activeElement === doc.body) active.focus({ preventScroll: true })
            }
        }
    }

    $modelChanged(kind, index, count, roles = null, to = -1){
        if(!this.$viewDelegate() && !this.$objectItems) return
        let rows = modelRows(this.$model)
        // QQuickRepeater::modelUpdated: the items of moved rows are the same, in their new place among the parent's
        // children; no itemRemoved, no itemAdded
        if(kind === 'move'){
            moveEntries([this.$items, this.$contexts], index, to, count)
            this.$reindex()
            if(this.$parent) for(let i = 0; i < this.$items.length; i++) this.$placeAfter(this.$items[i], i)
        } else if(kind === 'insert'){
            for(let i = 0; i < count; i++) this.$create(index + i, rows)
            this.$reindex()
            this.$write(Repeater.COUNT, this.$items.length)
            for(let i = 0; i < count; i++) engine.emitArgs(this, Repeater.SIGNAL_itemAdded, [index + i, this.$items[index + i]])
        } else if(kind === 'remove'){
            let removed = this.$items.splice(index, count)
            this.$contexts.splice(index, count)
            this.$reindex()
            this.$write(Repeater.COUNT, this.$items.length)
            for(let i = 0; i < removed.length; i++){
                engine.emitArgs(this, Repeater.SIGNAL_itemRemoved, [index + i, removed[i]])
                if(!this.$objectItems) releaseDelegate(removed[i])
            }
        } else if(kind === 'change'){
            for(let i = index; i < index + count; i++){
                let ctx = this.$contexts[i]
                if(!ctx) continue
                ctx.$row = rows.row(i)
                ctx.$write(ModelContext.MODELDATA, rows.data(i))
                ctx.$rowChanged(roles)
            }
        } else {
            this.$rebuild()
        }
    }

    $reindex(){
        for(let i = 0; i < this.$contexts.length; i++) this.$contexts[i].$write(ModelContext.INDEX, i)
    }

    $parentChanged(old, parent){
        super.$parentChanged(old, parent)
        // also called from the Item constructor, before the fields of this class exist
        if(this.$f & engine.COMPLETED || (this.$items && this.$items.length)) engine.queueCall(() => this.$sync())
    }

    $componentComplete(){
        super.$componentComplete()
        this.$sync()
    }

    $disposeNative(){
        if(this.$model && this.$model.$removeView) this.$model.$removeView(this)
        super.$disposeNative()
    }
}

const resync = (repeater) => { if(repeater.$f & engine.COMPLETED) repeater.$sync() }
const modelSet = (repeater, value, old) => { if(modelChanged(repeater, value, old)) resync(repeater) }

defineType(Repeater, {
    props: {
        model: { kind: 'var', effect: modelSet },
        delegate: { kind: 'component', effect: resync },
        count: { kind: 'int', readonly: true },
    },
    signals: ['itemAdded(index,item)', 'itemRemoved(index,item)'],
})
Repeater.$defaultProperty = 'delegate'

module.exports = { Repeater }
