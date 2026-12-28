// window.qmlTest: what a test (Playwright, the devtools) uses to find, read and drive the QML items of the page. The
// contract is Docs/JQML/TestApi.md, the same as in v4; tests/testApiContract.js runs on both. Every build has it.
//
// The DOM of v5 has no names: an element does not tell its item, its objectName or its type. They are read from the
// items here, only when a test asks, so an application pays nothing for them.
//
// Everything taken and given is JSON. An item is a handle { id, objectName, type, qmlType }; a call with the handle of a
// destroyed item fails with a message that starts with STALE:.
const engine = require('../Core/engine')
const activity = require('../Core/activity')
const { QtObject, GroupObject } = require('../Core/QtObject')
const { Item } = require('../QtQuick/Item')
const animation = require('../QtQuick/Animation')
const component = require('../QtQml/Component')
const mouse = require('../QtQuick/PointerDelivery')
const { parseSelector, selectorText, compare } = require('./Selector')
const { keyEventFor, pressKey, pointer, wheel } = require('./Input')

// a page in the background gets no animation frames: the timer lets the test go on
const HIDDEN_FRAME_MS = 100
const MAX_ARRAY = 1000, MAX_KEYS = 200, MAX_DEPTH = 4

const isAlive = (obj) => !(obj.$f & engine.DESTROYED)

function nextFrame(){
    return new Promise((resolve) => {
        setTimeout(resolve, HIDDEN_FRAME_MS)
        requestAnimationFrame(() => resolve())
    })
}

function readProperty(obj, name){
    try {
        return name.split('.').reduce((target, part) => target === undefined || target === null ? undefined : target[part], obj)
    } catch(error) {
        return undefined
    }
}

function intersect(a, b){
    let x = Math.max(a.x, b.x), y = Math.max(a.y, b.y)
    let width = Math.min(a.x + a.width, b.x + b.width) - x, height = Math.min(a.y + a.height, b.y + b.height) - y
    return width > 0 && height > 0 ? { x, y, width, height } : null
}

const center = (box) => ({ x: box.x + box.width / 2, y: box.y + box.height / 2 })

// root: the item that holds the application (the content item of the page); types: JQ.types
function createTestApi(root, types){
    const ids = new WeakMap()
    const byId = new Map()
    let seq = 0
    let started = false

    // ---- types ----

    // class -> its name in QML. The classes of the documents have theirs in $typeName (compiler/codegen.js)
    let builtin = null
    function builtinName(Class){
        if(!builtin){
            builtin = new Map()
            for(let [name, Type] of Object.entries(types)){
                if(typeof Type === 'function' && !name.includes('.') && !builtin.has(Type)) builtin.set(Type, name)
            }
        }
        return builtin.get(Class)
    }

    // type: the type of the runtime the object is; qmlType: the component used, or the type when it is none
    function typesOf(obj){
        let qmlType = null
        for(let Class = obj.constructor; Class && Class !== Function.prototype; Class = Object.getPrototypeOf(Class)){
            if(!qmlType && Object.hasOwn(Class, '$typeName')) qmlType = Class.$typeName
            let type = builtinName(Class)
            if(type) return { type, qmlType: qmlType || type }
        }
        return { type: 'QtObject', qmlType: qmlType || 'QtObject' }
    }

    // ---- handles ----

    function handleOf(obj){
        let id = ids.get(obj)
        if(!id){
            id = 'e' + ++seq
            ids.set(obj, id)
            byId.set(id, new WeakRef(obj))
        }
        return { id, objectName: obj.$v[QtObject.OBJECTNAME] || '', ...typesOf(obj) }
    }

    function objectOf(id){
        if(id === null || id === undefined) return root
        let ref = byId.get(id)
        let obj = ref && ref.deref()
        if(!obj || !isAlive(obj)){
            byId.delete(id)
            throw new Error('STALE: the item ' + id + ' does not exist any more')
        }
        return obj
    }

    function itemOf(id){
        let obj = objectOf(id)
        if(!(obj instanceof Item)) throw new Error('The object ' + id + ' is not an item')
        return obj
    }

    const childItems = (item) => (item.$children || []).filter(child => child instanceof Item && isAlive(child))
    const parentItem = (item) => item.$parent instanceof Item ? item.$parent : null
    // MouseArea has an enabled of its own (QQuickMouseArea) beside that of the item, which follows the parents
    const isEnabled = (item) => !!item.$v[Item.ENABLED] && !!item.enabled
    const nameOf = (item) => item.$v[QtObject.OBJECTNAME] || typesOf(item).qmlType

    // a value as JSON: objects become handles, value types and groups their fields
    function plain(value, depth = 0){
        if(value === undefined || value === null || typeof value === 'function') return null
        if(typeof value === 'string' || typeof value === 'boolean') return value
        if(typeof value === 'number') return Number.isFinite(value) ? value : null
        if(typeof value !== 'object') return String(value)
        let isGroup = value instanceof GroupObject
        if(value instanceof QtObject && !isGroup) return isAlive(value) ? handleOf(value) : null
        if(value instanceof Date) return Number.isNaN(value.getTime()) ? null : value.toISOString()
        if(depth >= MAX_DEPTH) return null
        if(Array.isArray(value)) return value.slice(0, MAX_ARRAY).map(entry => plain(entry, depth + 1))
        let out = {}
        let keys = isGroup ? value.constructor.$type.props.map(prop => prop.name).filter(name => name !== 'parent') : Object.keys(value)
        for(let key of keys.slice(0, MAX_KEYS)) if(key[0] !== '$') out[key] = plain(value[key], depth + 1)
        return out
    }

    // ---- search ----

    function matches(item, compound){
        let name = item.$v[QtObject.OBJECTNAME] || ''
        if(compound.name !== null && name !== compound.name) return false
        if(compound.nameRe && !compound.nameRe.test(name)) return false
        if(compound.type !== null){
            let { type, qmlType } = typesOf(item)
            if(type !== compound.type && qmlType !== compound.type) return false
        }
        if(compound.visible && !item.$v[Item.VISIBLE]) return false
        if(compound.enabled !== null && isEnabled(item) !== compound.enabled) return false
        return compound.attrs.every(attr => compare(readProperty(item, attr.name), attr.op, attr.value))
    }

    // item matches steps[index], and the steps before it match its ancestors below scope
    function matchesFrom(item, steps, index, scope){
        if(!matches(item, steps[index].compound)) return false
        let child = steps[index].combinator === 'child'
        if(index === 0) return !child || parentItem(item) === scope
        for(let up = parentItem(item); up && up !== scope; up = parentItem(up)){
            if(matchesFrom(up, steps, index - 1, scope)) return true
            if(child) break
        }
        return false
    }

    // in the order of the tree, parents before their children
    function search(scope, selector, limit = Infinity){
        let steps = parseSelector(selectorText(selector))
        let found = []
        let visit = (item) => {
            for(let child of childItems(item)){
                if(matchesFrom(child, steps, steps.length - 1, scope) && found.push(child) >= limit) return true
                if(visit(child)) return true
            }
            return false
        }
        if(limit > 0) visit(scope)
        return found
    }

    // ---- geometry, in the pixels of the page ----

    // What the browser shows. An item that is not rendered (hidden, a row a view keeps outside of it) is where its
    // parent has it
    function boxOf(item){
        let dom = item.$dom
        if(dom && dom.getClientRects().length){
            let rect = dom.getBoundingClientRect()
            return { x: rect.left, y: rect.top, width: rect.width, height: rect.height }
        }
        let parent = parentItem(item)
        let origin = parent ? boxOf(parent) : { x: 0, y: 0 }
        return { x: origin.x + item.$v[Item.X], y: origin.y + item.$v[Item.Y], width: item.$v[Item.WIDTH], height: item.$v[Item.HEIGHT] }
    }

    // the part of the box inside the ancestors that clip and the page
    function visibleBoxOf(item){
        let box = intersect(boxOf(item), { x: 0, y: 0, width: window.innerWidth, height: window.innerHeight })
        for(let up = parentItem(item); up && box; up = parentItem(up)) if(up.$v[Item.CLIP]) box = intersect(box, boxOf(up))
        return box
    }

    function opacityOf(item){
        let opacity = 1
        for(let up = item; up; up = parentItem(up)) opacity *= up.$v[Item.OPACITY]
        return opacity
    }

    function describe(item){
        let visibleBox = visibleBoxOf(item)
        let opacity = opacityOf(item)
        let text = readProperty(item, 'text')
        let parent = parentItem(item)
        return {
            ...handleOf(item),
            text: typeof text === 'string' ? text : null,
            visible: !!item.$v[Item.VISIBLE] && opacity > 0 && visibleBox !== null,
            enabled: isEnabled(item),
            opacity,
            x: item.$v[Item.X], y: item.$v[Item.Y], width: item.$v[Item.WIDTH], height: item.$v[Item.HEIGHT],
            box: boxOf(item),
            visibleBox,
            parent: parent && parent !== root ? handleOf(parent) : null,
            childCount: childItems(item).length,
            focus: !!item.$v[Item.ACTIVEFOCUS],
        }
    }

    // ---- what a click reaches ----

    // whether the item takes a left press (PointerDelivery.press)
    function takesPress(item){
        if(item.$popups) return item.$popups.some(popup => popup.modal)      // the Overlay: a modal popup
        if(item.$handlers && item.$handlers.some(handler => handler.$press && handler.enabled)) return true
        if(!item.$mousePress) return !!item.$acceptsMouse
        let buttons = item.acceptedButtons
        return typeof buttons !== 'number' || !!(buttons & mouse.LeftButton)
    }

    function hitTest(item){
        let box = visibleBoxOf(item)
        if(!box) return { relation: 'hidden', at: null, by: null }
        let point = center(box)
        let origin = boxOf(root)
        let target = mouse.targetsAt(point.x - origin.x, point.y - origin.y).find(target => takesPress(target.item))
        let hit = target ? target.item : null
        let relation = !hit ? 'none' : hit === item ? 'self' : 'other'
        for(let up = hit && parentItem(hit); up && relation === 'other'; up = parentItem(up)) if(up === item) relation = 'descendant'
        return { relation, at: { ...point, width: 0, height: 0 }, by: relation === 'other' ? handleOf(hit) : null }
    }

    function actionability(item){
        let reasons = []
        if(!item.$v[Item.VISIBLE]) reasons.push('not visible')
        else if(item.$v[Item.WIDTH] <= 0 || item.$v[Item.HEIGHT] <= 0) reasons.push('has no size')
        else if(!visibleBoxOf(item)) reasons.push('is outside of the visible area')
        else if(opacityOf(item) <= 0) reasons.push('is transparent')
        if(!isEnabled(item)) reasons.push('is disabled')
        let hit = reasons.length ? null : hitTest(item)
        if(hit && hit.by) reasons.push('is covered by ' + hit.by.qmlType + (hit.by.objectName ? ' \'' + hit.by.objectName + '\'' : ''))
        return { ok: !reasons.length, reasons, hit }
    }

    // ---- input ----

    // moves the views (Flickable, ListView, GridView, TableView) that hold the item until it is in them
    async function scrollIntoView(item){
        for(let view = parentItem(item); view; view = parentItem(view)){
            if(!view.$flickBounds || !view.$contentPos) continue
            let moved = false
            let target = boxOf(item), area = boxOf(view)
            for(let [axis, size, property] of [['x', 'width', 'contentX'], ['y', 'height', 'contentY']]){
                let before = target[axis] - area[axis], after = before + target[size] - area[size]
                let delta = before < 0 ? before : after > 0 ? Math.min(before, after) : 0
                let { min, max } = view.$flickBounds(axis)
                let from = view.$contentPos(axis)
                let to = Math.min(Math.max(min, max), Math.max(min, from + delta))
                if(!delta || to === from) continue
                engine.batch(() => { view[property] = to })
                moved = true
            }
            if(!moved) continue
            await nextFrame()
            await nextFrame()
        }
    }

    async function pointOf(item, options){
        if(!options.force){
            await scrollIntoView(item)
            let check = actionability(item)
            if(!check.ok) throw new Error('NOT_ACTIONABLE: the item ' + nameOf(item) + ' ' + check.reasons.join(', '))
        }
        let box = boxOf(item)
        if(options.position) return { x: box.x + options.position.x, y: box.y + options.position.y }
        return center(visibleBoxOf(item) || box)
    }

    async function type(text, options = {}){
        for(let ch of text){
            // what a handler of the last key made of the text reaches the native control with the frame
            let input = document.activeElement
            if(input && input.$item && input.$item.$content && input.value !== input.$item.$content()) await nextFrame()
            pressKey(ch === '\n' ? 'Enter' : ch)
            if(options.delay > 0) await new Promise(resolve => setTimeout(resolve, options.delay))
        }
        await nextFrame()
        return true
    }

    async function press(key, options = {}){
        for(let i = 0; i < (options.count || 1); i++) pressKey(key)
        await nextFrame()
        return true
    }

    async function focus(item){
        engine.batch(() => item.forceActiveFocus())
        await nextFrame()
        return true
    }

    // ---- waiting ----

    // a frame, an event or a change is outstanding, a component is being built, something moves, a picture, a font or a
    // request is loading. A running Timer is no work: an application may have one all the time
    function busy(){
        if(engine.hasWork() || component.isIncubating() || activity.frames > 0 || activity.loading.size > 0) return true
        for(let job of animation.clock.jobs) if(job.$state === animation.RUNNING) return true
        return !!document.fonts && document.fonts.status === 'loading'
    }

    return {
        version: 1,
        // the editors are native controls: a driver with a real keyboard types into them as a user does
        nativeInput: true,
        get started(){ return started },
        markStarted(){ started = true },

        parseSelector: (selector) => parseSelector(selector).map(({ combinator, compound }) =>
            ({ combinator, ...compound, nameRe: compound.nameRe && compound.nameRe.source })),
        find: (scope, selector, options = {}) => search(itemOf(scope), selector, options.limit).map(handleOf),
        count: (scope, selector) => search(itemOf(scope), selector).length,
        exists(id){
            let ref = byId.get(id)
            let obj = ref && ref.deref()
            return !!obj && isAlive(obj)
        },
        parent(id){
            let parent = parentItem(itemOf(id))
            return parent && parent !== root ? handleOf(parent) : null
        },
        children: (id) => childItems(itemOf(id)).map(handleOf),
        // the nearest ancestor that matches the (last step of the) selector
        closest(id, selector){
            let { compound } = parseSelector(selectorText(selector)).at(-1)
            for(let up = parentItem(itemOf(id)); up && up !== root; up = parentItem(up)) if(matches(up, compound)) return handleOf(up)
            return null
        },

        info: (id) => describe(itemOf(id)),
        infos: (list) => list.map(id => describe(itemOf(id))),
        actionability: (id) => actionability(itemOf(id)),
        get: (id, name) => plain(readProperty(objectOf(id), name)),
        set(id, name, value){
            let parts = name.split('.')
            let obj = objectOf(id)
            if(!(parts[0] in obj)) throw new Error('The item has no property \'' + name + '\'')
            let last = parts.pop()
            engine.batch(() => { parts.reduce((target, part) => target[part], obj)[last] = value })
            return true
        },
        call(id, name, args = []){
            let obj = objectOf(id)
            if(typeof obj[name] !== 'function') throw new Error('The item has no function \'' + name + '\'')
            return plain(engine.batch(() => obj[name](...args)))
        },

        tree(id = null, options = {}){
            let depth = options.depth === undefined ? 6 : options.depth
            let build = (item, level) => {
                let node = handleOf(item)
                if(options.boxes) node.box = boxOf(item)
                if(level >= depth) return node
                node.children = []
                for(let child of childItems(item)){
                    let sub = build(child, level + 1)
                    // named: only the items with a name; what is below the others is lifted
                    if(options.named && !sub.objectName) node.children.push(...(sub.children || []))
                    else node.children.push(sub)
                }
                return node
            }
            return build(itemOf(id), 0)
        },
        dump(id = null, options = {}){
            let lines = []
            let walk = (node, level) => {
                lines.push('  '.repeat(level) + node.qmlType + (node.qmlType === node.type ? '' : ' (' + node.type + ')') + (node.objectName ? ' #' + node.objectName : ''))
                for(let child of node.children || []) walk(child, level + 1)
            }
            walk(this.tree(id, options), 0)
            return lines.join('\n')
        },

        async scrollIntoView(id){
            await scrollIntoView(itemOf(id))
            return true
        },
        async hover(id, options = {}){
            let { x, y } = await pointOf(itemOf(id), options)
            pointer('move', x, y)
            await nextFrame()
            return true
        },
        // options: { button: 0 | 2 | 'right', clickCount, position: { x, y } from the top left of the item, force }
        async click(id, options = {}){
            let point = await pointOf(itemOf(id), options)
            let button = options.button === 'right' ? 2 : options.button || 0
            pointer('move', point.x, point.y)
            await nextFrame()
            for(let count = 1; count <= (options.clickCount || 1); count++){
                pointer('down', point.x, point.y, button, count)
                await nextFrame()
                pointer('up', point.x, point.y, button, count)
                await nextFrame()
            }
            return point
        },
        async wheel(id, deltaX = 0, deltaY = 0){
            let { x, y } = await pointOf(itemOf(id), {})
            wheel(x, y, deltaX, deltaY)
            await nextFrame()
            return true
        },
        focus: (id) => focus(itemOf(id)),
        type,
        press,
        // replaces the text of an editor with the keys of the new one, so that its handlers run
        async fill(id, text){
            let item = itemOf(id)
            if(typeof item.selectAll !== 'function') throw new Error('The item ' + nameOf(item) + ' is not a text editor')
            await focus(item)
            engine.batch(() => item.selectAll())
            await nextFrame()
            return text === '' ? press('Delete') : type(text)
        },

        busy,
        // true when quietFrames frames in a row had nothing to do, false after timeout ms
        async whenIdle(options = {}){
            let { quietFrames = 3, timeout = 10000 } = options
            let deadline = Date.now() + timeout
            for(let still = 0; Date.now() < deadline;){
                await nextFrame()
                still = busy() ? 0 : still + 1
                if(still >= quietFrames) return true
            }
            return false
        },

        // the last errors the runtime reported; the console has all of them, and what the application logs
        errors: () => engine.reportedErrors.slice(),
        size: () => ({ width: root.width, height: root.height }),
    }
}

// the XMLHttpRequests in flight, counted from here on
function trackRequests(Request){
    let { open, send } = Request.prototype
    Request.prototype.open = function(...args){
        activity.loading.delete(this)       // open() ends a request under way without an event
        return open.apply(this, args)
    }
    Request.prototype.send = function(...args){
        let result = send.apply(this, args)
        // a synchronous request, or one the runtime answers itself, is done
        if(this.readyState !== 4){
            activity.loading.add(this)
            this.addEventListener('loadend', () => activity.loading.delete(this), { once: true })
        }
        return result
    }
}

// window.qmlTest of the page. The start-up code of a bundle calls it before it builds the root object and marks it
// started after that (compiler/index.js)
function publish(root, types){
    if(typeof XMLHttpRequest !== 'undefined') trackRequests(XMLHttpRequest)
    return window.qmlTest = createTestApi(root, types)
}

module.exports = { publish, createTestApi, keyEventFor }
