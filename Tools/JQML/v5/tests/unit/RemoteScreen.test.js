// Run: node --test tests/unit
// RemoteScreen (ImtCore): the viewer of the Agentino desktop helper on a stand-in for RTCPeerConnection.
// - signaling through QML: start() gives a hello, welcome makes the peer connection with the helper's ICE servers, the
//   offer is answered, candidates go both ways, an error refuses; stop() closes the connection;
// - the connection state, viewOnly and the size of the desktop as the helper gives them;
// - input over the data channels: presses (Qt buttons as DOM buttons), moves, the wheel in Windows units, keys by code,
//   points of the item as fractions of the video fitted in it; nothing while view-only or not controlling;
// - the monitors of the format, selectMonitor() asks the helper for another one;
// - the clipboard text both ways while controlling, with the browser clipboard (navigator.clipboard) of the test;
// - the feedback of the bitrate controller goes every 250 ms.
// The cases run on the sources (Runtime/) and on the built runtime the bundles take (dist/core.js).
const test = require('node:test')
const assert = require('node:assert/strict')
const { runtimes } = require('./runtimes')

const tick = () => new Promise((resolve) => setTimeout(resolve, 0))
// an object made in the runtime's realm as a plain one here (dist/core.js runs in its own context)
const plain = (value) => JSON.parse(JSON.stringify(value))

// the screens of a case are stopped after it, passed or not: their timers would keep the run going
const live = []
test.afterEach(() => {
    for(let item of live.splice(0)) if(!item.$stopped) item.stop()
})

class FakeChannel {
    constructor(label){
        this.label = label
        this.readyState = 'open'
        this.sent = []
    }
    send(data){ this.sent.push(JSON.parse(data)) }
}

class FakePeerConnection {
    constructor(config){
        this.config = config
        this.connectionState = 'new'
        this.calls = []
        this.closed = false
        FakePeerConnection.made.push(this)
    }
    async setRemoteDescription(description){ this.calls.push(['remote', description]) }
    async createAnswer(){ return { type: 'answer', sdp: 'answer-sdp' } }
    async setLocalDescription(description){ this.localDescription = description }
    async addIceCandidate(candidate){ this.calls.push(['candidate', candidate]) }
    async getStats(){ return new Map() }
    close(){ this.closed = true }
    // the helper opens its channels
    open(){
        let control = new FakeChannel('control')
        let fast = new FakeChannel('fast')
        this.ondatachannel({ channel: control })
        this.ondatachannel({ channel: fast })
        return { control, fast }
    }
    setState(state){
        this.connectionState = state
        this.onconnectionstatechange()
    }
}
FakePeerConnection.made = []

// the browser clipboard for the time of a test; reads and writes are counted
function withClipboard(text){
    let clipboard = {
        text, reads: 0, writes: [],
        readText(){ this.reads++; return Promise.resolve(this.text) },
        writeText(value){ this.writes.push(value); return Promise.resolve() },
    }
    let previous = Object.getOwnPropertyDescriptor(globalThis, 'navigator')
    Object.defineProperty(globalThis, 'navigator', { value: { clipboard }, configurable: true, writable: true })
    clipboard.restore = () => {
        if(previous) Object.defineProperty(globalThis, 'navigator', previous)
        else delete globalThis.navigator
    }
    return clipboard
}

function cases(name, runtime){
    const { engine, types, keyEvent } = runtime

    function screen(){
        FakePeerConnection.made.length = 0
        let item
        engine.batch(() => {
            item = new types.RemoteScreen(null)
            item.width = 960
            item.height = 600
        })
        live.push(item)
        let signals = []
        item.outgoingSignal.connect((data) => signals.push(JSON.parse(data)))
        return { item, signals }
    }

    // a connected viewer: welcome, offer, the channels, the desktop 1920x1080 shown in 960x540 at y 30
    async function connected(viewOnly = false){
        let { item, signals } = screen()
        item.start()
        item.deliverSignal(JSON.stringify({ type: 'welcome', session: 1, viewOnly, iceServers: ['stun:stun.example:3478'] }))
        item.deliverSignal({ type: 'offer', sdp: 'offer-sdp' })
        await tick()
        let pc = FakePeerConnection.made[0]
        let channels = pc.open()
        pc.$channels = channels
        channels.control.onmessage({ data: JSON.stringify({ t: 'format', cw: 1920, ch: 1080, viewOnly }) })
        pc.setState('connected')
        return { item, signals, pc, ...channels }
    }

    test(name + ': start gives a hello, welcome makes the connection, the offer is answered', async () => {
        globalThis.RTCPeerConnection = FakePeerConnection
        let { item, signals } = screen()
        assert.equal(item.connectionState, 'idle')
        item.start()
        assert.deepEqual(signals, [{ type: 'hello' }])
        assert.equal(item.connectionState, 'signaling')
        item.deliverSignal(JSON.stringify({ type: 'welcome', session: 1, viewOnly: true, iceServers: ['stun:a:1', 'turn:b:2'] }))
        item.deliverSignal(JSON.stringify({ type: 'offer', sdp: 'offer-sdp' }))
        item.deliverSignal(JSON.stringify({ type: 'candidate', candidate: 'candidate:1 1 udp 1 10.0.0.1 5000 typ host', mid: '0' }))
        await tick()
        await tick()
        let pc = FakePeerConnection.made[0]
        assert.deepEqual(plain(pc.config), { iceServers: [{ urls: 'stun:a:1' }, { urls: 'turn:b:2' }] })
        assert.equal(item.viewOnly, true)
        assert.equal(item.connectionState, 'connecting')
        assert.deepEqual(plain(pc.calls[0]), ['remote', { type: 'offer', sdp: 'offer-sdp' }])
        assert.deepEqual(plain(pc.calls[1]), ['candidate', { candidate: 'candidate:1 1 udp 1 10.0.0.1 5000 typ host', sdpMid: '0' }])
        assert.deepEqual(signals[1], { type: 'answer', sdp: 'answer-sdp' })
        pc.onicecandidate({ candidate: { candidate: 'candidate:2', sdpMid: '0' } })
        pc.onicecandidate({ candidate: null })
        assert.deepEqual(signals.slice(2), [{ type: 'candidate', candidate: 'candidate:2', mid: '0' }])
        pc.setState('connected')
        assert.equal(item.connected, true)
        item.stop()
        assert.equal(pc.closed, true)
        assert.equal(item.connectionState, 'closed')
        assert.equal(item.connected, false)
        item.destroy()
    })

    test(name + ': TURN servers come with their credentials, what is not a server is left out', async () => {
        globalThis.RTCPeerConnection = FakePeerConnection
        let { item } = screen()
        item.start()
        item.deliverSignal({ type: 'welcome', session: 1, iceServers: [
            'stun:a:1',
            { urls: 'turn:b:3478?transport=udp', username: '1767225600:operator', credential: 'c2VjcmV0', extra: 'x' },
            { urls: 'stun:c:2' },
            { username: 'no-url' },
            42,
            '',
        ] })
        await tick()
        assert.deepEqual(plain(FakePeerConnection.made[0].config), { iceServers: [
            { urls: 'stun:a:1' },
            { urls: 'turn:b:3478?transport=udp', username: '1767225600:operator', credential: 'c2VjcmV0' },
            { urls: 'stun:c:2' },
        ] })
        item.destroy()
    })

    test(name + ': servers the browser does not take leave the local network', async () => {
        class PickyPeerConnection extends FakePeerConnection {
            constructor(config){
                if(config && config.iceServers && config.iceServers.length) throw new Error('bad server')
                super(config)
            }
        }
        globalThis.RTCPeerConnection = PickyPeerConnection
        let { item } = screen()
        item.start()
        item.deliverSignal({ type: 'welcome', session: 1, iceServers: ['turn:b:2'] })
        await tick()
        assert.equal(FakePeerConnection.made.length, 1)
        assert.equal(FakePeerConnection.made[0].config, undefined)
        assert.equal(item.connectionState, 'connecting')
        item.destroy()
    })

    test(name + ': the size of the desktop, presses, moves, the wheel and keys go to the helper', async () => {
        globalThis.RTCPeerConnection = FakePeerConnection
        let { item, control, fast, pc } = await connected()
        assert.equal(item.remoteWidth, 1920)
        assert.equal(item.remoteHeight, 1080)
        assert.equal(item.$mousePress(480, 300, 1, 1, 0), true)
        assert.deepEqual(control.sent.at(-1), { t: 'md', b: 0, x: 0.5, y: 0.5 })
        item.$mouseMove(960, 570)
        assert.deepEqual(fast.sent.at(-1), { t: 'mm', x: 1, y: 1 })
        item.$mouseRelease(0, 0, 2)
        assert.deepEqual(control.sent.at(-1), { t: 'mu', b: 2, x: 0, y: 0 })
        item.$mousePress(480, 300, 4)
        assert.deepEqual(control.sent.at(-1), { t: 'md', b: 1, x: 0.5, y: 0.5 })
        // a notch down, then a touchpad's fractions
        assert.equal(item.$wheel(10, 10, { x: 0, y: -120 }, { x: 0, y: 0 }), true)
        assert.deepEqual(control.sent.at(-1), { t: 'wh', dx: 0, dy: -120 })
        let count = control.sent.length
        item.$wheel(10, 10, { x: 0, y: 0 }, { x: 0, y: 0.5 })
        assert.equal(control.sent.length, count)
        item.$wheel(10, 10, { x: 0, y: 1 }, { x: 0, y: 0.5 })
        assert.deepEqual(control.sent.at(-1), { t: 'wh', dx: 0, dy: 1 })
        let event = new keyEvent.KeyEvent({ key: 'a', code: 'KeyA' })
        assert.equal(item.$keyEvent(event, 'pressed'), runtime.keys.ACCEPTED)
        item.$keyEvent(event, 'released')
        assert.deepEqual(control.sent.slice(-2), [{ t: 'kd', code: 'KeyA' }, { t: 'ku', code: 'KeyA' }])
        item.$focusEvent(false)
        assert.deepEqual(control.sent.at(-1), { t: 'release' })
        // not controlling: the keys are released, nothing goes
        item.controlEnabled = false
        assert.deepEqual(control.sent.at(-1), { t: 'release' })
        count = control.sent.length
        item.$mousePress(480, 300, 1)
        assert.equal(item.$keyEvent(event, 'pressed'), 0)
        assert.equal(item.$wheel(10, 10, { x: 0, y: 120 }, { x: 0, y: 0 }), false)
        assert.equal(control.sent.length, count)
        item.stop()
        assert.equal(pc.closed, true)
        item.destroy()
    })

    test(name + ': the monitors come with the format, another one is asked for', async () => {
        globalThis.RTCPeerConnection = FakePeerConnection
        let { item, control } = await connected(true)
        // a helper of stage 1 gives no monitors
        assert.deepEqual(plain(item.monitors), [])
        assert.equal(item.monitor, -1)
        control.onmessage({ data: JSON.stringify({ t: 'format', cw: 1280, ch: 1024, monitor: 1, monitors: [
            { name: '\\\\.\\DISPLAY1', x: 0, y: 0, w: 1920, h: 1080, primary: true },
            { name: '\\\\.\\DISPLAY2', x: 1920, y: 0, w: 1280, h: 1024 },
            { name: 'broken', w: 0, h: 600 },
            'not a monitor',
        ] }) })
        assert.deepEqual(plain(item.monitors), [
            { name: '\\\\.\\DISPLAY1', x: 0, y: 0, width: 1920, height: 1080, primary: true },
            { name: '\\\\.\\DISPLAY2', x: 1920, y: 0, width: 1280, height: 1024, primary: false },
        ])
        assert.equal(item.monitor, 1)
        assert.equal(item.remoteWidth, 1280)
        // asking is no input: a view-only viewer may change what it sees
        control.sent.length = 0
        assert.equal(item.selectMonitor(0), true)
        assert.equal(item.selectMonitor(-1), true)
        assert.equal(item.selectMonitor(1.5), false)
        assert.equal(item.selectMonitor(-2), false)
        assert.deepEqual(plain(control.sent), [{ t: 'monitor', index: 0 }, { t: 'monitor', index: -1 }])
        // an index the list does not have is no monitor
        control.onmessage({ data: JSON.stringify({ t: 'format', cw: 1920, ch: 1080, monitor: 5, monitors: [{ w: 1920, h: 1080 }] }) })
        assert.equal(item.monitor, -1)
        assert.equal(item.monitors.length, 1)
        item.stop()
        assert.equal(item.selectMonitor(0), false)
    })

    test(name + ': the clipboard text goes both ways while controlling', async () => {
        globalThis.RTCPeerConnection = FakePeerConnection
        let clipboard = withClipboard('local text')
        try {
            let { item, control } = await connected()
            const clips = () => plain(control.sent.filter((m) => m.t === 'clip'))
            // a copy on the remote computer is put on the local clipboard
            control.onmessage({ data: JSON.stringify({ t: 'clip', text: 'remote\r\ntext' }) })
            assert.equal(item.remoteClipboard, 'remote\r\ntext')
            assert.deepEqual(clipboard.writes, ['remote\r\ntext'])
            // with the focus the local text goes
            item.$focusEvent(true)
            await tick()
            assert.deepEqual(clips(), [{ t: 'clip', text: 'local text' }])
            // the same text again does not, nor the remote one with the line ends of the browser
            item.$focusEvent(true)
            await tick()
            clipboard.text = 'remote\ntext'
            control.onmessage({ data: JSON.stringify({ t: 'clip', text: 'remote\r\ntext' }) })
            item.$focusEvent(true)
            await tick()
            assert.equal(clips().length, 1)
            // at most 128 KiB in UTF-8
            assert.equal(item.sendClipboard('é'.repeat(64 * 1024 + 1)), false)
            assert.equal(item.sendClipboard('é'.repeat(64 * 1024)), true)
            assert.equal(item.sendClipboard(''), false)
            assert.equal(item.sendClipboard(42), false)
            // not controlling: nothing goes
            item.controlEnabled = false
            assert.equal(item.sendClipboard('x'), false)
            let reads = clipboard.reads
            item.$focusEvent(true)
            await tick()
            assert.equal(clipboard.reads, reads)
            // without the sync the item does not touch the local clipboard
            item.controlEnabled = true
            item.clipboardSync = false
            item.$focusEvent(true)
            control.onmessage({ data: JSON.stringify({ t: 'clip', text: 'third' }) })
            await tick()
            assert.equal(clipboard.reads, reads)
            assert.equal(clipboard.writes.length, 2)
            assert.equal(item.remoteClipboard, 'third')
            item.stop()
            item.destroy()
        } finally {
            clipboard.restore()
        }
    })

    test(name + ': view-only reads no clipboard', async () => {
        globalThis.RTCPeerConnection = FakePeerConnection
        let clipboard = withClipboard('secret')
        try {
            let { item, control } = await connected(true)
            item.$focusEvent(true)
            await tick()
            assert.equal(clipboard.reads, 0)
            assert.equal(item.sendClipboard('x'), false)
            assert.equal(control.sent.filter((m) => m.t === 'clip').length, 0)
            item.stop()
            item.destroy()
        } finally {
            clipboard.restore()
        }
    })

    test(name + ': view-only takes no input', async () => {
        globalThis.RTCPeerConnection = FakePeerConnection
        let { item, control, fast } = await connected(true)
        assert.equal(item.viewOnly, true)
        item.$mousePress(480, 300, 1)
        item.$hoverMove(100, 100)
        assert.equal(item.$keyEvent(new keyEvent.KeyEvent({ key: 'a', code: 'KeyA' }), 'pressed'), 0)
        assert.equal(control.sent.filter((m) => m.t !== 'ping').length, 0)
        assert.equal(fast.sent.length, 0)
        item.stop()
        item.destroy()
    })

    // the runtime delivers the hover again at a still pointer (a scene change, a new cursor shape): the remote cursor
    // stays with the user of the remote computer
    test(name + ': only a pointer that moved moves the remote cursor', async () => {
        globalThis.RTCPeerConnection = FakePeerConnection
        let { item, fast } = await connected()
        item.$hoverEnter(480, 300)
        assert.equal(fast.sent.length, 0)
        item.$hoverMove(480, 300)
        assert.equal(fast.sent.length, 0)
        item.$hoverMove(240, 165)
        assert.deepEqual(fast.sent.at(-1), { t: 'mm', x: 0.25, y: 0.25 })
        // the item moved under a still pointer: the same point of the scene is no move
        item.x = 40
        item.$hoverMove(200, 165)
        assert.equal(fast.sent.length, 1)
        item.$hoverMove(201, 165)
        assert.equal(fast.sent.length, 2)
        // a press records the point: a move at it again is no move
        item.$mousePress(300, 200, 1)
        item.$mouseMove(300, 200)
        assert.equal(fast.sent.length, 2)
        item.stop()
        item.destroy()
    })

    test(name + ': the feedback of the bitrate controller goes every 250 ms', async () => {
        globalThis.RTCPeerConnection = FakePeerConnection
        let { item, control } = await connected()
        await new Promise((resolve) => setTimeout(resolve, 300))
        let feedback = control.sent.filter((m) => m.t === 'fb')
        assert.ok(feedback.length >= 1)
        assert.deepEqual(feedback[0], { t: 'fb', q: 0, kbps: 0, loss: 0 })
        item.stop()
        let count = control.sent.length
        await new Promise((resolve) => setTimeout(resolve, 300))
        assert.equal(control.sent.length, count)
        item.destroy()
    })

    test(name + ': an error of the helper refuses, without RTCPeerConnection the browser cannot', async () => {
        globalThis.RTCPeerConnection = FakePeerConnection
        let { item } = screen()
        item.start()
        item.deliverSignal({ type: 'error', message: 'refused' })
        await tick()
        assert.equal(item.connectionState, 'refused')
        delete globalThis.RTCPeerConnection
        item.start()
        item.deliverSignal({ type: 'welcome', iceServers: [] })
        await tick()
        assert.equal(item.connectionState, 'unsupported')
        item.deliverSignal('not json')
        item.destroy()
    })
}

for(let [name, make] of runtimes) cases(name, make())
