// Run: node --test tests/unit
// A field of a runtime object must not take the name of a method or a read-only accessor of its class or of an ancestor:
// the field hides it for every caller. SortFilterProxyModel kept a flag "$complete", which hid QtObject.$complete(), so
// Component.onCompleted of a proxy threw "obj.$complete is not a function" and the application was not built. (A method
// of the same name with another meaning hides the ancestor's as well: Canvas.$flush() hid Item.$flush(bits), so no
// canvas had its position, size or rotation in the DOM; Canvas.test.js.)
const test = require('node:test')
const assert = require('node:assert/strict')
const jq = require('../../Runtime/index')

function runtimeClasses(){
    let classes = new Set()
    let visit = (v) => { if(typeof v === 'function' && v.prototype && v.prototype.constructor === v) classes.add(v) }
    for(let v of Object.values(jq.types || {})) visit(v)
    for(let v of Object.values(jq)) visit(v)
    for(let c of [...classes]){
        for(let p = Object.getPrototypeOf(c); p && p.prototype; p = Object.getPrototypeOf(p)) classes.add(p)
    }
    return classes
}

// the first descriptor of the name on the prototype chain of the class
function lookup(C, name){
    for(let p = C.prototype; p && p !== Object.prototype; p = Object.getPrototypeOf(p)){
        let d = Object.getOwnPropertyDescriptor(p, name)
        if(d) return { d, owner: p.constructor.name }
    }
    return null
}

test('no field of a runtime class hides a method or a read-only accessor of the class or of an ancestor', () => {
    let classes = runtimeClasses()
    assert.ok(classes.size > 100)
    let found = new Set()
    for(let C of classes){
        for(let match of C.toString().matchAll(/this\.([$\w]+)\s*=(?!=)/g)){
            let name = match[1]
            // the object may be of the class or of any class that extends it
            for(let D of classes){
                if(D !== C && !(D.prototype instanceof C)) continue
                let hit = lookup(D, name)
                if(hit && (typeof hit.d.value === 'function' || (hit.d.get && !hit.d.set))) found.add(C.name + ' sets this.' + name + ', a ' + (typeof hit.d.value === 'function' ? 'method' : 'getter') + ' of ' + hit.owner)
            }
        }
    }
    assert.deepEqual([...found], [])
})
