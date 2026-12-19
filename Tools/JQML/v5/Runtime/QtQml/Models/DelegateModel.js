const { QtObject } = require('../../Core/QtObject')
const { defineType } = require('../../Core/type')
const { modelRows } = require('./ModelContext')

const ENUMS = { Qt5ReadWrite: 0, ReadOnly: 1, ReadWrite: 2 }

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
        this.$views = new Set()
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
        if(this.$source && this.$source.$removeView) this.$source.$removeView(this)
        this.$source = source
        if(source && source.$addView) source.$addView(this)
        this.$exceptions.clear()
        this.$modelChanged('reset')
    }

    $modelChanged(kind, index, count, roles, to){
        this.$rows = modelRows(this.$source)
        if(kind === 'change' && !this.$map){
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
                if(kind === 'move') row = require('./ModelContext').movedIndex(row, index, to, count)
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
        for(let view of [...this.$views]) view.$sync()
    }

    $rowsView(){
        const rows = this.$rows, map = this.$map
        if(!map) return rows
        return { count: map.length, row: i => rows.row(map[i]), data: i => rows.data(map[i]) }
    }

    modelIndex(index){
        const row = this.$map ? this.$map[index] : index
        if(this.$source && this.$source.index) return this.$source.index(row, 0)
        return { row, column: 0, valid: row >= 0 && row < this.$rows.count, model: this.$source }
    }

    parentModelIndex(){ return this.rootIndex }
    $addView(view){ this.$views.add(view) }
    $removeView(view){ this.$views.delete(view) }
    $disposeNative(){
        if(this.$source && this.$source.$removeView) this.$source.$removeView(this)
        this.$views.clear()
        for(let group of this.$groups.values()) group.$model = null
        super.$disposeNative()
    }
}
defineType(DelegateModel, {
    props: {
        model: { kind: 'var', effect: (owner, source) => owner.$sourceChanged(source) },
        delegate: { kind: 'component', effect: owner => owner.$refresh() },
        rootIndex: 'var',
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

module.exports = { DelegateModel, DelegateModelGroup }
