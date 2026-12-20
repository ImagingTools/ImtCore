const engine = require('../../Core/engine')
const { AbstractItemModel, QPersistentModelIndex, INVALID, sameIndex } = require('./ItemModel')
const { QtObject, GroupObject } = require('../../Core/QtObject')
const { defineType } = require('../../Core/type')
const { modelRows, ModelContext, movedIndex } = require('./ModelContext')

const ENUMS = { Qt5ReadWrite: 0, ReadOnly: 1, ReadWrite: 2 }

// Named Package parts are exposed as row accessors.
class Package extends QtObject {}
defineType(Package)
class PackageAttached extends GroupObject {}
defineType(PackageAttached, { props: { name: 'string' } })

function partsOf(owner){
    const parts = Object.create(null)
    return new Proxy(parts, {
        get(target, name){
            if(typeof name !== 'string' || name.startsWith('$') || name === 'then') return undefined
            if(!target[name]){
                target[name] = {
                    $isDelegateModel: true,
                    $isProxyModel: true,
                    $addView: view => owner.$addView(view),
                    $removeView: view => owner.$removeView(view),
                    $rowsView: () => owner.$rowsView(),
                    delegate: { createObject: (parent, properties, ctx) => owner.$obtain(parent, ctx, name) },
                }
            }
            return target[name]
        },
    })
}

class DelegateModelGroup extends QtObject {
    get(index){
        if(!this.$model || index < 0 || index >= this.count) return undefined
        const owner = this.$model
        const row = owner.$indices(this.name)[index]
        return {
            model: owner.$rows.data(row),
            get groups(){ return owner.$names(row) },
            set groups(value){ owner.$set([row], value, 'set') },
            get inItems(){ return owner.$includes('items', row) },
            set inItems(value){ owner.$set([row], 'items', value ? 'add' : 'remove') },
            get inPersistedItems(){ return owner.$includes('persistedItems', row) },
            set inPersistedItems(value){ owner.$set([row], 'persistedItems', value ? 'add' : 'remove') },
        }
    }

    $change(index, count, groups, op){
        if(groups === undefined){ groups = count; count = 1 }
        if(!this.$model || index < 0 || count < 1 || index + count > this.count) return
        this.$model.$set(this.$model.$indices(this.name).slice(index, index + count), groups, op)
    }

    addGroups(index, count, groups){ this.$change(index, count, groups, 'add') }
    removeGroups(index, count, groups){ this.$change(index, count, groups, 'remove') }
    setGroups(index, count, groups){ this.$change(index, count, groups, 'set') }
    remove(index, count = 1){ this.removeGroups(index, count, this.name) }
}
defineType(DelegateModelGroup, {
    props: { name: 'string', includeByDefault: 'bool', count: { kind: 'int', readonly: true } },
})

// With no custom memberships, views use the source's row accessor directly. Only
// allocate a row map when the application actually filters a group.
class DelegateModel extends QtObject {
    constructor(parent = null){
        super(parent)
        this.$isProxyModel = true
        this.$links = []
        this.$views = new Set()
        this.$records = new Map()
        this.$rows = modelRows(null)
        this.$exceptions = new Map()
        this.$groups = new Map()
        for(let name of ['items', 'persistedItems']){
            let group = new DelegateModelGroup(this)
            group.name = name
            group.includeByDefault = name === 'items'
            this.$v[DelegateModel[name.toUpperCase()]] = group
        }
        this.$configure()
    }

    // One package per source row. Its parts share the delegate scope and
    // context even if the two views create or release them in different orders.
    $obtain(parent, ctx, name = null){
        const index = ctx.index
        const row = this.$map ? this.$map[index] : index
        let record = this.$records.get(row)
        if(record?.root.$f & engine.DESTROYED){
            this.$records.delete(row)
            record = null
        }
        if(record && record.active.has(name)){
            // An Item can have only one visual parent. Keep a second view
            // of the very same part independent from the primary instance.
            record = null
        }
        if(!record){
            const root = this.delegate?.createObject(name === null ? parent : null, null, ctx)
            if(!root) return null
            record = { root, row, ctx, active: new Map() }
            if(!this.$records.has(row)) this.$records.set(row, record)
        } else {
            const context = record.ctx
            context.$view = ctx.$view
            context.$row = ctx.$row
            context.$write(ModelContext.INDEX, index)
            context.$write(ModelContext.MODELDATA, ctx.modelData)
            context.$rowChanged(null)
        }
        const item = name === null ? record.root : record.root.$children?.find(child => child.Package?.name === name)
        if(!item){
            this.$collect(record)
            return null
        }
        record.active.set(name, { item, view: ctx.$view })
        item.$delegateContext = record.ctx
        item.$releaseDelegate = () => {
            item.$releaseDelegate = null
            item.$delegateContext = null
            record.active.delete(name)
            if(!(item.$f & engine.DESTROYED)) item.$setParent(name === null ? null : record.root)
            record.ctx.$view = record.active.values().next().value?.view || null
            this.$collect(record)
        }
        item.$culled = false
        if(item.$parent !== parent) item.$setParent(parent)
        return item
    }

    $collect(record){
        if(record.active.size) return
        if(this.$records.get(record.row) === record){
            if(!(record.root.$f & engine.DESTROYED) && this.$includes('persistedItems', record.row)) return
            this.$records.delete(record.row)
        }
        if(!(record.root.$f & engine.DESTROYED)) record.root.$releaseLater()
    }

    $remapRecords(kind, index, count, to){
        if(!this.$records.size || kind === 'change') return
        const previous = this.$records
        this.$records = new Map()
        for(let [row, record] of previous){
            if(kind === 'reset' || kind === 'remove' && row >= index && row < index + count){
                this.$collect(record)
                continue
            }
            if(kind === 'insert' && row >= index) row += count
            if(kind === 'remove' && row >= index + count) row -= count
            if(kind === 'move') row = movedIndex(row, index, to, count)
            record.row = row
            this.$records.set(row, record)
        }
    }

    $configure(){
        for(let group of this.$groups.values()) group.$model = null
        this.$groups.clear()
        for(let group of [this.items, this.persistedItems].concat(this.groups || [])){
            if(!(group instanceof DelegateModelGroup) || !group.name || this.$groups.has(group.name)) continue
            group.$model = this
            this.$groups.set(group.name, group)
        }
        this.$refresh()
    }

    $sourceChanged(source){
        if(this.$source?.$removeView) this.$source.$removeView(this)
        for(let link of this.$links) engine.unsubscribe(link)
        this.$links = []
        this.$source = source
        if(source instanceof AbstractItemModel){
            const listen = (signal, callback) => {
                this.$links.push(engine.connect(source, AbstractItemModel['SIGNAL_' + signal], callback))
            }
            const refreshRoot = () => {
                if(this.$root && !sameIndex(this.$root.index, this.rootIndex)){
                    this.rootIndex = this.$root.index
                    return true
                }
                return false
            }
            for(let [signal, kind] of [['rowsInserted', 'insert'], ['rowsRemoved', 'remove']]){
                listen(signal, (parent, first, last) => {
                    if(refreshRoot()) return
                    if(sameIndex(parent, this.rootIndex)) this.$modelChanged(kind, first, last - first + 1)
                    else if(parent.valid && sameIndex(parent.parent, this.rootIndex)) this.$modelChanged('change', parent.row, 1, ['hasModelChildren'])
                })
            }
            listen('rowsMoved', (from, first, last, to, dest) => {
                if(refreshRoot()) return
                const count = last - first + 1
                const out = sameIndex(from, this.rootIndex), into = sameIndex(to, this.rootIndex)
                if(out && into) this.$modelChanged('move', first, count, null, dest > last ? dest - count : dest)
                else if(out) this.$modelChanged('remove', first, count)
                else if(into) this.$modelChanged('insert', dest, count)
            })
            listen('dataChanged', (a, b) => {
                if(sameIndex(a.parent, this.rootIndex)) this.$modelChanged('change', a.row, b.row - a.row + 1)
            })
            for(let name of ['modelReset', 'layoutChanged', 'columnsInserted', 'columnsRemoved', 'columnsMoved']){
                listen(name, () => { if(!refreshRoot()) this.$modelChanged('reset') })
            }
        } else if(source?.$addView) source.$addView(this)
        if(this.rootIndex?.valid && this.rootIndex.model !== source) this.rootIndex = INVALID
        else this.$rootChanged()
    }

    $rootChanged(){
        this.$root?.release()
        this.$root = this.rootIndex?.valid && this.rootIndex.model === this.$source
            ? new QPersistentModelIndex(this.rootIndex) : null
        this.$modelChanged('reset')
    }

    $sourceRows(){
        const model = this.$source
        if(!(model instanceof AbstractItemModel)) return modelRows(model)
        const root = this.$root?.index || INVALID
        const names = model.roleNames()
        const row = i => {
            const index = model.index(i, 0, root)
            const values = {}
            for(let [role, name] of names) values[name] = model.data(index, role)
            values.hasModelChildren = model.hasChildren(index)
            return values
        }
        const data = names.size === 1 ? i => model.data(model.index(i, 0, root), names.keys().next().value) : row
        return { count: model.$rowCount(root), row, data }
    }

    $modelChanged(kind, index, count, roles, to){
        this.$remapRecords(kind, index, count, to)
        this.$rows = this.$sourceRows()
        if(kind === 'reset') this.$exceptions.clear()
        if(kind !== 'reset' && !this.$map && !this.$exceptions.size){
            if(kind !== 'change'){
                for(let group of this.$groups.values()) group.$write(DelegateModelGroup.COUNT, group.includeByDefault ? this.$rows.count : 0)
                this.$write(DelegateModel.COUNT, this.$rows.count)
            }
            for(let view of this.$views) view.$modelChanged(kind, index, count, roles, to)
            return
        }
        if(this.$exceptions.size && kind !== 'change'){
            const next = new Map()
            for(let [row, groups] of this.$exceptions){
                if(kind === 'insert' && row >= index) row += count
                if(kind === 'remove' && row >= index){
                    if(row < index + count) continue
                    row -= count
                }
                if(kind === 'move') row = movedIndex(row, index, to, count)
                next.set(row, groups)
            }
            this.$exceptions = next
        }
        this.$refresh()
    }

    $includes(name, row){
        const groups = this.$exceptions.get(row)
        return groups ? groups.has(name) : !!this.$groups.get(name)?.includeByDefault
    }

    $names(row){ return [...this.$groups.keys()].filter(name => this.$includes(name, row)) }

    $indices(name){
        const rows = []
        for(let i = 0; i < this.$rows.count; i++) if(this.$includes(name, i)) rows.push(i)
        return rows
    }

    $set(rows, groups, op){
        for(let row of rows){
            let next = new Set(op === 'set' ? [] : this.$names(row))
            for(let group of [].concat(groups)){
                if(!this.$groups.has(group)) continue
                if(op === 'remove') next.delete(group)
                else next.add(group)
            }
            this.$exceptions.set(row, next)
            const record = this.$records.get(row)
            if(record) this.$collect(record)
        }
        this.$refresh()
    }

    $refresh(){
        const name = this.filterOnGroup || 'items'
        this.$map = !this.$exceptions.size && this.$groups.get(name)?.includeByDefault ? null : this.$indices(name)
        for(let [key, group] of this.$groups){
            let count = group.includeByDefault ? this.$rows.count : 0
            for(let groups of this.$exceptions.values()) count += Number(groups.has(key)) - Number(group.includeByDefault)
            group.$write(DelegateModelGroup.COUNT, count)
        }
        this.$write(DelegateModel.COUNT, this.$map ? this.$map.length : this.$rows.count)
        for(let view of [...this.$views]){
            if(view.$sync) view.$sync()
            else view.$modelChanged('reset', 0, this.count)
        }
    }

    $rowsView(){
        const rows = this.$rows, map = this.$map
        if(!map) return rows
        return { count: map.length, row: i => rows.row(map[i]), data: i => rows.data(map[i]) }
    }

    $roleNames(){
        if(this.$source instanceof AbstractItemModel) return [...this.$source.roleNames().values(), 'hasModelChildren']
        if(this.$source?.$roles) return [...this.$source.$roles.keys()]
        if(this.$source?.$roleNames) return this.$source.$roleNames()
        return Object.keys(this.$rows.count && this.$rows.row(0) || {})
    }

    modelIndex(index){
        const row = this.$map ? this.$map[index] : index
        if(!Number.isInteger(row) || row < 0 || row >= this.$rows.count) return INVALID
        if(this.$source instanceof AbstractItemModel) return this.$source.index(row, 0, this.$root?.index || INVALID)
        if(typeof this.$source?.index === 'function') return this.$source.index(row, 0)
        return { row, column: 0, valid: row >= 0 && row < this.$rows.count, model: this.$source }
    }

    parentModelIndex(){ return this.$root?.index.parent || INVALID }
    $addView(view){ this.$views.add(view) }
    $removeView(view){
        this.$views.delete(view)
        if(view.$f & engine.DESTROYED){
            for(let record of this.$records.values()){
                for(let active of record.active.values()) if(active.view === view) active.item.$releaseDelegate?.()
            }
        }
    }
    $disposeNative(){
        if(this.$source && this.$source.$removeView) this.$source.$removeView(this)
        for(let link of this.$links) engine.unsubscribe(link)
        this.$root?.release()
        this.$remapRecords('reset')
        this.$views.clear()
        for(let group of this.$groups.values()) group.$model = null
        super.$disposeNative()
    }
}
defineType(DelegateModel, {
    props: {
        model: { kind: 'var', effect: (owner, source) => owner.$sourceChanged(source) },
        delegate: { kind: 'component', effect: owner => { owner.$remapRecords('reset'); owner.$refresh() } },
        rootIndex: { kind: 'var', initial: INVALID, effect: owner => owner.$rootChanged() },
        parts: { kind: 'var', readonly: true, get(){ return this.$parts || (this.$parts = partsOf(this)) } },
        groups: { kind: 'var', effect: owner => owner.$configure() },
        items: { kind: 'var', readonly: true },
        persistedItems: { kind: 'var', readonly: true },
        count: { kind: 'int', readonly: true },
        filterOnGroup: { kind: 'string', initial: 'items', effect: owner => owner.$refresh() },
        delegateModelAccess: { kind: 'int', initial: ENUMS.Qt5ReadWrite },
    },
})
Object.assign(DelegateModel, ENUMS)
DelegateModel.prototype.$isDelegateModel = true

module.exports = { DelegateModel, DelegateModelGroup, Package, PackageAttached }
