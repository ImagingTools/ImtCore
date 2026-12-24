// The web counterpart of imtqml::CKeyboardFocus: whether the user moves the focus with the keyboard, so that it has to
// be shown (as :focus-visible). Tab and Shift+Tab turn it on, a press of the mouse or a touch turns it off
const engine = require('../Core/engine')
const { QtObject } = require('../Core/QtObject')
const { defineType } = require('../Core/type')

class KeyboardFocus extends QtObject {
    constructor(){
        super(null)
        if(typeof window === 'undefined' || !window.addEventListener) return
        // capturing: before the event moves the focus or is taken by somebody
        window.addEventListener('keydown', (e) => { if(e.key === 'Tab') this.$setShown(true) }, true)
        window.addEventListener('pointerdown', () => this.$setShown(false), true)
    }

    $setShown(shown){
        engine.batch(() => this.$write(KeyboardFocus.ISSHOWN, shown))
    }
}

defineType(KeyboardFocus, {
    props: {
        isShown: { kind: 'bool', readonly: true },
    },
})
KeyboardFocus.$singleton = true

module.exports = { KeyboardFocus }
