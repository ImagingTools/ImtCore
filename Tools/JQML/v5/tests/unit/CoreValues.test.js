const test = require('node:test')
const assert = require('node:assert/strict')
const engine = require('../../Runtime/Core/engine')
const { int } = require('../../Runtime/Core/values')

test('int coercion keeps negative zero and truncates without wrapping large values', () => {
    for(let n of [0, -0, 27, -9, 0.1, -0.5, 2147483647, -2147483648, 4294967297.5, -4294967297.5]){
        assert.equal(int.coerce(n), Math.trunc(n))
    }
    for(let n of [NaN, Infinity, -Infinity]) assert.equal(int.coerce(n), -2147483648)
})

test('completion traverses 20000 levels and visits the last sibling first', () => {
    const order = []
    const make = name => ({ $complete(){ order.push(name) } })
    const root = make('root'), first = make('first'), last = make('last'), leaf = make('leaf')
    root.$children = [first, last]
    let parent = last
    for(let i = 0; i < 20000; i++){
        parent.$children = [{}]
        parent = parent.$children[0]
    }
    parent.$children = [leaf]
    const previous = engine.beginCreate()
    engine.creatingRoot(root)
    for(let item of [first, leaf, last, root]) engine.scheduleCompleted(item)
    engine.endCreate(previous)
    assert.deepEqual(order, ['root', 'last', 'leaf', 'first'])
})
