const test = require('node:test')
const assert = require('node:assert/strict')
const { runtimes } = require('./runtimes')

for(let [name, load] of runtimes){
    const { engine, jq, Qt } = load()
    const P = jq.Promise
    const step = () => engine.sendPostedEvents(1)

    test(name + ': QML reactions share the posted queue and leave host microtasks alone', async () => {
        let seen = []
        let note = value => seen.push(value)
        Qt.callLater(note, 'first')
        Qt.callLater(() => Qt.callLater(note, 'nested'))
        P.resolve().then(() => {
            note('promise')
            Qt.callLater(note, 'last')
        })
        await Promise.resolve().then(() => note('host'))
        assert.deepEqual(seen, ['host'])
        step()
        assert.deepEqual(seen, ['host', 'first', 'promise'])
        step()
        assert.deepEqual(seen, ['host', 'first', 'promise', 'last'])
    })

    test(name + ': a pending promise posts reactions on settlement, in registration order', () => {
        let finish
        let seen = []
        let p = new P(resolve => { finish = resolve })
        assert.equal(P.resolve(p), p)
        p.then(value => seen.push(value))
        Qt.callLater(() => seen.push('before'))
        p.then(value => seen.push(value + 1))
        finish(10)
        finish(20)
        p.then(value => seen.push(value + 2))
        assert.deepEqual(seen, [])
        step()
        assert.deepEqual(seen, ['before', 10, 11, 12])
    })

    test(name + ': thenable lookup is synchronous, adoption and reactions take separate passes', () => {
        let seen = []
        let input = {
            get then(){
                seen.push('read')
                return function(resolve, reject){
                    seen.push(this === input)
                    resolve(7)
                    reject(8)
                    throw new Error('already settled')
                }
            }
        }
        new P((resolve, reject) => {
            resolve(input)
            reject('late')
        }).then(value => seen.push(value), reason => seen.push(reason))
        assert.deepEqual(seen, ['read'])
        step()
        assert.deepEqual(seen, ['read', true])
        step()
        assert.deepEqual(seen, ['read', true, 7])
    })

    test(name + ': failed handlers, throwing getters and self-resolution reject only their own chain', () => {
        let seen = []
        let p = P.resolve(1)
        let cycle = p.then(() => cycle)
        cycle.catch(error => seen.push(error.name))
        P.resolve({ get then(){ throw 'getter' } }).catch(reason => seen.push(reason))
        p.then(() => { throw 'handler' }).then().catch(reason => seen.push(reason))
        p.then(value => seen.push(value))
        engine.sendPostedEvents()
        assert.deepEqual(seen, ['getter', 1, 'TypeError', 'handler'])
    })

    test(name + ': combinators preserve input order and propagate the first rejection', () => {
        let finish
        let pending = new P(resolve => { finish = resolve })
        let seen = []
        P.all([pending, 2]).then(values => seen.push(values.join(',')))
        P.race([pending, P.reject('first')]).catch(reason => seen.push(reason))
        P.all([pending, P.reject('failed')]).catch(reason => seen.push(reason))
        engine.sendPostedEvents()
        assert.deepEqual(seen, ['first', 'failed'])
        finish(1)
        engine.sendPostedEvents()
        assert.deepEqual(seen, ['first', 'failed', '1,2'])
    })

    test(name + ': a promise returned by a handler is adopted without running the next handler inline', () => {
        let seen = []
        let inner = P.resolve('inner')
        P.resolve().then(() => inner).then(value => seen.push(value))
        // The handler, the call to inner.then, the forwarding reaction, then the consumer.
        for(let i = 0; i < 3; i++){
            step()
            assert.deepEqual(seen, [])
        }
        step()
        assert.deepEqual(seen, ['inner'])
    })

    test(name + ': finally and allSettled remain usable with promises from the host', async () => {
        let seen = []
        let host = Promise.resolve(42)
        let adopted = P.resolve(host)
        P.allSettled([adopted, P.reject('no')]).finally(() => seen.push('cleanup')).then(results => {
            for(let result of results) seen.push(result.status, result.value ?? result.reason)
        })
        step()
        await host
        assert.deepEqual(seen, [])
        engine.sendPostedEvents()
        assert.deepEqual(seen, ['cleanup', 'fulfilled', 42, 'rejected', 'no'])
    })
}
