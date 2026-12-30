// Signals, bindings and the update phase of the runtime.
//
// One link per subscription: a Link for a connection or a QML handler, a DepLink for a binding dependency, which
// is also chained in the binding's dependency list. The subscribers of (source, signal) are a doubly linked list;
// source.$subs holds [signal, head, signal, head, ...] and the tail of a list is its head's prevSub.
// Emission order: geometry listeners (QQuickItemChangeListener), bindings of a bindable property
// (QPropertyObserver), then every other subscriber
// in the order it connected (QQmlNotifier).

const PRIORITY_GEOMETRY = 2
const PRIORITY_CROSS = 1
const PRIORITY_HANDLER = -1
const PRIORITY_NORMAL = 0


// object flags
const DESTROYED = 1
const BLOCKED = 2
const COMPLETED = 4
const DELETING = 8         // in a tree being destroyed (QQmlData::isQueuedForDeletion): no bindings, no guard notifications
const DELETE_LATER = 16    // its delete is posted (QObjectPrivate::deleteLaterCalled)
const LEFT_PARENT = 32     // no longer in the children of its $parent (leaveTogether)

// binding flags
const EVALUATING = 1
const UPDATING = 2
const DISPOSED = 4
const PENDING = 8          // created, not enabled yet (QQmlData pending binding bit)
const SETTER = 16          // written like a C++ setter (anchors), not like a QML binding
const PARITY = 32          // flips on every evaluation; a dependency marked with the other value was not read again
const DEPTH = 64           // nesting of updates, two bits: an anchor update may nest up to three levels

const stats = { bindings: 0, evaluations: 0, links: 0 }

// link flags
const GEOMETRY = 1      // runs before the other subscribers (PRIORITY_GEOMETRY)
const DEAD = 2          // unsubscribed, or its source is destroyed
const DEP = 4           // a DepLink
const SEEN = 8          // a DepLink read in the evaluation of the binding's current PARITY

// fn(receiver, ...args), or for a QML handler fn(receiver, scope, ...args)
class Link {
    constructor(source, signal, flags, fn, receiver, scope){
        this.source = source
        this.signal = signal
        this.flags = flags
        this.fn = fn
        this.receiver = receiver
        this.scope = scope
        this.prevSub = null
        this.nextSub = null
    }
}

// what a binding read: it is evaluated again when (source, signal) is emitted
class DepLink {
    constructor(source, signal, binding){
        this.source = source
        this.signal = signal
        this.flags = DEP
        this.binding = binding
        this.prevSub = null
        this.nextSub = null
        this.nextDep = null
    }
}

// Small objects only pay for the dense pairs. Index high-cardinality sources once
// the linear scan exceeds 32 distinct signals (not 32 handlers of one signal).
const INDEXED_SLOTS = 64
const FEW_SLOTS = 8
const slotIndexes = new WeakMap()

function slotOf(subs, signal){
    if(subs.length > INDEXED_SLOTS) return slotIndexes.get(subs).get(signal) ?? -1
    for(let i = 0; i < subs.length; i += 2){
        if(subs[i] === signal) return i
    }
    return -1
}

function headOf(obj, signal){
    let subs = obj.$subs
    if(!subs) return null
    let i = slotOf(subs, signal)
    return i < 0 ? null : subs[i + 1]
}

// push() would reserve about 16 slots on most objects, which have a few signals subscribed to; an object with more gets them
function addSlot(source, subs, signal, link){
    let size = subs ? subs.length : 0
    if(size >= INDEXED_SLOTS){
        let index = slotIndexes.get(subs)
        if(!index){
            index = new Map()
            for(let i = 0; i < size; i += 2) index.set(subs[i], i)
            slotIndexes.set(subs, index)
        }
        index.set(signal, size)
        subs.push(signal, link)
        return
    }
    if(size >= FEW_SLOTS){
        subs.push(signal, link)
        return
    }
    let grown = new Array(size + 2)
    for(let i = 0; i < size; i++) grown[i] = subs[i]
    grown[size] = signal
    grown[size + 1] = link
    source.$subs = grown
}

function subscribe(link){
    let source = link.source
    let subs = source.$subs
    let i = subs ? slotOf(subs, link.signal) : -1
    if(i < 0){
        link.prevSub = link
        addSlot(source, subs, link.signal, link)
    } else {
        let head = subs[i + 1]
        let tail = head.prevSub
        tail.nextSub = link
        link.prevSub = tail
        head.prevSub = link
    }
    if(!(link.flags & DEP) && source.$disconnectIndex){
        const index = source.$disconnectIndex.get(link.signal)
        if(index) indexConnection(index, link)
    }
    stats.links++
    return link
}

// An owned connection is reachable from both ends. Retire it from the receiver
// even when the sender dies first or a caller unsubscribes by handle.
function retire(link){
    link.flags |= DEAD
    stats.links--
    if(link.flags & DEP) return
    if(link.owner){
        link.owner.$inbound.delete(link)
        link.owner = null
    }
    const index = link.source.$disconnectIndex?.get(link.signal)
    if(index){
        const entry = index.get(link.fn)
        if(entry === link) index.delete(link.fn)
        else if(entry instanceof Set){
            entry.delete(link)
            if(!entry.size) index.delete(link.fn)
        }
        if(!index.size) link.source.$disconnectIndex.delete(link.signal)
    }
}

function unsubscribe(link){
    if(link.flags & DEAD) return
    retire(link)
    let source = link.source
    if(source.$f & DESTROYED || !source.$subs) return
    let subs = source.$subs
    let i = slotOf(subs, link.signal)
    if(i < 0) return
    let head = subs[i + 1]
    let next = link.nextSub
    if(link === head){
        if(next){
            next.prevSub = link.prevSub
            subs[i + 1] = next
        } else if(subs.length > INDEXED_SLOTS){
            // Slot order is private. The linked list within each signal keeps emission order.
            const index = slotIndexes.get(subs)
            const last = subs.length - 2
            index.delete(link.signal)
            if(i !== last){
                subs[i] = subs[last]
                subs[i + 1] = subs[last + 1]
                index.set(subs[i], i)
            }
            subs.length = last
            if(last === INDEXED_SLOTS) slotIndexes.delete(subs)
        } else {
            subs.splice(i, 2)
        }
    } else {
        link.prevSub.nextSub = next
        if(next) next.prevSub = link.prevSub
        else head.prevSub = link.prevSub
    }
}

// Most signals are disconnected from the head, or by handle. Only index a
// signal after a long search. Preserve insertion order for duplicate callbacks.
function indexConnection(index, link){
    const first = index.get(link.fn)
    if(!first) index.set(link.fn, link)
    else if(first instanceof Link) index.set(link.fn, new Set([first, link]))
    else first.add(link)
}

const DISCONNECT_SCAN_LIMIT = 32

function findConnection(source, signal, head, fn, receiver){
    let index = source.$disconnectIndex?.get(signal)
    if(index){
        const entry = index.get(fn)
        if(!entry) return null
        if(entry instanceof Link) return entry.receiver === receiver ? entry : null
        for(let link of entry) if(link.receiver === receiver) return link
        return null
    }
    let visited = 0
    for(let link = head; link; link = link.nextSub){
        if(link.flags & DEP) continue
        if(++visited === DISCONNECT_SCAN_LIMIT){
            index = new Map()
            for(let item = head; item; item = item.nextSub){
                if(!(item.flags & DEP)) indexConnection(index, item)
            }
            if(!source.$disconnectIndex) source.$disconnectIndex = new Map()
            source.$disconnectIndex.set(signal, index)
        }
        if(link.fn === fn && link.receiver === receiver) return link
    }
    return null
}

// owner: the object whose destruction removes the connection (QObjectPrivate::connect with a receiver)
function connect(source, signal, fn, receiver = null, priority = PRIORITY_NORMAL, owner = null){
    let link = subscribe(new Link(source, signal, priority === PRIORITY_GEOMETRY ? GEOMETRY : 0, fn, receiver, null))
    if(owner !== null && owner !== source){
        link.owner = owner
        if(!owner.$inbound) owner.$inbound = new Set()
        owner.$inbound.add(link)
    }
    return link
}

function disconnect(source, signal, fn, receiver = null){
    const head = headOf(source, signal)
    if(!head) return false
    const link = !(head.flags & DEP) && head.fn === fn && head.receiver === receiver
        ? head : findConnection(source, signal, head, fn, receiver)
    if(!link) return false
    unsubscribe(link)
    return true
}

// obj is destroyed: the connections it receives go (a destroyed receiver is disconnected)
function dropConnections(obj){
    let inbound = obj.$inbound
    if(!inbound) return
    for(let link of inbound) unsubscribe(link)
    obj.$inbound = null
}

function connectHandler(source, signal, fn, scope){
    return subscribe(new Link(source, signal, 0, fn, source, scope))
}

// whether (obj, signal) has a live subscriber
function hasSubscribers(obj, signal){
    for(let link = headOf(obj, signal); link; link = link.nextSub){
        if(!(link.flags & DEAD)) return true
    }
    return false
}

// obj is destroyed: the bindings that read it drop their links on their next evaluation
function dropSubscribers(obj){
    let subs = obj.$subs
    if(!subs) return
    for(let i = 1; i < subs.length; i += 2){
        for(let link = subs[i]; link; link = link.nextSub){
            if(link.flags & DEAD) continue
            retire(link)
        }
    }
    obj.$subs = null
}

// ---- cleared contexts ----------------------------------------------------------------

// A scope is a QML context: its bindings and handlers stop once it is cleared. QQmlContextData::clearContext
// clears one context, clearContextRecursively also the contexts created in it (component bodies and the
// documents of the QML types built there)
const CLEARED_OWN = 1, CLEARED_TREE = 2
let anyCleared = false

function clearScope(scope, recursive){
    if(!scope || scope.$cleared === CLEARED_TREE) return
    scope.$cleared = recursive ? CLEARED_TREE : CLEARED_OWN
    anyCleared = true
}

// contexts in the order they were made: QQmlContextData::emitDestruction goes from the newest child context
let scopes = 0
function nextScope(){
    return ++scopes
}

function scopeCleared(scope){
    if(!anyCleared) return false
    if(scope.$cleared) return true
    for(let s = parentScope(scope), depth = 0; s && depth < 64; s = parentScope(s), depth++){
        if(s.$cleared === CLEARED_TREE) return true
    }
    return false
}

function parentScope(scope){
    let parent = scope.$p || (scope[0] && scope[0].$cctx) || null
    return parent === scope ? null : parent
}

// ---- errors ------------------------------------------------------------------

// QQmlDelayedError: while objects are being created (inProgressCreations > 0) a binding error is kept;
// a later successful evaluation of the binding drops it, the outermost creation prints what is left
let inProgressCreations = 0
const erroredBindings = new Map()     // binding -> message
let runningBinding = null
let runningFailed = false

function bindingError(binding, error, where){
    if(inProgressCreations > 0){
        erroredBindings.set(binding, formatError(error, where))
        if(binding === runningBinding) runningFailed = true
        return
    }
    reportError(error, where)
}

// an "Unable to assign" of the value a binding produced is a binding error too
function writeError(target, prop, error, where){
    let binding = runningBinding
    if(binding && binding.target === target && binding.prop === prop) bindingError(binding, error, where + ' (' + (binding.fn.name || 'binding') + ')')
    else reportError(error, where)
}

function formatError(error, where){
    let at = error && error.stack ? String(error.stack).split('\n')[1] : ''
    return 'JQML: ' + where + ': ' + (error && error.message ? error.message : error) + (at ? ' ' + at.trim() : '')
}

function flushErroredBindings(){
    let list = Array.from(erroredBindings.values())
    erroredBindings.clear()
    for(let message of list) console.error(message)
}

// the last errors, for window.qmlTest
const reportedErrors = []
const MAX_REPORTED_ERRORS = 200

function reportError(error, where){
    let at = error && error.stack ? String(error.stack).split('\n')[1] : ''
    let text = where + ': ' + (error && error.message ? error.message : error)
    reportedErrors.push(text)
    if(reportedErrors.length > MAX_REPORTED_ERRORS) reportedErrors.shift()
    console.error('JQML: ' + text + (at ? ' ' + at.trim() : ''))
}

// ---- update phase -------------------------------------------------------------

let depth = 0
let dirty = []
let callLater = []
let polish = []

function polishNow(item){
    let index = polish.indexOf(item)
    if(index < 0) return
    polish.splice(index, 1)
    item.$polishQueued = false
    if(!(item.$f & DESTROYED)) item.$polish()
}

function beginUpdate(){
    depth++
}

function inUpdate(){
    return depth > 0
}

function endUpdate(){
    if(--depth > 0) return
    depth++
    try {
        // Order: deferred calls, DOM writes. Polish runs with the next frame, and while one is pending the DOM waits
        // for it: a frame is rendered after its items are polished (QQuickWindow::polishItems). A delete is a posted
        // event (QObject::deleteLater), see sendPostedEvents
        do {
            while(callLater.length){
                let calls = callLater
                callLater = []
                for(let fn of calls) fn()
            }
            if(dirty.length && !polish.length){
                let items = dirty
                dirty = []
                for(let item of items){
                    let bits = item.$dirty
                    item.$dirty = 0
                    if(!(item.$f & DESTROYED)) item.$flush(bits)
                }
                if(sceneChanged) sceneChanged()
            }
        } while(callLater.length || (dirty.length && !polish.length))
    } finally {
        depth--
    }
}

function batch(fn){
    beginUpdate()
    try {
        return fn()
    } finally {
        endUpdate()
    }
}

// Called once the changed items are written to the DOM (QQuickWindowPrivate::dirtyItemList is not empty): the
// pointer delivery gives a still pointer its hover again in the next frame (flushFrameSynchronousEvents)
let sceneChanged = null

function onSceneChanged(fn){
    sceneChanged = fn
}

function markDirty(item, bits){
    if(!item.$dirty) dirty.push(item)
    item.$dirty |= bits
    if(depth === 0) batch(() => {})
}

// QQuickItem::polish(): "When the scene graph processes the request, it will call updatePolish()";
// the render loop polishes items while it prepares the next frame (doc.qt.io scene graph render loop)
function queuePolish(item){
    if(item.$polishQueued) return
    item.$polishQueued = true
    polish.push(item)
    requestFrame()
}

// QQuickWindowPrivate::polishItems with its PolishLoopDetector: an item whose polish queues a polish again, 1000 times
// in a row, gets the warning "possible QQuickItem::polish() loop"; at 10000 the loop gives up, so the frame is rendered
// ("not a fix, just a remedy so that the application can be somewhat responsive") and the items left wait for the
// next frame
const POLISH_LOOP_WARN = 1000, POLISH_LOOP_GIVE_UP = 10000
let polishNextFrame = []

function runPolish(){
    let loops = 0
    while(polish.length){
        let items = polish
        polish = []
        for(let i = 0; i < items.length; i++){
            let item = items[i]
            item.$polishQueued = false
            if(item.$f & DESTROYED) continue
            let queued = polish.length
            item.$polish()
            if(polish.length <= queued){
                loops = 0
                continue
            }
            loops++
            if(loops >= POLISH_LOOP_WARN && loops < POLISH_LOOP_WARN + 5){
                let guilty = polish[polish.length - 1]
                console.warn('JQML: ' + item.constructor.name + ': possible QQuickItem::polish() loop')
                console.warn('JQML: ' + guilty.constructor.name + ': ' + guilty.constructor.name + ' called polish() inside updatePolish() of ' + item.constructor.name)
            }
            if(loops === POLISH_LOOP_GIVE_UP){
                for(let k = i + 1; k < items.length; k++){
                    items[k].$polishQueued = true
                    polishNextFrame.push(items[k])
                }
                for(let queuedItem of polish) polishNextFrame.push(queuedItem)
                polish = []
                requestFrame()
                return
            }
        }
    }
}

// Work done once per frame (ListView: "Responding to changes in the model is usually batched
// to happen only once per frame", doc.qt.io/qt-6/qml-qtquick-listview.html)
// The frame runs before the browser paints (requestAnimationFrame); a hidden page gets no animation
// frames, so a timer runs it there
const FRAME_INTERVAL = 16
const HIDDEN_FRAME_INTERVAL = 100
let frameItems = []
let frameRequested = false
let frameHandle = 0
let frameTimer = 0

// Qt.quit(): "the application leaves the main event loop" (QCoreApplication::exit) —
// the running handler finishes, later frames and timers do not run
let stopped = false

function stop(){
    stopped = true
}

function isStopped(){
    return stopped
}

// Timers whose time has come before the frame. Qt renders a frame on the window's UpdateRequest, which
// QWindow::requestUpdate delivers with the next vsync; until then the event loop runs the timers that expire,
// a zero timer (QTimer with interval 0, a Timer of interval 0) on every pass - one that starts another, or
// itself again, runs again on the next pass. requestAnimationFrame runs right before the browser paints, and a
// setTimeout started in the same turn often comes after it, so the frame first runs the timers that are due,
// for at most TIMER_BUDGET ms (the time left to the vsync), then polishes. A timer started by the polish fires
// after the frame, as in Qt (QQuickWindow::polishItems runs in the frame, after the event loop pass).
const now = typeof performance === 'object' && performance && typeof performance.now === 'function'
    ? () => performance.now() : () => Date.now()
const TIMER_BUDGET = 8
let dueTimers = new Set()

function timerScheduled(timer, interval){
    // Zero timers are posted events. A frame can process their passes before polish,
    // but must not take them out of order or dispatch them inside a synchronous update.
    timer.$due = interval === 0 ? null : now() + interval
    dueTimers.delete(timer)
    dueTimers.add(timer)
}

function timerDone(timer){
    dueTimers.delete(timer)
}

function runDueTimers(canDispatch){
    let start = now()
    while(dueTimers.size && !stopped){
        let time = now()
        let due = []
        let posted = false
        for(let timer of dueTimers){
            if(timer.$due === null) posted = true
            else if(timer.$due <= time) due.push(timer)
        }
        if(posted && canDispatch) sendPostedEvents()
        else if(!due.length) return
        // one pass of the event loop: the timers in the order they expire, the same expiry in the order they
        // started (stable sort)
        due.sort((a, b) => a.$due - b.$due)
        for(let timer of due){
            if(dueTimers.has(timer) && timer.$due !== null && timer.$due <= time) timer.$fireNow()
        }
        if(now() - start >= TIMER_BUDGET) return
    }
}

function runFrame(){
    if(!frameRequested) return
    frameRequested = false
    if(frameHandle) cancelAnimationFrame(frameHandle)
    clearTimeout(frameTimer)
    frameHandle = frameTimer = 0
    if(stopped) return
    if(polishNextFrame.length){
        polish = polishNextFrame.concat(polish)
        polishNextFrame = []
    }
    let canDispatch = !inUpdate()
    batch(() => {
        runDueTimers(canDispatch)
        let items = frameItems
        frameItems = []
        for(let item of items){
            item.$frameQueued = false
            if(!(item.$f & DESTROYED)) item.$frame()
        }
        runPolish()
    })
}

function onFrame(){
    dispatchPostedEvents()
    runFrame()
}

function requestFrame(){
    if(frameRequested) return
    frameRequested = true
    if(typeof requestAnimationFrame !== 'function'){
        frameTimer = setTimeout(onFrame, FRAME_INTERVAL)
        return
    }
    frameHandle = requestAnimationFrame(onFrame)
    frameTimer = setTimeout(onFrame, HIDDEN_FRAME_INTERVAL)
}

// a frame, a posted event or a change not written yet is outstanding (timers are not looked at)
function hasWork(){
    return frameRequested || postedEvents.length > 0 || callLater.length > 0 || dirty.length > 0 || polish.length > 0 || polishNextFrame.length > 0 || frameItems.length > 0
}

function queueFrame(item){
    if(item.$frameQueued) return
    item.$frameQueued = true
    frameItems.push(item)
    requestFrame()
}

// Runs pending frame work now (tests, forceLayout-like calls)
function flushFrame(){
    if(frameRequested || frameItems.length || polish.length) runFrame()
}

function queueCall(fn){
    callLater.push(fn)
    if(depth === 0) batch(() => {})
}

// ---- posted events (QCoreApplication::postEvent) -----------------------------------------------------------------------
// The event loop takes the events posted before a pass in their order, never one posted in the pass itself
// (QCoreApplicationPrivate::sendPostedEvents stops at insertionOffset). Only dispatch at task boundaries:
// a batch can also start in a Promise callback, before the current task has finished.
// - a delete (QObject::deleteLater, QML destroy()): once per object (deleteLaterCalled); the object lives until then;
// - an event of the runtime (postFunction), such as the end of an asynchronous load of a component;
// - the call of the delayed calls (QQmlDelayedCallQueue::ticked), posted when the first call is asked for and none is
//   outstanding: it runs every call asked for until then, the ones asked for after it was posted too.

// a task of its own: a message of a channel, which the browser does not throttle like a nested setTimeout
let postTask = null
function makePostTask(){
    if(typeof MessageChannel === 'function'){
        let channel = new MessageChannel()
        let pending = []
        channel.port1.onmessage = () => {
            let fns = pending
            pending = []
            for(let fn of fns) fn()
        }
        // node: the port does not keep the process alive
        if(typeof channel.port1.unref === 'function') channel.port1.unref()
        return (fn) => {
            pending.push(fn)
            channel.port2.postMessage(0)
        }
    }
    return (fn) => setTimeout(fn, 0)
}

let postedEvents = []
let postedScheduled = false

function postEvent(event){
    postedEvents.push(event)
    schedulePosted()
}

// QObject::deleteLater: the object is deleted by the event loop, once
function queueDelete(obj){
    if(obj.$f & (DELETE_LATER | DESTROYED)) return
    obj.$f |= DELETE_LATER
    postEvent({ obj, fn: null })
}

// an event posted by the runtime: fn runs in a later pass, in the order of the posted events
function postFunction(fn){
    postEvent({ obj: null, fn })
}

// QQmlDelayedCallQueue::m_delayedFunctionCalls; entry: { fn, thisObject, args, guard, guarded }, fn and thisObject name
// the call (a function, or a method of an object)
let delayedCalls = []
let callbackOutstanding = false

// QQmlDelayedCallQueue::addUniquelyAndExecuteLater: a call asked for again before it ran moves to the end of the queue and
// takes the arguments of the last request; the guard is taken when the entry has none (m_objectGuard.isNull())
function postCall(fn, thisObject, args, guard){
    let index = delayedCalls.findIndex(call => call.fn === fn && call.thisObject === thisObject)
    let call
    if(index >= 0){
        call = delayedCalls[index]
        delayedCalls.splice(index, 1)
    } else {
        call = { fn, thisObject, args, guard: null, guarded: false }
    }
    delayedCalls.push(call)
    if(!call.guard || call.guard.$f & DESTROYED){
        if(guard){
            call.guard = guard
            call.guarded = true
        }
    }
    call.args = args
    if(!callbackOutstanding){
        callbackOutstanding = true
        postEvent({ obj: null, fn: null })
    }
}

// QQmlDelayedCallQueue::ticked: the calls asked for so far; what they ask for is posted again
function ticked(){
    callbackOutstanding = false
    let calls = delayedCalls
    delayedCalls = []
    for(let call of calls){
        // DelayedFunctionCall::execute: a call guarded by a deleted object is dropped
        if(call.guarded && (!call.guard || call.guard.$f & DESTROYED)) continue
        try {
            call.fn.apply(call.thisObject, call.args)
        } catch(error) {
            reportError(error, 'Qt.callLater')
        }
    }
}

function schedulePosted(){
    if(postedScheduled) return
    postedScheduled = true
    if(!postTask) postTask = makePostTask()
    postTask(runPostedTask)
}

function runPostedTask(){
    postedScheduled = false
    dispatchPostedEvents()
}

function dispatchPostedEvents(){
    if(!stopped && postedEvents.length) batch(sendPostedEvents)
}

// Many objects deleted in one pass, as the rows of a list, are mostly the children of one parent. One by one each of them is
// searched for and moves the rest of the array: they leave it together
const LEAVE_TOGETHER = 64

function leaveTogether(events){
    if(events.length < LEAVE_TOGETHER) return
    let counts = new Map()
    for(let { obj } of events){
        if(obj && !obj.$isItem && obj.$parent && !(obj.$f & DESTROYED)) counts.set(obj.$parent, (counts.get(obj.$parent) || 0) + 1)
    }
    for(let [parent, count] of counts){
        if(count < LEAVE_TOGETHER || !parent.$children) continue
        parent.$children = parent.$children.filter((child) => {
            if(child.$isItem || !(child.$f & DELETE_LATER)) return true
            child.$f |= LEFT_PARENT
            return false
        })
    }
}

function sendPostedEvents(){
    let events = postedEvents
    postedEvents = []
    leaveTogether(events)
    // Qt.quit() in an event ends the event loop after this pass: the other events of the pass still come
    for(let event of events){
        if(event.fn){
            try {
                event.fn()
            } catch(error) {
                reportError(error, 'posted event')
            }
        } else if(!event.obj) ticked()
        else if(!(event.obj.$f & DESTROYED)) event.obj.$destroyNow()
    }
    if(postedEvents.length) schedulePosted()
}

// the posted events, in the passes of the event loop that would follow, until none is left (at most rounds passes):
// for a test or a benchmark, which has no event loop between its steps
function sendPostedEventsNow(rounds = 100){
    for(let i = 0; i < rounds && postedEvents.length; i++) batch(sendPostedEvents)
}

// ---- emission ----------------------------------------------------------------

let active = null          // binding being evaluated; null while a handler runs
// of the binding being evaluated: its notify signal, the next dependency expected, the last one
let activeSignal = 0, activeCursor = null, activeTail = null
let scratch = []           // links of the emissions in progress (stack discipline)

// args: null for property change signals (a = old value, b = new value), an array for declared signals
function fire(link, args, a, b){
    if(link.flags & DEP){
        runBinding(link.binding)
        return
    }
    if(link.scope && scopeCleared(link.scope)) return
    let previous = active
    active = null
    try {
        if(link.scope !== null){
            if(args) link.fn.call(link.receiver, link.receiver, link.scope, ...args)
            else link.fn.call(link.receiver, link.receiver, link.scope, a, b)
        } else {
            if(args) link.fn.apply(link.receiver, args)
            else link.fn.call(link.receiver, a, b)
        }
    } catch(error) {
        reportError(error, 'handler of signal #' + link.signal)
    } finally {
        active = previous
    }
}

function emit(obj, signal, a, b){
    emitArgs(obj, signal, null, a, b)
}

function emitArgs(obj, signal, args, a, b, allowTail){
    if(obj.$f & (DESTROYED | BLOCKED)) return
    let head = headOf(obj, signal)
    let handler = obj.constructor.$type.handlers[signal]
    if(!head && !handler) return
    // A single endpoint has no siblings to snapshot or reorder. A setter with
    // no work after its notification can hand the next binding to the same loop.
    if(head && !handler && !head.nextSub){
        if(allowTail && depth && (head.flags & DEP)) return head.binding
        beginUpdate()
        try {
            fire(head, args, a, b)
        } finally {
            endUpdate()
        }
        return
    }

    beginUpdate()
    let start = scratch.length
    try {
        for(let link = head; link; link = link.nextSub) scratch.push(link)
        let end = scratch.length
        for(let i = start; i < end; i++){
            let link = scratch[i]
            if((link.flags & (GEOMETRY | DEAD)) === GEOMETRY) fire(link, args, a, b)
        }
        // a bindable property (QQuickItem x/y/width/height) set through its setter updates its bindings
        // (QPropertyObserver) before the notify signal; set by its own QML binding it notifies in connection order
        let bindable = obj.$bindableSignals !== undefined && obj.$bindableSignals.has(signal)
            && !(runningBinding && runningBinding.target === obj && selfSignal(runningBinding) === signal && !(runningBinding.flags & SETTER))
        if(bindable){
            for(let i = start; i < end; i++){
                let link = scratch[i]
                if((link.flags & (DEP | GEOMETRY | DEAD)) === DEP) fire(link, args, a, b)
            }
        }
        if(handler){
            let previous = active
            active = null
            try {
                if(args) handler(obj, ...args)
                else handler(obj, a, b)
            } catch(error) {
                reportError(error, obj.constructor.name + ' handler of signal #' + signal)
            } finally {
                active = previous
            }
        }
        // QQmlNotifier::emitNotify: the endpoints in the order they connected; QML handlers connect when the
        // object is created, bindings when they are first evaluated
        for(let i = start; i < end; i++){
            let link = scratch[i]
            if(!(link.flags & (GEOMETRY | DEAD)) && !(bindable && link.flags & DEP)) fire(link, args, a, b)
        }
    } finally {
        scratch.length = start
        endUpdate()
    }
}

// ---- bindings ----------------------------------------------------------------

const NO_VALUE = {}

// self is the object the expression is written in: the target itself, or the owner element
// for grouped properties (anchors.left) and aliases
class Binding {
    constructor(target, prop, fn, scope, self = target){
        this.target = target
        this.self = self
        this.prop = prop
        this.fn = fn
        this.scope = scope
        this.next = null        // next binding of the same target
        this.deps = null
        this.flags = 0
        stats.bindings++
    }
}

function selfSignal(binding){
    return binding.target.constructor.$type.props[binding.prop].signal
}

function mark(link, binding){
    link.flags = binding.flags & PARITY ? link.flags | SEEN : link.flags & ~SEEN
}

function track(obj, signal){
    let binding = active
    if(!binding) return
    if(obj === binding.target && signal === activeSignal) return

    let link = activeCursor
    if(link && link.source === obj && link.signal === signal){
        mark(link, binding)
        activeCursor = link.nextDep
        return
    }
    // A live dependency is in both lists. Search from both ends of the edge,
    // stopping when the shorter list is exhausted (wide expressions).
    let subscriber = binding.deps && headOf(obj, signal)
    for(link = binding.deps; link && subscriber; link = link.nextDep, subscriber = subscriber.nextSub){
        if((subscriber.flags & DEP) && subscriber.binding === binding){
            mark(subscriber, binding)
            return
        }
        if(link.source === obj && link.signal === signal){
            mark(link, binding)
            return
        }
    }
    link = new DepLink(obj, signal, binding)
    mark(link, binding)
    let tail = activeTail
    if(!tail) for(tail = binding.deps; tail && tail.nextDep; tail = tail.nextDep);
    if(tail) tail.nextDep = link
    else binding.deps = link
    activeTail = link
    subscribe(link)
}

// Only the alias' own notifier is captured. The getter still follows the current object,
// while Qt may keep listening to the originally declared object or have no notifier.
function readNestedAlias(target, signal, source, property, field){
    track(target, signal)
    const previous = active
    active = null
    try {
        return source?.[property]?.[field]
    } finally {
        active = previous
    }
}

function evaluate(binding){
    if(binding.flags & EVALUATING){
        console.warn('JQML: ' + binding.target.constructor.name + ': Binding loop detected for property "' + binding.target.constructor.$type.props[binding.prop].name + '"' + (binding.fn.name ? ' (' + binding.fn.name + ')' : ''))
        return NO_VALUE
    }
    stats.evaluations++
    binding.flags |= EVALUATING
    binding.flags ^= PARITY
    let previous = active, previousSignal = activeSignal, previousCursor = activeCursor, previousTail = activeTail
    activeSignal = selfSignal(binding)
    activeCursor = binding.deps
    activeTail = null
    active = binding
    let value = NO_VALUE
    try {
        value = binding.fn.call(binding.self, binding.self, binding.scope)
    } catch(error) {
        bindingError(binding, error, binding.target.constructor.name + '.' + binding.target.constructor.$type.props[binding.prop].name)
    } finally {
        active = previous
        activeSignal = previousSignal
        activeCursor = previousCursor
        activeTail = previousTail
        binding.flags &= ~EVALUATING
        sweep(binding)
    }
    return value
}

function sweep(binding){
    let previous = null
    let link = binding.deps
    while(link){
        let next = link.nextDep
        if(!(link.flags & SEEN) !== !(binding.flags & PARITY)){
            unsubscribe(link)
            if(previous) previous.nextDep = next
            else binding.deps = next
        } else {
            previous = link
        }
        link = next
    }
}

function canUpdate(binding){
    if(binding.flags & DISPOSED || binding.target.$f & (DESTROYED | DELETING)) return false
    if(binding.scope && scopeCleared(binding.scope)){
        binding.target.$takeBinding(binding.prop, binding)
        disposeBinding(binding)
        return false
    }
    if(binding.flags & UPDATING){
        let name = binding.target.constructor.$type.props[binding.prop].name
        // QQuickAnchorsPrivate::updateHorizontalAnchors: an anchor update may nest up to three levels
        if(!(binding.flags & SETTER)){
            console.warn('JQML: ' + binding.target.constructor.name + ': Binding loop detected for property "' + name + '"' + (binding.fn.name ? ' (' + binding.fn.name + ')' : ''))
            return false
        }
        if(binding.flags >= 3 * DEPTH){
            console.warn('JQML: Possible anchor loop detected on ' + (name === 'x' || name === 'width' ? 'horizontal' : 'vertical') + ' anchor.')
            return false
        }
    }
    return true
}

// Like QQmlBinding::update, UPDATING covers evaluation, write and all nested
// notifications. Keep the ancestors marked until the last synchronous write.
// A branch, handler or custom setter still runs in the usual notification order.
const updating = []
function runBinding(binding){
    if(!canUpdate(binding)) return
    const start = updating.length
    const previousBinding = runningBinding, previousFailed = runningFailed
    const previousActive = active
    try {
        for(;;){
            binding.flags += DEPTH
            binding.flags |= UPDATING
            runningBinding = binding
            runningFailed = false
            const value = evaluate(binding)
            if(value === NO_VALUE) break
            // A write (including a binding enabled by flushPending) must not
            // collect dependencies for the expression that triggered it.
            active = null
            let next
            try {
                next = binding.target.$write(binding.prop, value, true)
            } catch(error) {
                reportError(error, binding.target.constructor.name + '.' + binding.target.constructor.$type.props[binding.prop].name)
            }
            if(!runningFailed && erroredBindings.size) erroredBindings.delete(binding)
            if(!next || !(next instanceof Binding) || !canUpdate(next)) break
            updating.push(binding)
            binding = next
        }
    } finally {
        for(;;){
            binding.flags -= DEPTH
            if(binding.flags < DEPTH) binding.flags &= ~UPDATING
            if(updating.length === start) break
            binding = updating.pop()
        }
        active = previousActive
        runningBinding = previousBinding
        runningFailed = previousFailed
    }
}

function isUpdating(binding){
    return !!(binding.flags & UPDATING)
}

function disposeBinding(binding){
    if(erroredBindings.size) erroredBindings.delete(binding)
    if(binding.flags & PENDING){
        binding.flags &= ~PENDING
        binding.target.$pending--
    }
    binding.flags |= DISPOSED
    for(let link = binding.deps; link; link = link.nextDep) unsubscribe(link)
    binding.deps = null
    stats.bindings--
}

// Bindings created while a component is being built are evaluated once the whole tree exists.
let creating = null

function beginCreate(resume){
    let previous = creating
    creating = resume || { bindings: [], componentComplete: [], finalizers: [], completed: [], roots: [] }
    inProgressCreations++
    beginUpdate()
    return previous
}

// Detach a partial construction from the main loop. Other components
// created while this one is suspended get their own binding queues.
function suspendCreate(previous){
    let current = creating
    creating = previous
    endUpdate()
    if(--inProgressCreations === 0 && erroredBindings.size) flushErroredBindings()
    return current
}

function endCreate(previous){
    let current = creating
    creating = previous
    try {
        // QQmlObjectCreator::finalize: bindings are enabled from the last created to the first
        // (allCreatedBindings is a stack), then componentComplete runs the same way
        // (allParserStatusCallbacks.back()/pop_back()), then the Component.onCompleted handlers
        for(let i = current.bindings.length - 1; i >= 0; i--){
            let binding = current.bindings[i]
            if(!(binding.flags & DISPOSED) && !isQPropertyBinding(binding)) enablePending(binding)
        }
        // a binding of a bindable property (QQuickItem x, y, width, height: Q_OBJECT_COMPAT_PROPERTY) is a
        // QQmlPropertyBinding, stashed in allQPropertyBindings and set after the others, in the order made (pop_front)
        for(let binding of current.bindings){
            if(!(binding.flags & DISPOSED) && isQPropertyBinding(binding)) enablePending(binding)
        }
        for(let i = current.componentComplete.length - 1; i >= 0; i--){
            let obj = current.componentComplete[i]
            if(!(obj.$f & DESTROYED)) obj.$componentComplete()
        }
        // QQmlFinalizerHook::componentFinalized, in the order the objects were made, before Component.onCompleted
        for(let obj of current.finalizers) if(!(obj.$f & DESTROYED)) obj.$componentFinalized()
        for(let obj of completionOrder(current)) obj.$complete()
    } finally {
        endUpdate()
        if(--inProgressCreations === 0 && erroredBindings.size) flushErroredBindings()
    }
}

// QQmlObjectCreator::setPropertyBinding: bindingProperty->acceptsQBinding() - a QML binding written on a bindable
// property of the object itself (not a binding through an alias, not one the anchors set)
function isQPropertyBinding(binding){
    let target = binding.target
    return binding.self === target && !(binding.flags & SETTER) && target.$bindableSignals !== undefined
        && target.$bindableSignals.has(selfSignal(binding))
}

// Component.onCompleted order of the current runtime (confirmed against Qt by the tests):
// an object, then its children from the last to the first, depth first.
function completionOrder(current){
    if(!current.completed.length) return current.completed
    let pending = new Set(current.completed)
    let order = []
    const stack = []
    for(let root of current.roots){
        stack.push(root)
        while(stack.length && pending.size){
            const obj = stack.pop()
            if(pending.delete(obj)) order.push(obj)
            const children = obj.$children
            if(children) for(let child of children) stack.push(child)
        }
        if(!pending.size) break
    }
    // an object is listed once per Component.onCompleted: of its type and of the place it is used at
    for(let obj of current.completed){
        if(pending.delete(obj)) order.push(obj)
    }
    return order
}

// The context a QML type is being built in: its document sees it while it is built (the parent of its QQmlContext)
let buildContext = null

function make(Class, s){
    let previous = buildContext
    buildContext = s
    let obj
    try {
        obj = new Class(null)
    } finally {
        buildContext = previous
    }
    obj.$cctx = s
    return obj
}

function inContext(root){
    if(!root.$cctx && buildContext) root.$cctx = buildContext
}

// builds with fn() an object of a component made in the context s
function buildIn(s, fn){
    let previous = buildContext
    buildContext = s
    try {
        return fn()
    } finally {
        buildContext = previous
    }
}

function scheduleComponentComplete(obj){
    if(obj.$ccScheduled) return
    obj.$ccScheduled = true
    if(creating) creating.componentComplete.push(obj)
    else obj.$componentComplete()
}

// an object with a QQmlFinalizerHook: componentFinalized() runs after every componentComplete of the creation
function scheduleFinalize(obj){
    if(creating) creating.finalizers.push(obj)
    else obj.$componentFinalized()
}

function creatingRoot(obj){
    if(creating && obj) creating.roots.push(obj)
}

function scheduleBinding(binding){
    if(creating){
        binding.flags |= PENDING
        binding.target.$pending = (binding.target.$pending || 0) + 1
        creating.bindings.push(binding)
    } else runBinding(binding)
}

// Enables a pending binding once: from finalize, or earlier when JS reads the property
function enablePending(binding){
    if(!(binding.flags & PENDING)) return
    binding.flags &= ~PENDING
    binding.target.$pending--
    runBinding(binding)
}

// QObjectWrapper::getProperty -> QQmlData::flushPendingBinding: reading a property whose binding is still
// pending enables that binding first. Anchors are bindings of anchors.*, not of x/width, so they stay pending
function flushPending(obj, prop){
    for(let binding = obj.$bindings; binding;){
        const next = binding.next
        if(binding.prop === prop && binding.flags & PENDING && !(binding.flags & SETTER)){
            enablePending(binding)
            if(binding.field === undefined) return
        }
        binding = next
    }
}

function scheduleCompleted(obj){
    if(creating) creating.completed.push(obj)
    else obj.$complete()
}

// An on-demand snapshot. No global object registry or extra counters on hot paths.
// Count only the supplied ownership tree and already materialized groups.
function inspect(root){
    const tree = { objects: 0, bindings: 0, dependencies: 0, maxDependencies: 0, inbound: 0, deadInbound: 0, facades: 0 }
    const seen = new Set()
    const stack = root ? [root] : []
    while(stack.length){
        const obj = stack.pop()
        if(!obj || seen.has(obj) || obj.$f & DESTROYED) continue
        seen.add(obj)
        tree.objects++
        if(obj.$children) for(let child of obj.$children) stack.push(child)
        if(obj.$valueObjects) for(let child of obj.$valueObjects) if(child.$valueOwner === obj) stack.push(child)
        for(let id of obj.constructor.$type.groups) if(obj.$v[id]) stack.push(obj.$v[id])
        if(obj.$facades) tree.facades += typeof obj.$facades === 'function' ? 1 : obj.$facades.size
        if(obj.$inbound) for(let link of obj.$inbound){
            tree.inbound++
            if(link.flags & DEAD) tree.deadInbound++
        }
        for(let binding = obj.$bindings; binding; binding = binding.next){
            tree.bindings++
            let count = 0
            for(let link = binding.deps; link; link = link.nextDep) count++
            tree.dependencies += count
            tree.maxDependencies = Math.max(tree.maxDependencies, count)
        }
    }
    const queues = { calls: callLater.length, deletes: postedEvents.filter(event => event.obj).length, dirty: dirty.length,
        polish: polish.length + polishNextFrame.length, frames: frameItems.length, timers: dueTimers.size }
    return { tree, queues, stats: { ...stats } }
}

module.exports = {
    PENDING,
    PRIORITY_GEOMETRY, PRIORITY_CROSS, PRIORITY_HANDLER, PRIORITY_NORMAL,
    DESTROYED, LEFT_PARENT, BLOCKED, COMPLETED, DELETING, SETTER,
    clearScope, scopeCleared, nextScope, parentScope, make, inContext, buildIn,
    Link, Binding, stats, inspect,
    connect, disconnect, connectHandler, subscribe, unsubscribe, hasSubscribers, dropSubscribers, dropConnections,
    emit, emitArgs, track, readNestedAlias, evaluate, runBinding, disposeBinding, isUpdating, flushPending,
    beginUpdate, endUpdate, batch, inUpdate, markDirty, onSceneChanged, queuePolish, polishNow, queueCall, queueDelete, postFunction, dispatchPostedEvents, sendPostedEvents: sendPostedEventsNow, queueFrame, flushFrame, stop, isStopped,
    postCall,
    timerScheduled, timerDone,
    beginCreate, suspendCreate, endCreate, creatingRoot, scheduleComponentComplete, scheduleFinalize, scheduleBinding, scheduleCompleted,
    reportError, reportedErrors, hasWork,
    writeError, bindingError
}
