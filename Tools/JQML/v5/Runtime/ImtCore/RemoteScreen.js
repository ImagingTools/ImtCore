// RemoteScreen (ImtCore): the screen of a remote computer over WebRTC, the viewer of the Agentino desktop helper
// (AgentinoDesktopHost). The item does not reach the helper itself: signaling goes through QML. start() emits
// outgoingSignal({"type":"hello"}), the page sends what outgoingSignal gives to the helper (Agentino: GraphQL) and hands
// what comes back to deliverSignal(); the helper answers with welcome and an offer, candidates go both ways. Video,
// input and timing then go over the peer connection:
// - the video is shown fitted into the item; the remote cursor is drawn over it, or is the local cursor while controlling;
// - presses, moves, the wheel and keys (by KeyboardEvent.code) go to the remote computer while the item may control it:
//   controlEnabled and not viewOnly (the helper's own word in welcome and format). The item takes the press, so it
//   gets the keys with the active focus; keys are released when it loses the focus or the page is hidden;
// - the monitors of the remote computer come with every format; selectMonitor() shows another one (to every viewer
//   of the session: they share one capture);
// - the clipboard text goes both ways while the item may control: a copy on the remote computer is put on the local
//   clipboard (remoteClipboard has it too), the local text goes when the item gets the focus, the pointer or the page
//   comes back (the browser asks the user once whether the page may read the clipboard); sendClipboard() sends any text;
// - frame timings ("f", "fp") and clock pings give the latency; every 250 ms the queueing delay goes back ("fb") for
//   the helper's bitrate controller.
const engine = require('../Core/engine')
const { defineType } = require('../Core/type')
const { Item } = require('../QtQuick/Item')

const nowMs = () => performance.timeOrigin + performance.now()

// Qt::MouseButton -> MouseEvent.button, what the helper takes
const DOM_BUTTONS = { 1: 0, 4: 1, 2: 2, 8: 3, 16: 4 }

const MAX_TIMINGS = 600

// a larger text would not fit into one message of the data channel (the helper takes as much)
const MAX_CLIPBOARD_BYTES = 128 * 1024

// texts that differ only in their line ends are the same text (Windows ends lines with CR LF)
const sameText = (a, b) => typeof a === 'string' && typeof b === 'string' && a.replace(/\r\n/g, '\n') === b.replace(/\r\n/g, '\n')

// the bytes of the text in UTF-8, as the helper counts them
function utf8Length(text){
    let length = 0
    for(let char of text){
        let code = char.codePointAt(0)
        length += code < 0x80 ? 1 : code < 0x800 ? 2 : code < 0x10000 ? 3 : 4
    }
    return length
}

const browserClipboard = () => (typeof navigator !== 'undefined' && navigator.clipboard ? navigator.clipboard : null)

// the ICE servers of the helper's welcome as RTCPeerConnection takes them: a URL, or an RTCIceServer (TURN with its
// credentials); anything else is left out
function iceServerList(servers){
    let list = []
    for(let server of servers){
        if(typeof server === 'string' && server){
            list.push({ urls: server })
        } else if(server && typeof server === 'object' && typeof server.urls === 'string' && server.urls){
            let item = { urls: server.urls }
            if(typeof server.username === 'string' && server.username){
                item.username = server.username
                item.credential = typeof server.credential === 'string' ? server.credential : ''
            }
            list.push(item)
        }
    }
    return list
}

// the monitors of the helper's format as the item gives them; what is not a monitor is left out
function monitorList(monitors){
    let list = []
    if(!Array.isArray(monitors)) return list
    for(let monitor of monitors){
        if(!monitor || typeof monitor !== 'object') continue
        let width = monitor.w | 0, height = monitor.h | 0
        if(width <= 0 || height <= 0) continue
        list.push({
            name: typeof monitor.name === 'string' ? monitor.name : '',
            x: monitor.x | 0,
            y: monitor.y | 0,
            width,
            height,
            primary: !!monitor.primary,
        })
    }
    return list
}

function percentile(values, p){
    if(!values.length) return null
    let sorted = [...values].sort((a, b) => a - b)
    return sorted[Math.min(sorted.length - 1, Math.floor(p * sorted.length))]
}

class RemoteScreen extends Item {
    constructor(parent = null){
        super(null)
        this.$pc = null
        this.$control = null
        this.$fast = null
        this.$queue = Promise.resolve()
        this.$format = null
        this.$hostStats = {}
        this.$cursorShape = null        // { canvas, w, h, hx, hy }, the cursor css and its scaled hot spot
        this.$cursorCss = null
        this.$cursorPos = { x: 0, y: 0, v: false }
        this.$pointerInside = false
        this.$lastPointer = null        // the last point of the local pointer in the scene
        this.$wheelRemainder = { x: 0, y: 0 }
        this.$timers = []
        this.$reconnectTimer = null
        this.$stopped = true
        this.$resetMeasurements()
        this.$video = null
        this.$cursorImage = null
        this.$onVisibility = null
        this.$onWindowFocus = null
        this.$clipboardText = null      // the text both computers have, as far as the item knows
        if(this.$dom){
            let video = document.createElement('video')
            video.muted = true
            video.autoplay = true
            video.playsInline = true
            video.style.cssText = 'position:absolute;left:0;top:0;width:100%;height:100%;object-fit:contain;pointer-events:none;'
            video.addEventListener('resize', () => this.$applyCursor())
            this.$dom.appendChild(video)
            this.$video = video
            let image = document.createElement('img')
            image.style.cssText = 'position:absolute;left:0;top:0;pointer-events:none;display:none;'
            image.alt = ''
            this.$dom.appendChild(image)
            this.$cursorImage = image
            this.$onVisibility = () => { if(document.hidden) this.releaseKeys() }
            document.addEventListener('visibilitychange', this.$onVisibility)
            this.$onWindowFocus = () => { if(this.$v[Item.ACTIVEFOCUS]) this.$pullClipboard() }
            window.addEventListener('focus', this.$onWindowFocus)
        }
        if(parent) this.$setParent(parent)
    }

    // ---- signaling --------------------------------------------------------------------------------

    // a new connection: the helper makes a new session for the hello and drops the one before
    start(){
        this.$closePeer()
        this.$stopped = false
        this.$setState('signaling')
        this.$emitSignal({ type: 'hello' })
    }

    // the connection closed here; closing the session on the helper is the page's work
    stop(){
        this.$stopped = true
        this.$closePeer()
        this.$setState('closed')
    }

    // a message of the helper: an object or its JSON. In order: a candidate must not overtake the offer
    deliverSignal(data){
        let message = data
        if(typeof data === 'string'){
            try {
                message = JSON.parse(data)
            } catch(error){
                console.warn('JQML: RemoteScreen: a signal that is not JSON')
                return
            }
        }
        if(!message || typeof message !== 'object') return
        this.$queue = this.$queue.then(() => this.$onSignal(message)).catch((error) => console.warn('JQML: RemoteScreen:', error))
    }

    async $onSignal(message){
        if(this.$f & engine.DESTROYED || this.$stopped) return
        switch(message.type){
        case 'welcome':
            this.$setViewOnly(!!message.viewOnly)
            this.$createPeer(Array.isArray(message.iceServers) ? message.iceServers : [])
            break
        case 'offer': {
            let pc = this.$pc
            if(!pc) return
            await pc.setRemoteDescription({ type: 'offer', sdp: message.sdp })
            let answer = await pc.createAnswer()
            await pc.setLocalDescription(answer)
            if(pc === this.$pc) this.$emitSignal({ type: 'answer', sdp: pc.localDescription.sdp })
            break
        }
        case 'candidate':
            if(!this.$pc) return
            try {
                await this.$pc.addIceCandidate({ candidate: message.candidate, sdpMid: message.mid })
            } catch(error){
                console.warn('JQML: RemoteScreen: addIceCandidate', error)
            }
            break
        case 'error':
            this.$closePeer()
            this.$stopped = true
            this.$setState('refused')
            break
        }
    }

    $emitSignal(message){
        let data = JSON.stringify(message)
        engine.batch(() => engine.emitArgs(this, RemoteScreen.SIGNAL_outgoingSignal, [data]))
    }

    $setState(state){
        engine.batch(() => {
            this.$write(RemoteScreen.CONNECTIONSTATE, state)
            this.$write(RemoteScreen.CONNECTED, state === 'connected')
        })
    }

    $setViewOnly(viewOnly){
        if(this.$v[RemoteScreen.VIEWONLY] === viewOnly) return
        engine.batch(() => this.$write(RemoteScreen.VIEWONLY, viewOnly))
        this.$applyCursor()
    }

    // ---- the peer connection ----------------------------------------------------------------------

    $createPeer(iceServers){
        this.$closePeer()
        this.$resetMeasurements()
        if(typeof RTCPeerConnection === 'undefined'){
            this.$setState('unsupported')
            return
        }
        let pc
        try {
            pc = new RTCPeerConnection({ iceServers: iceServerList(iceServers) })
        } catch(error){
            // a server the browser does not take: the local network still works without them
            console.warn('JQML: RemoteScreen: ICE servers not taken,', error)
            pc = new RTCPeerConnection()
        }
        this.$pc = pc
        this.$setState('connecting')
        pc.onicecandidate = (event) => {
            if(pc === this.$pc && event.candidate && event.candidate.candidate){
                this.$emitSignal({ type: 'candidate', candidate: event.candidate.candidate, mid: event.candidate.sdpMid })
            }
        }
        pc.ontrack = (event) => {
            if(pc !== this.$pc) return
            // shown as soon as it comes: the helper also sends playout-delay 0
            if('jitterBufferTarget' in event.receiver) event.receiver.jitterBufferTarget = 0
            else event.receiver.playoutDelayHint = 0
            let video = this.$video
            if(!video) return
            video.srcObject = event.streams[0] || new MediaStream([event.track])
            let played = video.play()
            if(played && played.catch) played.catch(() => {})
            if('requestVideoFrameCallback' in video) video.requestVideoFrameCallback((now, metadata) => this.$onVideoFrame(pc, metadata))
        }
        pc.ondatachannel = (event) => {
            if(pc !== this.$pc) return
            let channel = event.channel
            if(channel.label === 'control'){
                this.$control = channel
                channel.onopen = () => this.$startPing()
                channel.onmessage = (e) => this.$onChannelMessage(e.data)
            } else if(channel.label === 'fast'){
                this.$fast = channel
                channel.onmessage = (e) => this.$onChannelMessage(e.data)
            }
        }
        pc.onconnectionstatechange = () => {
            if(pc !== this.$pc) return
            let state = pc.connectionState
            this.$setState(state)
            if(state === 'failed') this.$scheduleReconnect(pc, 2000, null)
            // ICE takes ~30 s to call it failed (the helper went away): do not wait that long
            else if(state === 'disconnected') this.$scheduleReconnect(pc, 3000, 'disconnected')
        }
        this.$timers.push(setInterval(() => this.$sendFeedback(), 250))
        this.$timers.push(setInterval(() => this.$collectStats(), 1000))
    }

    $scheduleReconnect(pc, delay, stillIn){
        if(!this.$v[RemoteScreen.AUTORECONNECT]) return
        clearTimeout(this.$reconnectTimer)
        this.$reconnectTimer = setTimeout(() => {
            this.$reconnectTimer = null
            if(this.$f & engine.DESTROYED || this.$stopped || pc !== this.$pc) return
            if(stillIn && pc.connectionState !== stillIn) return
            this.start()
        }, delay)
    }

    $closePeer(){
        clearTimeout(this.$reconnectTimer)
        this.$reconnectTimer = null
        for(let timer of this.$timers) clearInterval(timer)
        this.$timers = []
        let pc = this.$pc
        this.$pc = null
        this.$control = null
        this.$fast = null
        if(pc){
            pc.onicecandidate = pc.ontrack = pc.ondatachannel = pc.onconnectionstatechange = null
            pc.close()
        }
        if(this.$video) this.$video.srcObject = null
        this.$cursorPos = { x: 0, y: 0, v: false }
        this.$updateCursorImage()
    }

    // what was measured on the connection before: its counters and clock would give wrong rates and delays
    $resetMeasurements(){
        this.$frames = new Map()        // rtp timestamp -> the helper's timing of the frame
        this.$pacerDelays = new Map()   // rtp timestamp -> ms the frame waited in the helper's pacer
        this.$havePacer = false
        this.$clockSamples = []
        this.$clock = { offset: null, rtt: null }
        this.$latency = []
        this.$rtcStats = {}
        this.$lastInbound = null
        this.$lastQueueMs = null
        this.$route = ''
    }

    // ---- messages of the helper -------------------------------------------------------------------

    $onChannelMessage(data){
        let message
        try {
            message = JSON.parse(data)
        } catch(error){
            return
        }
        switch(message.t){
        case 'f':
            this.$frames.set(message.r, message)
            if(this.$frames.size > MAX_TIMINGS) this.$frames.delete(this.$frames.keys().next().value)
            break
        case 'fp':
            // may come before "f": both go when the frame is handed over, from different threads
            this.$havePacer = true
            this.$pacerDelays.set(message.r, message.p)
            if(this.$pacerDelays.size > MAX_TIMINGS) this.$pacerDelays.delete(this.$pacerDelays.keys().next().value)
            break
        case 'pong': {
            let rtt = nowMs() - message.c
            this.$clockSamples.push({ rtt, offset: message.h - (message.c + rtt / 2) })
            if(this.$clockSamples.length > 20) this.$clockSamples.shift()
            // the sample with the smallest round trip has the smallest error of the offset
            let best = this.$clockSamples.reduce((a, b) => (b.rtt < a.rtt ? b : a))
            this.$clock = { offset: best.offset, rtt }
            break
        }
        case 'format': {
            this.$format = message
            let monitors = monitorList(message.monitors)
            let monitor = Number.isInteger(message.monitor) && message.monitor < monitors.length ? message.monitor : -1
            engine.batch(() => {
                this.$write(RemoteScreen.REMOTEWIDTH, message.cw | 0)
                this.$write(RemoteScreen.REMOTEHEIGHT, message.ch | 0)
                if(JSON.stringify(monitors) !== JSON.stringify(this.$v[RemoteScreen.MONITORS])) this.$write(RemoteScreen.MONITORS, monitors)
                this.$write(RemoteScreen.MONITOR, monitor)
            })
            this.$setViewOnly(!!message.viewOnly)
            this.$applyCursor()
            break
        }
        case 'stats':
            this.$hostStats = message
            break
        case 'cursor':
            this.$buildCursor(message)
            break
        case 'cp':
            this.$cursorPos = message
            this.$updateCursorImage()
            break
        case 'clip':
            if(typeof message.text !== 'string') break
            this.$clipboardText = message.text
            engine.batch(() => this.$write(RemoteScreen.REMOTECLIPBOARD, message.text))
            if(this.$v[RemoteScreen.CLIPBOARDSYNC]){
                let clipboard = browserClipboard()
                // without the focus of the page the browser refuses: the text stays in remoteClipboard
                if(clipboard && clipboard.writeText) clipboard.writeText(message.text).catch(() => {})
            }
            break
        }
    }

    $startPing(){
        let control = this.$control
        let ping = () => {
            if(control === this.$control) this.$sendControl({ t: 'ping', c: nowMs() })
        }
        // a burst first for a quick estimate of the offset, then once a second
        for(let i = 0; i < 5; ++i) setTimeout(ping, i * 100)
        this.$timers.push(setInterval(ping, 1000))
    }

    $sendControl(message){
        let channel = this.$control
        if(!channel || channel.readyState !== 'open') return false
        channel.send(JSON.stringify(message))
        return true
    }

    $sendFast(message){
        let channel = this.$fast
        if(channel && channel.readyState === 'open') channel.send(JSON.stringify(message))
    }

    // ---- latency and the feedback of the bitrate controller ---------------------------------------

    $onVideoFrame(pc, metadata){
        if(pc !== this.$pc || !this.$video) return
        let frame = this.$frames.get(metadata.rtpTimestamp)
        if(frame && this.$clock.offset !== null){
            let captureLocal = frame.c - this.$clock.offset
            let display = performance.timeOrigin + metadata.expectedDisplayTime
            let receive = metadata.receiveTime !== undefined ? performance.timeOrigin + metadata.receiveTime : null
            this.$latency.push({
                at: nowMs(),
                total: display - captureLocal,
                host: frame.h,
                network: receive !== null ? receive - (captureLocal + frame.h) : null,
                r: metadata.rtpTimestamp,
                render: receive !== null ? display - receive : null,
            })
            if(this.$latency.length > MAX_TIMINGS) this.$latency.shift()
        }
        this.$video.requestVideoFrameCallback((now, next) => this.$onVideoFrame(pc, next))
    }

    // the wait of the frame in the helper's own pacer: 0 without pacing, undefined while its "fp" has not come
    $pacerOf(sample){
        return this.$havePacer ? this.$pacerDelays.get(sample.r) : 0
    }

    // the network path without the pacer: what congestion shows in
    $pathOf(sample){
        let pacer = this.$pacerOf(sample)
        return sample.network !== null && pacer !== undefined ? sample.network - pacer : null
    }

    // the queueing delay: the path delay now over its least of the last 10 s (the clock offset cancels out). The
    // feedback goes without frames too: else the helper falls back to the browser's REMB, far too low on a still screen
    $sendFeedback(){
        let now = nowMs()
        let network = this.$latency.filter((s) => s.at >= now - 10000 && this.$pathOf(s) !== null)
        let recent = network.filter((s) => s.at >= now - 500).map((s) => this.$pathOf(s))
        // a still screen sends a few frames a second: the last ones of 2 s
        if(recent.length < 3) recent = network.filter((s) => s.at >= now - 2000).slice(-3).map((s) => this.$pathOf(s))
        let queueMs = recent.length ? percentile(recent, 0.5) - Math.min(...network.map((s) => this.$pathOf(s))) : 0
        let stats = this.$rtcStats
        this.$sendControl({ t: 'fb', q: Math.round(queueMs * 10) / 10, kbps: stats.kbps || 0, loss: stats.lossRatio || 0 })
        this.$lastQueueMs = queueMs
    }

    $latencySummary(windowMs){
        let since = nowMs() - windowMs
        let samples = this.$latency.filter((s) => s.at >= since)
        let pick = (get) => samples.map(get).filter((v) => v !== null && v !== undefined && Number.isFinite(v))
        let total = pick((s) => s.total)
        return {
            frames: samples.length,
            median: percentile(total, 0.5),
            p95: percentile(total, 0.95),
            host: percentile(pick((s) => s.host), 0.5),
            network: percentile(pick((s) => s.network), 0.5),
            pacer: percentile(pick((s) => this.$pacerOf(s)), 0.5),
            path: percentile(pick((s) => this.$pathOf(s)), 0.5),
            render: percentile(pick((s) => s.render), 0.5),
        }
    }

    async $collectStats(){
        let pc = this.$pc
        if(!pc) return
        let report = await pc.getStats()
        if(pc !== this.$pc) return
        let inbound = null
        let pairId = null
        let byId = new Map()
        report.forEach((s) => {
            byId.set(s.id, s)
            if(s.type === 'inbound-rtp' && s.kind === 'video') inbound = s
            if(s.type === 'transport' && s.selectedCandidatePairId) pairId = s.selectedCandidatePairId
        })
        let stats = {}
        if(inbound){
            let previous = this.$lastInbound
            stats = {
                width: inbound.frameWidth, height: inbound.frameHeight, fps: inbound.framesPerSecond,
                decoder: inbound.decoderImplementation, hardwareDecoder: inbound.powerEfficientDecoder,
                packetsLost: inbound.packetsLost, framesDropped: inbound.framesDropped, kbps: null, lossRatio: 0,
            }
            if(previous){
                let seconds = (inbound.timestamp - previous.timestamp) / 1000
                stats.kbps = seconds > 0 ? ((inbound.bytesReceived - previous.bytesReceived) * 8) / seconds / 1000 : null
                // losses that NACK repaired are not in packetsLost: the NACKs count too
                let packets = inbound.packetsReceived - previous.packetsReceived
                let lost = Math.max(0, inbound.packetsLost - previous.packetsLost)
                let nacks = (inbound.nackCount || 0) - (previous.nackCount || 0)
                stats.lossRatio = packets + lost > 0 ? Math.min(1, (lost + nacks) / (packets + lost)) : 0
            }
            this.$lastInbound = inbound
        }
        let pair = pairId ? byId.get(pairId) : null
        if(pair){
            let local = byId.get(pair.localCandidateId)
            let remote = byId.get(pair.remoteCandidateId)
            stats.rttMs = pair.currentRoundTripTime !== undefined ? pair.currentRoundTripTime * 1000 : null
            this.$route = local && remote ? local.candidateType + '/' + local.protocol + ' - ' + remote.candidateType : ''
        }
        this.$rtcStats = stats
        let latency = this.$latencySummary(3000)
        let host = this.$hostStats
        let format = this.$format || {}
        engine.batch(() => {
            this.$write(RemoteScreen.ROUTE, this.$route)
            this.$write(RemoteScreen.STATISTICS, {
                latencyMs: latency.median, latencyP95Ms: latency.p95, hostMs: latency.host, networkMs: latency.network,
                renderMs: latency.render, queueMs: this.$lastQueueMs, pingMs: this.$clock.rtt,
                width: stats.width || 0, height: stats.height || 0, fps: stats.fps || 0, kbps: stats.kbps,
                targetKbps: host.target ? host.target / 1000 : null, lossRatio: stats.lossRatio || 0, rttMs: stats.rttMs,
                encoder: format.encoder || '', hardwareEncoder: !!format.hw, decoder: stats.decoder || '', route: this.$route,
            })
        })
    }

    // what the viewer measured over the last 10 s, for a problem report
    report(){
        let latency = this.$latencySummary(10000)
        return {
            when: new Date().toISOString(),
            state: this.$v[RemoteScreen.CONNECTIONSTATE],
            route: this.$route,
            latencyMs: Object.assign({ queue: this.$lastQueueMs }, latency),
            pingRttMs: this.$clock.rtt,
            video: this.$rtcStats,
            host: this.$hostStats,
            format: this.$format,
            userAgent: typeof navigator !== 'undefined' ? navigator.userAgent : '',
        }
    }

    // ---- the remote cursor ------------------------------------------------------------------------

    $buildCursor(message){
        if(typeof document === 'undefined') return
        let bytes = Uint8ClampedArray.from(atob(message.d), (c) => c.charCodeAt(0))
        if(!message.w || !message.h || bytes.length !== message.w * message.h * 4) return
        let canvas = document.createElement('canvas')
        canvas.width = message.w
        canvas.height = message.h
        canvas.getContext('2d').putImageData(new ImageData(bytes, message.w, message.h), 0, 0)
        this.$cursorShape = { canvas, w: message.w, h: message.h, hx: message.hx, hy: message.hy }
        this.$applyCursor()
    }

    // the rectangle the video is shown in, in the coordinates of the item (object-fit: contain)
    $contentRect(){
        let video = this.$video
        let width = video && video.videoWidth ? video.videoWidth : this.$format ? this.$format.cw : 0
        let height = video && video.videoHeight ? video.videoHeight : this.$format ? this.$format.ch : 0
        let w = this.$v[Item.WIDTH], h = this.$v[Item.HEIGHT]
        if(!width || !height || w <= 0 || h <= 0) return null
        let scale = Math.min(w / width, h / height)
        let cw = width * scale, ch = height * scale
        return { x: (w - cw) / 2, y: (h - ch) / 2, width: cw, height: ch }
    }

    // the shape scaled as the desktop is: a remote pixel to CSS pixels
    $applyCursor(){
        let shape = this.$cursorShape
        let css = null
        if(shape && this.$cursorImage){
            let rect = this.$contentRect()
            let desktopWidth = this.$format ? this.$format.cw : 0
            let scale = rect && desktopWidth ? rect.width / desktopWidth : 1
            let w = Math.max(1, Math.round(shape.w * scale))
            let h = Math.max(1, Math.round(shape.h * scale))
            let scaled = document.createElement('canvas')
            scaled.width = w
            scaled.height = h
            let context = scaled.getContext('2d')
            context.imageSmoothingEnabled = scale < 1
            context.drawImage(shape.canvas, 0, 0, w, h)
            let url = scaled.toDataURL('image/png')
            shape.hotX = Math.round(shape.hx * scale)
            shape.hotY = Math.round(shape.hy * scale)
            let image = this.$cursorImage
            image.src = url
            image.style.width = w + 'px'
            image.style.height = h + 'px'
            // Chrome takes no CSS cursor above 128 px
            if(w <= 128 && h <= 128) css = 'url(' + url + ') ' + shape.hotX + ' ' + shape.hotY + ', default'
        }
        this.$cursorCss = css
        this.$updateCursorImage()
        // the cursor of the pointer over the item changes with the next hover
        require('../QtQuick/PointerDelivery').queueHover()
    }

    // the remote position is drawn unless the local pointer, inside and controlling, has the remote shape
    $updateCursorImage(){
        let image = this.$cursorImage
        if(!image) return
        let shape = this.$cursorShape
        let rect = this.$contentRect()
        let show = !!shape && !!rect && this.$cursorPos.v && !(this.$canControl() && this.$pointerInside && this.$cursorCss)
        image.style.display = show ? '' : 'none'
        if(!show) return
        image.style.left = (rect.x + this.$cursorPos.x * rect.width - (shape.hotX || 0)) + 'px'
        image.style.top = (rect.y + this.$cursorPos.y * rect.height - (shape.hotY || 0)) + 'px'
    }

    $cursor(){
        return this.$canControl() && this.$cursorCss ? this.$cursorCss : null
    }

    // ---- input ------------------------------------------------------------------------------------

    $canControl(){
        return this.$v[RemoteScreen.CONTROLENABLED] && !this.$v[RemoteScreen.VIEWONLY] && !!this.$pc
    }

    // a point of the item to the desktop (0..1 of its width and height), clamped to the video
    $remotePoint(x, y){
        let rect = this.$contentRect()
        if(!rect) return null
        let clamp = (v) => Math.min(1, Math.max(0, v))
        return { x: clamp((x - rect.x) / rect.width), y: clamp((y - rect.y) / rect.height) }
    }

    // The runtime delivers the hover again at a pointer that stands still (a scene change, a new shape of the remote
    // cursor). Only a pointer that moved in the scene may move the remote cursor: a repeated move would take the
    // cursor from the user of the remote computer and put it back where the operator's pointer rests.
    $pointerMoved(x, y){
        let origin = require('../QtQuick/PointerDelivery').scenePos(this)
        let point = { x: x + origin.x, y: y + origin.y }
        let last = this.$lastPointer
        this.$lastPointer = point
        return !!last && (last.x !== point.x || last.y !== point.y)
    }

    $sendMove(x, y){
        if(!this.$pointerMoved(x, y) || !this.$canControl()) return
        let p = this.$remotePoint(x, y)
        if(p) this.$sendFast({ t: 'mm', x: p.x, y: p.y })
    }

    // the press is taken whether or not the item controls: the keys come with the focus, no context menu opens
    $mousePress(x, y, button){
        this.$pointerMoved(x, y)
        this.forceActiveFocus()
        if(this.$canControl()){
            let p = this.$remotePoint(x, y)
            if(p) this.$sendControl({ t: 'md', b: DOM_BUTTONS[button] || 0, x: p.x, y: p.y })
        }
        return true
    }

    $mouseMove(x, y){
        this.$sendMove(x, y)
    }

    $mouseRelease(x, y, button){
        this.$pointerMoved(x, y)
        if(!this.$canControl()) return
        let p = this.$remotePoint(x, y)
        if(p) this.$sendControl({ t: 'mu', b: DOM_BUTTONS[button] || 0, x: p.x, y: p.y })
    }

    $acceptsHover(){
        return true
    }

    $hoverEnter(x, y){
        if(this.$v[Item.ACTIVEFOCUS]) this.$pullClipboard()
        this.$pointerInside = true
        this.$updateCursorImage()
        this.$sendMove(x, y)
    }

    $hoverMove(x, y){
        this.$sendMove(x, y)
    }

    $hoverLeave(){
        this.$pointerInside = false
        this.$updateCursorImage()
    }

    // Windows takes 120 a notch, as angleDelta; the pixels of a touchpad are kept to their fractions
    $wheel(x, y, angleDelta, pixelDelta){
        if(!this.$canControl()) return false
        let fine = pixelDelta && (pixelDelta.x || pixelDelta.y)
        this.$wheelRemainder.x += fine ? -pixelDelta.x * 1.2 : -angleDelta.x
        this.$wheelRemainder.y += fine ? pixelDelta.y * 1.2 : angleDelta.y
        let dx = Math.trunc(this.$wheelRemainder.x)
        let dy = Math.trunc(this.$wheelRemainder.y)
        this.$wheelRemainder.x -= dx
        this.$wheelRemainder.y -= dy
        if(dx || dy) this.$sendControl({ t: 'wh', dx, dy })
        return true
    }

    // the keys by their place (KeyboardEvent.code), the repeats too: Windows does not repeat keys put in
    $keyEvent(event, kind){
        if(!this.$canControl() || !event.$code) return 0
        this.$sendControl({ t: kind === 'pressed' ? 'kd' : 'ku', code: event.$code })
        return require('../QtQuick/KeyDelivery').ACCEPTED
    }

    $focusEvent(active){
        if(!active) this.releaseKeys()
        else this.$pullClipboard()
    }

    // the local clipboard text, when it is new, goes to the remote computer
    $pullClipboard(){
        if(!this.$v[RemoteScreen.CLIPBOARDSYNC] || !this.$canControl()) return
        let clipboard = browserClipboard()
        if(!clipboard || !clipboard.readText) return
        clipboard.readText().then((text) => {
            if(text && !sameText(text, this.$clipboardText)) this.sendClipboard(text)
        }).catch(() => {})
    }

    // the text onto the clipboard of the remote computer; false when the item may not control or the text is too long
    sendClipboard(text){
        if(typeof text !== 'string' || !text || !this.$canControl()) return false
        if(utf8Length(text) > MAX_CLIPBOARD_BYTES) return false
        if(!this.$sendControl({ t: 'clip', text })) return false
        this.$clipboardText = text
        return true
    }

    // the keys and buttons held on the remote computer go up
    releaseKeys(){
        this.$sendControl({ t: 'release' })
    }

    // a key frame at once, for a picture broken by losses
    requestKeyFrame(){
        this.$sendControl({ t: 'key' })
    }

    // another monitor of the remote computer (an index of monitors, -1: the primary one); false when not connected
    selectMonitor(index){
        if(!Number.isInteger(index) || index < -1) return false
        return this.$sendControl({ t: 'monitor', index })
    }

    // the page in full screen; there Win, Alt+Tab and Esc go to the remote computer (Keyboard Lock, secure pages)
    toggleFullScreen(){
        if(typeof document === 'undefined') return
        if(document.fullscreenElement){
            document.exitFullscreen().catch(() => {})
            return
        }
        document.documentElement.requestFullscreen().then(() => {
            if(navigator.keyboard && navigator.keyboard.lock) navigator.keyboard.lock().catch(() => {})
            this.forceActiveFocus()
        }).catch(() => {})
    }

    $write(id, value){
        let old = this.$v[id]
        super.$write(id, value)
        if((id === Item.WIDTH || id === Item.HEIGHT) && old !== this.$v[id]) this.$applyCursor()
    }

    $disposeNative(){
        this.$stopped = true
        this.$closePeer()
        if(this.$onVisibility) document.removeEventListener('visibilitychange', this.$onVisibility)
        this.$onVisibility = null
        if(this.$onWindowFocus) window.removeEventListener('focus', this.$onWindowFocus)
        this.$onWindowFocus = null
        this.$video = null
        this.$cursorImage = null
        super.$disposeNative()
    }
}

defineType(RemoteScreen, {
    props: {
        // the item may control the remote computer (when the helper lets it: viewOnly)
        controlEnabled: {
            kind: 'bool',
            initial: true,
            effect(item, value){
                if(!value) item.releaseKeys()
                item.$applyCursor()
            },
        },
        // the clipboard text goes both ways (while the item may control)
        clipboardSync: { kind: 'bool', initial: true },
        // the last text copied on the remote computer
        remoteClipboard: { kind: 'string', readonly: true, initial: '' },
        // a connection lost is made again (start)
        autoReconnect: { kind: 'bool', initial: true },
        // idle, signaling, connecting, connected, disconnected, failed, closed, refused, unsupported
        connectionState: { kind: 'string', readonly: true, initial: 'idle' },
        connected: { kind: 'bool', readonly: true },
        viewOnly: { kind: 'bool', readonly: true },
        remoteWidth: { kind: 'int', readonly: true },
        remoteHeight: { kind: 'int', readonly: true },
        // the monitors of the remote computer: [{ name, x, y, width, height, primary }], null until the helper says;
        // monitor is the index of the one shown
        monitors: { kind: 'var', readonly: true, initial: null },
        monitor: { kind: 'int', readonly: true, initial: -1 },
        route: { kind: 'string', readonly: true },
        // latencyMs, latencyP95Ms, fps, kbps, targetKbps, width, height, lossRatio, rttMs, encoder, decoder, route, ...
        statistics: { kind: 'var', readonly: true },
    },
    signals: ['outgoingSignal(data)'],
})

module.exports = { RemoteScreen }
