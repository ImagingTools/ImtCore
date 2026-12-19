const { defineType } = require('../Core/type')
const { DESTROYED } = require('../Core/engine')
const { readProperty, writeProperty, RUNNING, STOPPED } = require('./Animation')
const { NumberAnimation } = require('./NumberAnimation')

// Like Qt Quick, integrate in 16 ms steps, carrying the fractional remainder
// across frames. With just velocity set, travel at a constant number of units/s.
class SpringAnimation extends NumberAnimation {
    $duration(){ return -1 }

    $stateChanged(state, old){
        super.$stateChanged(state, old)
        if(state !== RUNNING || old !== STOPPED) return
        this.$elapsed = 0
        for(let action of this.$actions){
            action.position = Number(this.$fromIsDefined ? action.from : readProperty(action.p))
            action.speed = 0
            action.done = false
        }
    }

    $updateCurrentTime(time){
        const dt = time - this.$elapsed
        const steps = this.spring ? Math.floor(dt / 16) : 1
        this.$elapsed += this.spring ? steps * 16 : dt
        const period = Math.abs(this.modulus)
        const limit = Math.abs(this.velocity)
        let active = false
        for(let action of this.$actions){
            if(action.done || action.p.obj.$f & DESTROYED) continue
            const target = period ? action.to % period : Number(action.to)
            for(let step = 0; step < steps; step++){
                let distance = target - action.position
                if(period){
                    distance %= period
                    if(Math.abs(distance) > period / 2) distance -= Math.sign(distance) * period
                }
                if(this.spring){
                    action.speed += (this.spring * distance - this.damping * action.speed) / (this.mass || 1)
                    if(limit) action.speed = Math.max(-limit, Math.min(limit, action.speed))
                    action.position += action.speed * 0.016
                    action.done = Math.abs(action.speed) < this.epsilon && Math.abs(target - action.position) < this.epsilon
                } else {
                    const amount = limit * dt / 1000
                    action.done = !limit || Math.abs(distance) <= amount
                    action.position += Math.sign(distance) * amount
                }
                if(period) action.position = (action.position % period + period) % period
                if(action.done){ action.position = target; break }
            }
            writeProperty(action.p, action.position)
            if(!action.done) active = true
        }
        if(!active) this.$stopJob(true)
    }

    complete(){
        if(this.$state === STOPPED) return
        for(let action of this.$actions){
            if(!(action.p.obj.$f & DESTROYED)) writeProperty(action.p, Number(action.to))
        }
        this.$stopJob(true)
    }
}
defineType(SpringAnimation, {
    props: {
        spring: 'real', damping: 'real', velocity: 'real', modulus: 'real',
        mass: { kind: 'real', initial: 1 }, epsilon: { kind: 'real', initial: 0.01 },
    },
})
module.exports = { SpringAnimation }
