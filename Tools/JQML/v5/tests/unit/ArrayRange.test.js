const test = require('node:test')
const assert = require('node:assert/strict')
const { insertRange, moveRange } = require('../../Runtime/Core/arrayRange')

test('range rotation matches two splices, including overlap and reversed moves', () => {
    const data = Array.from({ length: 16 }, (_, i) => i)
    for(let n = 0; n <= data.length; n++){
        for(let from = 0; from <= data.length - n; from++){
            for(let to = 0; to <= data.length - n; to++){
                const expected = data.slice()
                expected.splice(to, 0, ...expected.splice(from, n))
                const actual = data.slice()
                assert.equal(moveRange(actual, from, to, n), n)
                assert.deepEqual(actual, expected)
            }
        }
    }
    for(let index of [-20, -1, 0, 3, 16, 20]){
        const expected = data.slice()
        expected.splice(index, 0, ...data)
        const actual = data.slice()
        insertRange(actual, index, data)
        assert.deepEqual(actual, expected)
    }
})
