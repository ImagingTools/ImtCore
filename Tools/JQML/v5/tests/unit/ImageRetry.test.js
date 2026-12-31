// Run: node --test tests/unit
// An image of the page's own server whose load got no answer is loaded again: after a pause, or when the browser is online
// again. An answer such as 404 is final. The failure is told once.
const test = require('node:test')
const assert = require('node:assert/strict')
const { runtimes } = require('./runtimes')

const tick = () => new Promise((resolve) => setImmediate(resolve))
const settle = async () => { for(let i = 0; i < 12; i++) await tick() }

function createImages(create, name){
    let { types, engine } = create()
    return [0, 1].map(() => {
        let image = new types.Image(null)
        engine.batch(() => { image.source = 'http://page.test/Icons/' + name + '.svg' })
        return image
    })
}

const URL_CLASS = globalThis.URL

function stand(t){
    let server = { mode: 'down', requests: 0, listeners: new Map(), errors: [] }
    let saved = {}
    let set = (name, value) => { saved[name] = Object.getOwnPropertyDescriptor(globalThis, name); Object.defineProperty(globalThis, name, { value, configurable: true, writable: true }) }
    set('Image', class { set src(url){ this.naturalWidth = this.naturalHeight = 16; setImmediate(() => this.onload()) } })
    set('location', { href: 'http://page.test/', origin: 'http://page.test' })
    set('URL', class extends URL_CLASS { static createObjectURL(){ return 'blob:1' } static revokeObjectURL(){} })
    set('fetch', async () => {
        server.requests++
        if(server.mode === 'down') throw new TypeError('Failed to fetch')
        return { ok: server.mode === 'up', status: { up: 200, missing: 404, unreached: 503 }[server.mode], blob: async () => ({ type: 'image/png' }) }
    })
    set('addEventListener', (name, listener) => server.listeners.set(name, listener))
    t.after(() => { for(let name of Object.keys(saved)) saved[name] ? Object.defineProperty(globalThis, name, saved[name]) : delete globalThis[name] })
    return server
}

for(let [name, create] of runtimes){
    test(name + ': an unanswered load is made again when the browser is online', async (t) => {
        let server = stand(t)
        let [first, second] = createImages(create, 'Save')
        await settle()
        assert.equal(first.status, 3)
        assert.equal(server.requests, 1, 'the images of a url share the load')
        server.listeners.get('online')()
        await settle()
        assert.equal(first.status, 3)
        assert.equal(server.requests, 2)
        server.mode = 'up'
        server.listeners.get('online')()
        await settle()
        assert.equal(first.status, 1)
        assert.equal(second.status, 1)
        assert.equal(server.requests, 3)
    })

    test(name + ': the answer of a proxy that does not reach the server is not final', async (t) => {
        let server = stand(t)
        server.mode = 'unreached'
        let [first] = createImages(create, 'Proxy')
        await settle()
        assert.equal(first.status, 3)
        server.mode = 'up'
        server.listeners.get('online')()
        await settle()
        assert.equal(first.status, 1)
    })

    test(name + ': a refused load is final', async (t) => {
        let server = stand(t)
        server.mode = 'missing'
        let [first] = createImages(create, 'Missing')
        await settle()
        assert.equal(first.status, 3)
        assert.equal(server.listeners.has('online'), false)
        assert.equal(server.requests, 1)
    })
}
