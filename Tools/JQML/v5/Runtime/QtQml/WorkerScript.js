const engine = require('../Core/engine')
const { QtObject } = require('../Core/QtObject')
const { defineType } = require('../Core/type')
const { resolveUrl } = require('../Core/Resources')
const { resolveExact } = require('./files')

const { ListModel } = require('./Models/ListModel')

// The Map keys and the references in value are cloned together, preserving
// identity without reserving any strings in application messages.
function packMessage(value, models){
    const refs = new Map(), seen = new Map()
    function visit(item){
        if(!item || typeof item !== 'object') return item
        if(seen.has(item)) return seen.get(item)
        if(item instanceof ListModel){
            let id = models.ids.get(item)
            if(!id){
                id = models.refs.length + 1
                models.ids.set(item, id)
                models.refs.push({ ref: new WeakRef(item), generation: 0 })
            }
            const token = {}
            seen.set(item, token)
            refs.set(token, { id, revision: item.$revision, rows: item.$rows, dynamicRoles: item.dynamicRoles })
            return token
        }
        if(!Array.isArray(item) && ![Object.prototype, null].includes(Object.getPrototypeOf(item))) return item
        const copy = Array.isArray(item) ? new Array(item.length) : Object.create(null)
        seen.set(item, copy)
        for(let key of Object.keys(item)) copy[key] = visit(item[key])
        return copy
    }
    return { value: visit(value), refs }
}

// Runs inside the worker. Keep the local copy across messages, including
// edits made before sync(). Replay only edits, so a sync preserves existing
// row identities and sends the usual insert/remove/change signals to views.
function workerMessages(){
    const models = new Map()
    function modelFor({ id, revision, rows, dynamicRoles }){
        let state = models.get(id)
        if(state){
            if(revision > state.revision && !state.edits.length){
                state.rows = rows
                state.revision = revision
            }
            return state.model
        }
        state = { rows, revision, edits: [], generation: 0 }
        models.set(id, state)
        function record(...edit){ state.edits.push(structuredClone(edit)) }
        const model = state.model = {
            dynamicRoles,
            get count(){ return state.rows.length },
            get(index){
                const row = state.rows[index]
                if(!row) return undefined
                return new Proxy(row, {
                    set(target, role, value){
                        const i = state.rows.indexOf(target)
                        if(i >= 0) model.setProperty(i, role, value)
                        return true
                    },
                })
            },
            append(value){ model.insert(model.count, value) },
            insert(index, value){
                if(!Number.isInteger(index) || index < 0 || index > model.count) return
                const values = structuredClone(Array.isArray(value) ? value : [value])
                if(!values.length) return
                if(index === model.count){
                    record('append', values)
                    for(let row of values) state.rows.push(row)
                } else {
                    record('insert', index, values)
                    state.rows = state.rows.slice(0, index).concat(values, state.rows.slice(index))
                }
            },
            clear(){
                if(!model.count) return
                state.rows = []
                record('clear')
            },
            remove(index, count = 1){
                if(!Number.isInteger(index) || !Number.isInteger(count) || index < 0 || count < 1 || index + count > model.count) return
                state.rows.splice(index, count)
                record('remove', index, count)
            },
            set(index, value){
                if(index === model.count) return model.append(value)
                if(!Number.isInteger(index) || !state.rows[index]) return
                Object.assign(state.rows[index], structuredClone(value))
                record('set', index, value)
            },
            setProperty(index, name, value){
                if(!Number.isInteger(index) || !state.rows[index] || typeof name !== 'string') return
                state.rows[index][name] = structuredClone(value)
                record('setProperty', index, name, value)
            },
            move(from, to, count = 1){
                if(![from, to, count].every(Number.isInteger) || from < 0 || to < 0 || count < 1 ||
                    Math.max(from, to) + count > model.count || from === to) return
                const part = state.rows.splice(from, count)
                state.rows = state.rows.slice(0, to).concat(part, state.rows.slice(to))
                record('move', from, to, count)
            },
            sync(){
                if(!state.edits.length) return
                self.postMessage({ sync: id, generation: state.generation, revision: state.revision, edits: state.edits })
                state.revision += state.edits.length
                state.edits = []
            },
        }
        return model
    }
    self.onmessage = ({ data }) => {
        if(data.refresh){
            const state = models.get(data.refresh)
            state.rows = data.rows
            state.revision = data.revision
            state.edits = []
            state.generation = data.generation
            return
        }
        const { value, refs } = data
        const seen = new Set()
        function unpack(item){
            if(refs.has(item)) return modelFor(refs.get(item))
            if(!item || typeof item !== 'object' || seen.has(item)) return item
            seen.add(item)
            if(Array.isArray(item) || Object.getPrototypeOf(item) === Object.prototype){
                for(let key of Object.keys(item)) item[key] = unpack(item[key])
            }
            return item
        }
        self.WorkerScript.onMessage(refs.size ? unpack(value) : value)
    }
}

const operations = new Set(['append', 'insert', 'remove', 'move', 'set', 'setProperty', 'clear'])
function syncModel(worker, models, { sync, revision, edits, generation }){
    const entry = models.refs[sync - 1]
    if(!entry || entry.generation !== generation) return
    const model = entry.ref.deref()
    if(!model || model.$f & engine.DESTROYED) return
    if(model.$revision !== revision){
        // Reject queued edits from the same stale snapshot too, even if a
        // subsequent revision happens to equal the main thread's counter.
        worker.postMessage({ refresh: sync, revision: model.$revision, rows: model.$rows, generation: ++entry.generation })
        console.warn('WorkerScript: ListModel changed before sync, discarding stale edits')
        return
    }
    for(const [name, ...args] of edits){
        if(!operations.has(name) || model.$f & engine.DESTROYED) return
        model[name](...args)
    }
}

// Install the QML messaging API in the isolated worker before loading the script.
// A module can have asynchronous imports, so hold messages until it has loaded.
function bootstrap(url, module, body){
    const load = module ? 'await import(' + JSON.stringify(url) + ')' : 'importScripts(' + JSON.stringify(url) + ')'
    return `
        self.WorkerScript = {
            onMessage: null,
            sendMessage(value){ self.postMessage({ value }) }
        }
        ${body === undefined ? load : body}
        ;(${workerMessages.toString()})()
        self.postMessage({ ready: true })
    `
}

class WorkerScript extends QtObject {
    constructor(parent = null){
        super(parent)
        this.$pending = []
        this.$models = { ids: new WeakMap(), refs: [] }
        engine.scheduleComponentComplete(this)
    }

    $componentComplete(){
        super.$componentComplete()
        this.$startWorker()
    }

    $stopWorker(){
        if(this.$worker){
            this.$worker.terminate()
            this.$models = { ids: new WeakMap(), refs: [] }
            this.$worker = null
            this.$pending = []
        }
        if(this.$workerUrl) URL.revokeObjectURL(this.$workerUrl)
        this.$workerUrl = null
        this.$write(WorkerScript.READY, false)
    }

    $startWorker(){
        this.$stopWorker()
        const source = this.$v[WorkerScript.SOURCE]
        if(!source || typeof Worker === 'undefined') return
        const resolved = resolveExact(source, this.$qmlUrl || '')
        const resource = /^[a-z]+:/i.test(source) ? source : resolved.url
        const body = WorkerScript.$scripts.get(resolved.key)
        const url = body === undefined ? new URL(resolveUrl(resource), location.href) : new URL(location.href)
        if(url.origin !== location.origin) throw new Error('WorkerScript requires a same-origin source')
        const module = (resolved.key || url.pathname).endsWith('.mjs')
        this.$workerUrl = URL.createObjectURL(new Blob([bootstrap(url.href, module, body)], { type: 'text/javascript' }))
        let worker
        try {
            worker = this.$worker = new Worker(this.$workerUrl, { type: module ? 'module' : 'classic' })
        } catch(error){
            this.$stopWorker()
            throw error
        }
        worker.onmessage = event => engine.batch(() => {
            if(worker !== this.$worker) return
            if(event.data.ready){
                for(let message of this.$pending) worker.postMessage(message)
                this.$pending = []
                this.$write(WorkerScript.READY, true)
            } else if(event.data.sync) syncModel(worker, this.$models, event.data)
            else engine.emitArgs(this, WorkerScript.SIGNAL_message, [event.data.value])
        })
        worker.onerror = event => engine.batch(() => {
            if(worker !== this.$worker) return
            console.warn('WorkerScript: ' + event.message)
            this.$stopWorker()
        })
    }

    sendMessage(message){
        message = packMessage(message, this.$models)
        if(this.$v[WorkerScript.READY]) this.$worker.postMessage(message)
        else if(this.$worker || !(this.$f & engine.COMPLETED)) this.$pending.push(structuredClone(message))
    }

    $disposeNative(){
        this.$stopWorker()
        super.$disposeNative()
    }
}
defineType(WorkerScript, {
    props: {
        source: { kind: 'string', effect: item => { if(item.$f & engine.COMPLETED) item.$startWorker() } },
        ready: { kind: 'bool', readonly: true },
    },
    signals: ['message(messageObject)'],
})
WorkerScript.$scripts = new Map()
module.exports = { WorkerScript }
