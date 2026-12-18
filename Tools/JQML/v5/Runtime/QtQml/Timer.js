const engine = require('../Core/engine')
const { QtObject } = require('../Core/QtObject')
const { defineType } = require('../Core/type')

// ---- Timer ------------------------------------------------------------------------

class Timer extends QtObject {
    constructor(parent = null){
        super(parent)
        this.$handle = null
        this.$zeroPosted = false
        engine.scheduleComponentComplete(this)
    }

    // Declarative running, interval and triggeredOnStart can be set in any order.
    $componentComplete(){
        super.$componentComplete()
        if(this.$v[Timer.RUNNING]) this.$schedule(true)
    }

    start(){ this.running = true }
    stop(){ this.running = false }
    restart(){
        this.running = false
        this.running = true
    }

    $schedule(starting = false){
        if(!(this.$f & engine.COMPLETED)) return
        this.$cancel()
        if(!this.$v[Timer.RUNNING] || this.$f & engine.DESTROYED) return
        let interval = Math.max(0, this.$v[Timer.INTERVAL])
        this.$start(interval)
        // At interval zero the first timeout already supplies this trigger.
        if(starting && this.$v[Timer.TRIGGEREDONSTART] && interval > 0){
            let handle = this.$handle
            engine.postFunction(() => {
                if(this.$handle === handle) engine.emitArgs(this, Timer.SIGNAL_triggered, [])
            })
        }
    }

    // the timer expires after interval; a frame that comes first fires it when it is due (engine.runDueTimers)
    $start(interval){
        // A zero timer keeps one place in the posted queue, even across a synchronous
        // stop and restart. A stop or a switch to a positive interval disarms it.
        if(interval === 0){
            this.$handle = this
            if(!this.$zeroPosted){
                this.$zeroPosted = true
                engine.postFunction(() => {
                    this.$zeroPosted = false
                    if(this.$handle === this) this.$fire()
                })
            }
            engine.timerScheduled(this, interval)
            return
        }
        let handle = this.$handle = setTimeout(() => {
            engine.dispatchPostedEvents()
            // A posted call can cancel or restart this timer.
            if(this.$handle === handle) this.$fire()
        }, interval)
        engine.timerScheduled(this, interval)
    }

    $fire(){
        this.$handle = null
        engine.timerDone(this)
        if(engine.isStopped()) return
        if(!this.$v[Timer.RUNNING]) return
        if(!this.$v[Timer.REPEAT]) this.$write(Timer.RUNNING, false)
        // QQuickWindow polishes items before it delivers the next frame's timer callbacks.
        // Apply pending positioner/layout work before exposing the timer's triggered signal.
        if(!engine.inUpdate()) engine.flushFrame()
        engine.batch(() => engine.emitArgs(this, Timer.SIGNAL_triggered, []))
        if(this.$v[Timer.REPEAT] && this.$v[Timer.RUNNING] && this.$handle === null && !(this.$f & engine.DESTROYED)){
            this.$start(Math.max(0, this.$v[Timer.INTERVAL]))
        }
    }

    $fireNow(){
        this.$cancel()
        this.$fire()
    }

    $cancel(){
        if(this.$handle !== null){
            if(this.$handle !== this) clearTimeout(this.$handle)
            this.$handle = null
        }
        engine.timerDone(this)
    }

    $disposeNative(){
        this.$cancel()
    }
}

defineType(Timer, {
    props: {
        interval: { kind: 'int', initial: 1000, effect: (timer) => { if(timer.$v[Timer.RUNNING]) timer.$schedule() } },
        running: {
            kind: 'bool',
            effect(timer, running){
                if(running) timer.$schedule(true)
                else timer.$cancel()
            },
        },
        repeat: 'bool',
        triggeredOnStart: 'bool',
    },
    signals: ['triggered'],
})

module.exports = { Timer }
