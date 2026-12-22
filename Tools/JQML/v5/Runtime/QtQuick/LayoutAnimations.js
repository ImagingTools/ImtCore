const { defineType } = require('../Core/type')
const { NumberAnimation } = require('./NumberAnimation')
const { SequentialAnimation } = require('./SequentialAnimation')
const { resolveProperty, readProperty, writeProperty } = require('./Animation')
const { Item } = require('./Item')

// Capture the geometry computed by the state manager's trial application of
// the anchor bindings. Animate numeric geometry, then install the final anchors.
function captureAnchors(actions){
    const geometry = new Map()
    for(let action of actions){
        if(!action.p || !action.p.path.startsWith('anchors.')) continue
        const item = action.p.target
        if(geometry.has(item)) continue
        const properties = ['x', 'y', 'width', 'height'].map(name => resolveProperty(item, name))
        geometry.set(item, properties.map(p => ({ p, from: readProperty(p), anchorGeometry: true })))
    }
    return geometry
}

function measureAnchors(geometry){
    for(let entries of geometry.values()) for(let entry of entries) entry.to = readProperty(entry.p)
}

function restoreAnchors(geometry, actions){
    for(let entries of geometry.values()) for(let entry of entries){
        if(entry.from === entry.to) continue
        const item = entry.p.obj
        const explicit = item.$explicit
        writeProperty(entry.p, entry.from)
        item.$explicit = explicit
        actions.push(entry)
    }
}

class AnchorAnimation extends NumberAnimation {
    $transition(actions, modified){
        const entries = actions.filter(action => action.anchorGeometry)
        this.$actions = []
        const targets = this.$targets()
        for(let action of entries){
            if(targets.length && !targets.includes(action.p.obj)) continue
            modified.push(action)
            this.$actions.push({ p: action.p, kind: 'real', from: action.from, to: action.to })
        }
        this.$fromIsSourced = true
    }
}
defineType(AnchorAnimation)

// Keep a reparented item at its scene position for the first frame. Child
// animations use the new parent's coordinates for the rest of the transition.
class ParentAnimation extends SequentialAnimation {
    $transition(actions, modified, defaultTarget){
        let target = this.target
        for(let action of actions){
            if(!action.p || action.p.id !== Item.PARENT || !(action.p.obj instanceof Item)) continue
            let item = action.p.obj
            if(target && item !== target) continue
            target = item
            const parent = this.newParent || action.to
            if(!(parent instanceof Item)) continue
            const point = item.mapToItem(parent, 0, 0)
            writeProperty(action.p, parent)
            item.$write(Item.X, point.x)
            item.$write(Item.Y, point.y)
            modified.push(action)
        }
        super.$transition(actions.filter(a => a.p && a.p.id !== Item.PARENT), modified, target || defaultTarget)
    }
}
defineType(ParentAnimation, { props: { target: 'var', newParent: 'var' } })

module.exports = { AnchorAnimation, ParentAnimation, captureAnchors, measureAnchors, restoreAnchors }
