const engine = require('../Core/engine')
const { QtObject } = require('../Core/QtObject')
const { defineType } = require('../Core/type')
const { resolveUrl } = require('../Core/Resources')
const { resolveExact } = require('./files')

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
        self.onmessage = event => WorkerScript.onMessage(event.data)
        self.postMessage({ ready: true })
    `
}

class WorkerScript extends QtObject {
    constructor(parent = null){
        super(parent)
        this.$pending = []
        engine.scheduleComponentComplete(this)
    }

    $componentComplete(){
        super.$componentComplete()
        this.$startWorker()
    }

    $stopWorker(){
        if(this.$worker){
            this.$worker.terminate()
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
            } else engine.emitArgs(this, WorkerScript.SIGNAL_message, [event.data.value])
        })
        worker.onerror = event => engine.batch(() => {
            if(worker !== this.$worker) return
            console.warn('WorkerScript: ' + event.message)
            this.$stopWorker()
        })
    }

    sendMessage(message){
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
