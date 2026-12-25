// QV4 posts each promise reaction and each call of a thenable to the event loop. They share
// the queue with Qt.callLater and deferred deletes. Native Promise.then would run a microtask
// ahead of them, even if its handler posted the actual work back to the engine.
const { postFunction } = require('./engine')

const states = new WeakMap()

function settle(state, fulfilled, value){
    state.fulfilled = fulfilled
    state.value = value
    let reactions = state.reactions
    state.reactions = null
    for(let reaction of reactions) postFunction(reaction)
}

// Each executor or thenable gets its own pair of one-shot resolving functions. Adopting
// another promise locks this pair immediately, even while the other promise is pending.
function execute(promise, state, executor){
    let called = false
    function reject(reason){
        if(called) return
        called = true
        settle(state, false, reason)
    }
    function resolve(value){
        if(called) return
        called = true
        if(value === promise){
            settle(state, false, new TypeError('Cannot resolve a promise with itself'))
            return
        }
        if(value !== null && (typeof value === 'object' || typeof value === 'function')){
            let then
            try {
                then = value.then
            } catch(error) {
                settle(state, false, error)
                return
            }
            if(typeof then === 'function'){
                postFunction(() => execute(promise, state, (resolve, reject) => Reflect.apply(then, value, [resolve, reject])))
                return
            }
        }
        settle(state, true, value)
    }
    try {
        executor(resolve, reject)
    } catch(error) {
        reject(error)
    }
}

const QmlPromise = class Promise {
    constructor(executor){
        if(typeof executor !== 'function') throw new TypeError('Promise executor must be a function')
        let state = { reactions: [], fulfilled: false, value: undefined }
        states.set(this, state)
        execute(this, state, executor)
    }

    then(onFulfilled, onRejected){
        let state = states.get(this)
        if(!state) throw new TypeError('Invalid Promise receiver')
        return new this.constructor[Symbol.species]((resolve, reject) => {
            function reaction(){
                let handler = state.fulfilled ? onFulfilled : onRejected
                if(typeof handler !== 'function'){
                    if(state.fulfilled) resolve(state.value)
                    else reject(state.value)
                    return
                }
                try {
                    resolve(handler(state.value))
                } catch(error) {
                    reject(error)
                }
            }
            if(state.reactions) state.reactions.push(reaction)
            else postFunction(reaction)
        })
    }

    static resolve(value){
        if(states.has(value) && value.constructor === this) return value
        return new this(resolve => resolve(value))
    }

    static get [Symbol.species](){ return this }
    get [Symbol.toStringTag](){ return 'Promise' }
}

// These standard methods are generic: they use the receiver's constructor, resolve and then.
// Keep the additional browser methods available to applications that already use them.
for(let name of ['reject', 'all', 'race', 'allSettled', 'any', 'withResolvers']){
    if(Promise[name]) Object.defineProperty(QmlPromise, name, Object.getOwnPropertyDescriptor(Promise, name))
}
for(let name of ['catch', 'finally']){
    if(Promise.prototype[name]) Object.defineProperty(QmlPromise.prototype, name, Object.getOwnPropertyDescriptor(Promise.prototype, name))
}

module.exports = { QmlPromise }
