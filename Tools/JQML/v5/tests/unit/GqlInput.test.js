const test = require('node:test')
const assert = require('node:assert/strict')
const { runtimes } = require('./runtimes')

for(const [name, load] of runtimes){
    const { engine, types, jq } = load()
    const { BaseClass } = types
    test.after(() => engine.stop())

    // as the QML code generated from SDL: an input with a text and an optional enum
    class ResultInput extends BaseClass {
        getJSONKeyForProperty(key){ return key.replace('m_', '') }
        getPropertyType(key){ return key === 'm_status' ? 'enum' : 'string' }
    }
    jq.defineType(ResultInput, { props: { __typename: { kind: 'string', initial: 'ResultInput' }, m_content: 'string', m_status: 'string' } })

    test(name + ': an enum that was not set is left out of a request', () => {
        let input
        engine.batch(() => { input = new ResultInput(null) })
        input.m_content = ''
        assert.equal(input.toGraphQL(), '{__typename:"ResultInput",content:""}')
        input.m_status = 'Resolved'
        assert.equal(input.toGraphQL(), '{__typename:"ResultInput",content:"",status:"Resolved"}')
        engine.batch(() => input.destroy())
    })

    test(name + ': a copy and a restored state take over an enum that was not set', () => {
        let input, state
        engine.batch(() => { input = new ResultInput(null) })
        state = input.toJson()
        input.m_status = 'Resolved'
        input.fromJSON(state)
        assert.equal(input.m_status, '')
        engine.batch(() => input.destroy())
    })
}
