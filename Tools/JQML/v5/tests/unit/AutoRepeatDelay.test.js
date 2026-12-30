// Run: node --test tests/unit
// The timers of an auto-repeating button wait for its autoRepeatDelay and autoRepeatInterval, as
// QQuickAbstractButton does; a value out of range (negative, longer than a minute, no number) takes the default of
// Qt (300 and 100 ms), so no timer is started with a delay it cannot hold.
'use strict'

const test = require('node:test')
const assert = require('node:assert/strict')
const { compileQml, load } = require('../bench/lib')

function loadButton(){
    const delays = []
    const intervals = []
    const app = compileQml({ 'Main.qml': `import QtQuick
import QtQuick.Controls
Item {
    property var button: b
    Button { id: b; autoRepeat: true }
}` }, { allowWarnings: true })
    const loaded = load(app, { globals: {
        setTimeout: (fn, ms, ...args) => { delays.push(ms); return setTimeout(fn, 0, ...args) },
        setInterval: (fn, ms, ...args) => { intervals.push(ms); return setInterval(fn, 1000, ...args) },
    } })
    return { button: loaded.root.button, delays, intervals, dispose: loaded.dispose }
}

test('the repeat of a button waits for its delay and interval', () => {
    const { button, delays, intervals, dispose } = loadButton()
    try {
        button.autoRepeatDelay = 450
        button.autoRepeatInterval = 70
        button.$startRepeatDelay()
        assert.equal(delays[delays.length - 1], 450)
        button.$startPressRepeat()
        assert.equal(intervals[intervals.length - 1], 70)
        button.$stopPressRepeat()
    } finally {
        dispose()
    }
})

test('a delay or interval out of range takes the default of Qt', () => {
    const { button, delays, intervals, dispose } = loadButton()
    try {
        for(const value of [-5, 1e12]){
            button.autoRepeatDelay = value
            button.autoRepeatInterval = value
            button.$startRepeatDelay()
            assert.equal(delays[delays.length - 1], 300, 'delay ' + value)
            button.$startPressRepeat()
            assert.equal(intervals[intervals.length - 1], 100, 'interval ' + value)
            button.$stopPressRepeat()
        }
    } finally {
        dispose()
    }
})
