const { releaseDelegate } = require('../QtQml/Models/ModelContext')
const engine = require('../Core/engine')
const { Animation, STOPPED, resolveProperty, writeProperty } = require('./Animation')
const { Transition } = require('./Transition')

const properties = {
    populate: 'var', add: 'var', remove: 'var', move: 'var', displaced: 'var',
    addDisplaced: 'var', moveDisplaced: 'var', removeDisplaced: 'var',
}

// Each visible delegate needs its own job and clock. Share neither the running
// animation nor its mutable action list with the transition declared in QML.
function copyJob(template, parent){
    const job = new template.constructor(parent)
    for(let prop of template.constructor.$type.props){
        const id = prop.id
        if(id <= Animation.PARENT || id === Animation.RUNNING || id === Animation.PAUSED) continue
        if(prop.group){
            const group = template.$v[id]
            if(group) job[prop.name].$v = group.$v.slice()
        } else job.$v[id] = template.$v[id]
    }
    job.$fromIsDefined = template.$fromIsDefined
    job.$toIsDefined = template.$toIsDefined
    job.$valueDefined = template.$valueDefined
    if(template.$animations) for(let child of template.$animations()) copyJob(child, job)
    return job
}

function run(template, item, previous, release = false){
    if(!(template instanceof Transition) || !template.enabled || !template.$animations().length) return false
    if(item.$viewJob) item.$viewJob.$stopJob()
    const actions = []
    for(let name of ['x', 'y']){
        const p = resolveProperty(item, name)
        actions.push({ p, to: item.$v[p.id] })
    }
    const job = copyJob(template, item)
    const touched = []
    job.$transition(actions, touched, item)
    if(previous){
        for(let action of touched) writeProperty(action.p, previous[action.p.name])
    }
    item.$viewJob = job
    job.$listener = {
        $jobState(instance, state){
            if(state !== STOPPED) return
            item.$viewJob = null
            instance.$listener = null
            instance.$releaseLater()
            if(release && !(item.$f & engine.DESTROYED)) releaseDelegate(item)
        },
    }
    job.$startJob()
    return true
}

function beforeChange(view, kind, index, count){
    const name = kind === 'insert' ? 'add' : kind
    const type = view.constructor
    const direct = view.$v[type[name.toUpperCase()]]
    const displaced = view.$v[type[name.toUpperCase() + 'DISPLACED']] || view.$v[type.DISPLACED]
    if(!direct && !displaced) return
    const pending = view.$viewChanges || (view.$viewChanges = new Map())
    for(let [i, entry] of view.$entries){
        const item = entry.item
        const moved = kind === 'move' && i >= index && i < index + count
        if(!pending.has(item)) pending.set(item, { x: item.x, y: item.y, transition: moved ? direct : displaced })
    }
    view.$addTransition = view.$v[type.ADD]
}

function afterChange(view){
    const changes = view.$viewChanges
    if(!changes) return
    view.$viewChanges = null
    for(let { item } of view.$entries.values()){
        const previous = changes.get(item)
        if(!previous) run(view.$addTransition, item, null)
        else if(item.x !== previous.x || item.y !== previous.y) run(previous.transition, item, previous)
    }
}

function populate(view){
    const transition = view.$v[view.constructor.POPULATE]
    if(transition) for(let { item } of view.$entries.values()) run(transition, item, null)
}

function remove(view, item){
    const transition = view.$v[view.constructor.REMOVE]
    return !!transition && run(transition, item, null, true)
}

module.exports = { properties, beforeChange, afterChange, populate, remove }
