// Run: node --test tests/unit
// The CSS filter of DropShadow and of a layer effect: in WebKit an element with a shadow or a blur gets a compositing
// layer, else Safari leaves traces of the shadow where a moved item was.
const test = require('node:test')
const assert = require('node:assert/strict')
const { runtimes } = require('./runtimes')

const SAFARI = 'Apple Computer, Inc.'
const CHROME = 'Google Inc.'

function withVendor(vendor, run){
    let saved = Object.getOwnPropertyDescriptor(globalThis, 'navigator')
    Object.defineProperty(globalThis, 'navigator', { value: { vendor, platform: '' }, configurable: true })
    try {
        run()
    } finally {
        if(saved) Object.defineProperty(globalThis, 'navigator', saved)
        else delete globalThis.navigator
    }
}

for(const [name, load] of runtimes){
    const { Item, types } = load()

    function shadowedItem(){
        let source = new Item()
        source.$dom = { style: {} }
        let shadow = new types.DropShadow()
        shadow.source = source
        shadow.$apply()
        return { style: source.$dom.style, shadow }
    }

    test(name + ': the source of a DropShadow has its own layer in Safari until the shadow is cleared', () => {
        withVendor(SAFARI, () => {
            let { style, shadow } = shadowedItem()
            assert.match(style.filter, /^drop-shadow\(/)
            assert.equal(style.willChange, 'transform')
            shadow.$clear()
            assert.equal(style.filter, '')
            assert.equal(style.willChange, '')
        })
    })

    test(name + ': the source of a DropShadow has no layer of its own in other browsers', () => {
        withVendor(CHROME, () => {
            let { style } = shadowedItem()
            assert.match(style.filter, /^drop-shadow\(/)
            assert.equal(style.willChange, '')
        })
    })

    test(name + ': a filter that paints inside the box needs no layer in Safari, a blur does', () => {
        withVendor(SAFARI, () => {
            let dom = { style: {} }
            Item.$setFilter(dom, 'url(#jq-fx-1)')
            assert.equal(dom.style.willChange, '')
            Item.$setFilter(dom, 'url(#jq-fx-1) blur(4px)')
            assert.equal(dom.style.willChange, 'transform')
        })
    })
}
