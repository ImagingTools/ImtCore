// The selectors of window.qmlTest: v5 reads them as v4 does
const test = require('node:test')
const assert = require('node:assert/strict')
const path = require('node:path')
const { pathToFileURL } = require('node:url')
const { parseSelector } = require('../../Runtime/QmlTest/Selector')
const { keyEventFor } = require('../../Runtime/QmlTest/Input')

const v4 = import(pathToFileURL(path.resolve(__dirname, '../../../v4/src/testapi.js')).href)
const outcome = (fn, text) => {
    try { return fn(text) } catch(error) { return error.message }
}

test('selectors are read as in v4', async () => {
    const { parseSelector: expected } = await v4
    for(const selector of ['ok', '#ok', '"Save as"', '\'a "b"\'', '@Rectangle', '@ImtButton#ok', '@T.Button', 'a b', 'a > b c', '> ok', 'a>b', '*', '*:visible',
        'row*', '*Button', 'r?w:visible', 'Name:visible', 'save:disabled', 'x:visible:enabled', '#ok:visible', '"Name":visible', 'ns:name', 'a:visibleX',
        'ПользовательElementView', '#ПриборучетаButton:enabled', 'Unit.1', '[text="OK"]', '[text=\'a b\']', '[width>0]', '[width>=1.5][x<3]', '[a.b*=x]', '[a^="x"]',
        '[a$="x"]', '[a!=null]', '[a=true]', '[a=false]', '[a]', '[a=]', '@Text[text*="e"]:visible',
        '', ' ', '>', 'a >', 'a > > b', 'a >> b', '[x', '[1=2]', '@', '#', '"a', ':nothing', 'a,b', 'a(b)']){
        assert.deepEqual(outcome(parseSelector, selector), outcome(expected, selector), selector)
    }
})

test('keys are read as in v4', async () => {
    const { keyEventFor: expected } = await v4
    for(const key of ['a', 'A', '1', '+', ' ', 'я', 'Enter', 'return', 'Esc', 'F5', 'f12', 'Control+a', 'Shift+Tab', 'Ctrl+Shift+Z', 'Meta+ArrowLeft', 'Nothing', 'x+a']){
        const actual = outcome(keyEventFor, key), v4Event = outcome(expected, key)
        for(const field of ['key', 'code', 'ctrlKey', 'shiftKey', 'altKey', 'metaKey']) assert.equal(actual[field], v4Event[field], key + ' ' + field)
        if(typeof v4Event === 'string') assert.equal(actual, v4Event)
    }
})
