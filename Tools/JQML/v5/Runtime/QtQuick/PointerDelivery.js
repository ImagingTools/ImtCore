const engine = require('../Core/engine')
const { Item } = require('./Item')

const NoButton = 0, LeftButton = 1, RightButton = 2, MiddleButton = 4

// ---- scene geometry -------------------------------------------------------------------------

function scenePos(item){
    let x = 0, y = 0
    for(let it = item; it instanceof Item; it = it.$parent){
        x += it.$v[Item.X]
        y += it.$v[Item.Y]
    }
    return { x, y }
}

// QQuickItem::contains (Qt 6): the right and the bottom edge are outside
function contains(item, x, y){
    let mask = item.$v[Item.CONTAINMENTMASK]
    if(mask && mask !== item && typeof mask.contains === 'function'){
        if(mask instanceof Item){ x -= mask.x; y -= mask.y }
        return !!mask.contains({ x, y })
    }
    return x >= 0 && y >= 0 && x < item.$v[Item.WIDTH] && y < item.$v[Item.HEIGHT]
}

// children in paint order: z, then declaration order. Hit testing runs on every mouse move over the whole tree,
// so the order is kept on the item (Item drops it when its children or their z change)
function paintOrder(item){
    if(item.$paintOrder) return item.$paintOrder
    let items = []
    let stacked = false
    for(let child of item.$children || []){
        if(!(child instanceof Item)) continue
        if(child.$v[Item.Z] !== 0) stacked = true
        items.push(child)
    }
    if(stacked){
        let index = new Map(items.map((child, i) => [child, i]))
        items.sort((a, b) => a.$v[Item.Z] - b.$v[Item.Z] || index.get(a) - index.get(b))
    }
    item.$paintOrder = items
    return items
}

// an item that takes mouse events: presses, hover or the wheel. $acceptsMouse: an item that takes the press without
// handling it here (TextInput, TextEdit: setAcceptedMouseButtons(Qt::LeftButton), their native control does the rest)
const handlesMouseItself = (item) => item.$mousePress !== undefined || item.$acceptsMouse !== undefined || item.$acceptsHover !== undefined || item.$wheel !== undefined
// or through its pointer handlers (PointerHandlers.js)
const handlesMouse = (item) => (item.$v[Item.FOCUSPOLICY] & 2) || handlesMouseItself(item) || (item.$handlers !== undefined && item.$handlers.length > 0)

// Items under a scene point that take mouse events (all items with `all`), topmost first, each with the point in its
// own coordinates. Invisible or disabled items hide their subtree; a clipping item hides children outside it. With
// `wheel`, a disabled item with a WheelHandler is among them ({ disabled: true }): its handlers still get the wheel
// (checked with Qt 6.12), the item does not.
function itemsAt(item, x, y, out, all, wheel = false){
    if(!item.$v[Item.VISIBLE]) return out
    if(!item.$v[Item.ENABLED]){
        if(wheel && hasWheelHandler(item)){
            let lx = x - item.$v[Item.X], ly = y - item.$v[Item.Y]
            if(contains(item, lx, ly)) out.push({ item, x: lx, y: ly, disabled: true })
        }
        return out
    }
    let lx = x - item.$v[Item.X], ly = y - item.$v[Item.Y]
    let inside = contains(item, lx, ly)
    if(item.$v[Item.CLIP] && !inside) return out
    let children = paintOrder(item)
    if(children){
        for(let i = children.length - 1; i >= 0; i--) itemsAt(children[i], lx, ly, out, all, wheel)
    }
    if(inside && (all || handlesMouse(item))) out.push({ item, x: lx, y: ly })
    return out
}

const hasWheelHandler = (item) => item.$handlers !== undefined && item.$handlers.some(handler => handler.$wheelEvent !== undefined)

// ---- delivery -------------------------------------------------------------------------------

// QQuickDeliveryAgentPrivate::sendFilteredPointerEvent: the ancestors of the receiver that filter the events of their
// children (Flickable: childMouseEventFilter) see the event first, the outermost one first. The result: the item
// that takes the mouse instead of the receiver, or null; filtered: the receiver does not get the event
function filterChildEvent(kind, receiver, x, y, buttons, seen){
    let filters = []
    for(let it = receiver && receiver.$parent; it instanceof Item; it = it.$parent){
        if(it.$filterPointer) filters.unshift(it)
    }
    let result = { grabber: null, filtered: false }
    for(let filter of filters){
        if(seen){
            if(seen.has(filter)) continue
            seen.add(filter)
        }
        let p = local(filter, x, y)
        let r = filter.$filterPointer(kind, receiver, p.x, p.y, buttons)
        if(r.grab && !result.grabber) result.grabber = filter
        if(r.filter){
            result.filtered = true
            if(!result.grabber) result.grabber = filter
            break
        }
    }
    return result
}

// the grab goes to another item: the one that had it is told (QQuickWindow::mouseUngrabEvent, MouseArea.canceled)
function transferGrab(item){
    let old = scene.grabber
    scene.grabber = item
    if(old && old !== item && !(old.$f & engine.DESTROYED) && old.$ungrabMouse) old.$ungrabMouse()
    if(scene.grabber !== item) scene.grabber = item
}

const scene = {
    roots: [],
    element: null,
    grabber: null,
    nativeReceiver: null,       // the TextInput or TextEdit whose native control has the press
    pressedButtons: NoButton,
    hovered: [],
    hoverHandlers: new Set(),   // the hovered HoverHandlers
    passive: [],                // the handlers with a passive grab of the press (DragHandler)
    x: -1,
    y: -1,
    modifiers: 0,
    contextMenuGrabbed: false,
    // QPointingDevice::type of the pointer events: 1 the mouse, 2 the touch screen (PointerDevice)
    device: 1,
    // the timestamp of the event being delivered (QInputEvent::timestamp, ms), null: the clock's time
    eventTime: null,
}

function targetsAt(x, y, all = false, wheel = false){
    let out = []
    for(let i = scene.roots.length - 1; i >= 0; i--){
        let root = scene.roots[i]
        if(root.$f & engine.DESTROYED) continue
        itemsAt(root, x, y, out, all, wheel)
    }
    return out
}

function local(item, x, y){
    let pos = scenePos(item)
    return { x: x - pos.x, y: y - pos.y }
}

// the moves of a press go to the handlers with a passive grab; one that takes the grab (a DragHandler past its
// threshold) cancels the item that had it, unless that item keeps it (MouseArea.preventStealing). True when a handler
// has the grab: the items get no move
function dragPassive(x, y, buttons, modifiers){
    for(let handler of scene.passive.slice()){
        if(handler.$f & engine.DESTROYED) continue
        let grabber = scene.grabber
        // QQuickPointerHandler::grabPoints: the item that keeps its grab (or another handler's grab) refuses it;
        // the grabber is canceled before the handler becomes active
        let grab = () => {
            if(grabber === handler) return true
            if(grabber && (grabber.$isHandler || grabber.$keepMouseGrab)) return false
            transferGrab(handler)
            return true
        }
        handler.$drag(x, y, buttons, modifiers, grab)
    }
    return !!(scene.grabber && scene.grabber.$isHandler)
}

// the press ends for the handlers that saw it
function endPassive(canceled, x, y){
    let handlers = scene.passive
    scene.passive = []
    for(let handler of handlers){
        if(!(handler.$f & engine.DESTROYED)) handler.$end(canceled, x, y)
    }
}

// native: the TextInput or TextEdit whose native control is under the point. True when the press reaches it before
// an item above takes it (QQuickDeliveryAgent, topmost first): the native control handles the press then
function press(x, y, button, buttons, modifiers, doubleClick, native = null){
    let reached = false
    engine.batch(() => {
        scene.x = x
        scene.y = y
        scene.pressedButtons = buttons
        scene.modifiers = modifiers
        let grabber = scene.grabber
        if(grabber && grabber.$isHandler) return
        if(grabber && !(grabber.$f & engine.DESTROYED)){
            // another button while grabbed goes to the grabber
            let p = local(grabber, x, y)
            if(grabber.$mousePress) grabber.$mousePress(p.x, p.y, button, buttons, modifiers)
            return
        }
        scene.grabber = null
        scene.nativeReceiver = null
        endPassive(true)
        let filtered = new Set()
        // once an item has the press, the items below it only give it to their handlers (handlersOnly of
        // QQuickDeliveryAgentPrivate::deliverPressOrReleaseEvent)
        let handlersOnly = false
        for(let target of targetsAt(x, y)){
            let item = target.item
            // the handlers of the item see the press first; a passive grab does not stop it
            if(item.$handlers){
                for(let handler of item.$handlers){
                    if(handler.$press && handler.$press(target.x, target.y, x, y, button, modifiers)) scene.passive.push(handler)
                }
            }
            if(!handlersOnly && button === LeftButton && item.$v[Item.FOCUSPOLICY] & 2) item.forceActiveFocus()
            if(handlersOnly || !handlesMouseItself(item)) continue
            let filter = filterChildEvent('press', item, x, y, buttons, filtered)
            if(filter.filtered){
                scene.grabber = filter.grabber
                handlersOnly = true
                continue
            }
            if(native && item === native){
                reached = true
                scene.nativeReceiver = native
                handlersOnly = true
                continue
            }
            if(item.$mousePress){
                if(item.$mousePress(target.x, target.y, button, buttons, modifiers)){
                    scene.grabber = item
                    handlersOnly = true
                }
            } else if(item.$acceptsMouse){
                scene.grabber = item
                // QQuickTextInput::mousePressEvent: activeFocusOnPress gives the field the focus (Qt::MouseFocusReason)
                if(item.$pressFocus && button === LeftButton) item.$pressFocus()
                handlersOnly = true
            }
        }
        if(doubleClick && scene.grabber && scene.grabber.$mouseDoubleClick){
            let p = local(scene.grabber, x, y)
            scene.grabber.$mouseDoubleClick(p.x, p.y, button, buttons, modifiers)
        }
        scene.contextMenuGrabbed = !!(scene.grabber && button === RightButton && scene.grabber.$mousePress)
        // QWindowPrivate::maybeSynthesizeContextMenuEvent: a right press no item takes is a context menu event
        // (QQuickDeliveryAgentPrivate::deliverContextMenuEvent: ContextMenu of QtQuick.Controls)
        if(button === RightButton && !scene.grabber && !reached && contextMenuHandler) contextMenuHandler(x, y, targetsAt(x, y, true).map(t => t.item))
    })
    return reached
}
let contextMenuHandler = null
function setContextMenuHandler(fn){ contextMenuHandler = fn }

function move(x, y, buttons, modifiers){
    engine.batch(() => {
        scene.x = x
        scene.y = y
        scene.modifiers = modifiers
        if(buttons && scene.passive.length && dragPassive(x, y, buttons, modifiers)) return
        let grabber = scene.grabber
        if(grabber && grabber.$isHandler) return
        if(grabber && !(grabber.$f & engine.DESTROYED)){
            let filter = filterChildEvent('move', grabber, x, y, buttons, null)
            if(filter.grabber && filter.grabber !== grabber){
                transferGrab(filter.grabber)
                return
            }
            if(filter.filtered) return
            let p = local(grabber, x, y)
            if(grabber.$mouseMove) grabber.$mouseMove(p.x, p.y, buttons, modifiers)
        } else {
            scene.grabber = null
            hover(x, y, modifiers)
        }
    })
}

function release(x, y, button, buttons, modifiers){
    engine.batch(() => {
        scene.x = x
        scene.y = y
        scene.pressedButtons = buttons
        scene.modifiers = modifiers
        let grabber = scene.grabber
        if(!buttons) endPassive(false, x, y)
        if(grabber && grabber.$isHandler){
            if(!buttons) scene.grabber = null
        } else if(grabber && !(grabber.$f & engine.DESTROYED)){
            let filter = filterChildEvent('release', grabber, x, y, buttons, null)
            let p = local(grabber, x, y)
            if(!filter.filtered && grabber.$mouseRelease) grabber.$mouseRelease(p.x, p.y, button, buttons, modifiers)
            else if(filter.filtered && grabber.$ungrabMouse) grabber.$ungrabMouse()
        } else if(!buttons && scene.nativeReceiver && !(scene.nativeReceiver.$f & engine.DESTROYED)){
            // the native control has no grab here, but a Flickable around it saw the press and waits for the release:
            // still pressed, it would not end its next movement and take the press after it
            filterChildEvent('release', scene.nativeReceiver, x, y, buttons, null)
        }
        if(!buttons){
            scene.grabber = null
            scene.nativeReceiver = null
            hover(x, y, modifiers)
        }
    })
}

// QQuickDeliveryAgent: the topmost hover-accepting item under the cursor and those of its ancestors; what lies below it is not hovered
// QQuickDeliveryAgentPrivate::deliverHoverEventToItem: an item under the point that takes hover is entered or moved
// over, one that was hovered and is not is left now. A MouseArea does not block hover events (it ignores them).
function hoverItem(item, x, y, pass){
    let index = scene.hovered.indexOf(item)
    if(item.$acceptsHover && item.$acceptsHover() && contains(item, x, y)){
        pass.hovered.add(item)
        pass.leafFound = true
        if(index < 0){
            scene.hovered.push(item)
            item.$hoverEnter(x, y, pass.modifiers)
        } else item.$hoverMove(x, y, pass.modifiers)
    } else if(index >= 0){
        scene.hovered.splice(index, 1)
        if(!(item.$f & engine.DESTROYED) && item.$hoverLeave) item.$hoverLeave()
    }
    // the HoverHandlers of the item, whether or not it takes hover events: a hovered one makes the item the leaf, a
    // blocking one ends the pass (QQuickDeliveryAgentPrivate::deliverHoverEventToItem)
    if(item.$handlers){
        for(let handler of item.$handlers){
            if(!handler.$hover) continue
            if(!handler.$hover(x, y, scene.x, scene.y, pass.modifiers)) continue
            pass.leafFound = true
            pass.handlers.add(handler)
            scene.hoverHandlers.add(handler)
            if(pass.cursor === undefined && handler.$cursor() !== null) pass.cursor = handler.$cursor()
            if(handler.blocking) return true
        }
    }
    return false
}

// QQuickDeliveryAgentPrivate::deliverHoverEventRecursive: children topmost first, then the item. Once the hovered
// leaf is found the pass goes on to its ancestors only, not to the siblings below it. Disabled items are visited too
// (Qt 6.12): their HoverHandlers are hovered, a Control in them is hovered, a MouseArea in them has containsMouse (a
// MouseArea's own enabled is not Item.enabled: false, it takes no hover).
function hoverRecursive(item, x, y, pass){
    let lx = x - item.$v[Item.X], ly = y - item.$v[Item.Y]
    let children = paintOrder(item)
    for(let i = children.length - 1; i >= 0; i--){
        let child = children[i]
        if(!child.$v[Item.VISIBLE]) continue
        if(child.$v[Item.CLIP] && !contains(child, lx - child.$v[Item.X], ly - child.$v[Item.Y])) continue
        if(hoverRecursive(child, lx, ly, pass)) return true
        if(pass.leafFound) break
    }
    return hoverItem(item, lx, ly, pass)
}

// QQuickDeliveryAgentPrivate::deliverHoverEvent: enter and move go out during the pass, so the item the pointer
// enters gets it before an item below that the pass does not visit is left (after the pass)
let hoverPass = null

function hover(x, y, modifiers){
    // an item shown from a hover handler: the next frame delivers the hover again
    if(hoverPass){
        engine.queueFrame(frameHover)
        return
    }
    let cursor = null
    for(let target of targetsAt(x, y)){
        let item = target.item
        if(cursor === null && item.$cursor) cursor = item.$cursor()
    }
    let pass = hoverPass = { hovered: new Set(), handlers: new Set(), leafFound: false, modifiers, cursor: undefined }
    try {
        for(let i = scene.roots.length - 1; i >= 0 && !pass.leafFound; i--){
            let root = scene.roots[i]
            if(root.$f & engine.DESTROYED || !root.$v[Item.VISIBLE]) continue
            if(root.$v[Item.CLIP] && !contains(root, x - root.$v[Item.X], y - root.$v[Item.Y])) continue
            if(hoverRecursive(root, x, y, pass)) break
        }
        leaveAfterPass(pass)
    } finally {
        hoverPass = null
    }
    setCursor(pass.cursor !== undefined ? pass.cursor : cursor)
}

const depth = (item) => {
    let n = 0
    for(let p = item; p; p = p.$parent) n++
    return n
}

// the items and the HoverHandlers hovered before and not in this pass are left after it, the ancestors first, the
// handlers of an item before the item (Qt 6.12)
function leaveAfterPass(pass){
    let leaving = []
    for(let item of scene.hovered){
        if(!pass.hovered.has(item)) leaving.push({ item, handler: null, depth: item.$f & engine.DESTROYED ? 0 : depth(item) })
    }
    for(let handler of scene.hoverHandlers){
        if(pass.handlers.has(handler)) continue
        let item = handler.$parent
        leaving.push({ item, handler, depth: !item || item.$f & engine.DESTROYED ? 0 : depth(item) - 0.5 })
    }
    leaving.sort((a, b) => a.depth - b.depth)
    for(let { item, handler } of leaving){
        if(handler){
            scene.hoverHandlers.delete(handler)
            if(!(handler.$f & engine.DESTROYED)) handler.$leave()
        } else {
            let index = scene.hovered.indexOf(item)
            if(index >= 0) scene.hovered.splice(index, 1)
            if(!(item.$f & engine.DESTROYED)) item.$hoverLeave()
        }
    }
}

// the HoverHandlers hovered before and not in this pass are left
function leaveHandlers(keep){
    for(let handler of Array.from(scene.hoverHandlers)){
        if(keep && keep.has(handler)) continue
        scene.hoverHandlers.delete(handler)
        if(!(handler.$f & engine.DESTROYED)) handler.$leave()
    }
}

function leaveWindow(){
    engine.batch(() => {
        leaveHandlers(null)
        for(let item of scene.hovered){
            if(!(item.$f & engine.DESTROYED)) item.$hoverLeave()
        }
        scene.hovered = []
        scene.x = scene.y = -1
    })
}

// the wheel: the items under the point from the topmost, the WheelHandlers of an item before the item, until one takes it
function wheel(x, y, angleDelta, pixelDelta, buttons, modifiers, fromBrowser = false){
    let accepted = false
    engine.batch(() => {
        for(let target of targetsAt(x, y, false, true)){
            let item = target.item
            if(item.$handlers && item.$handlers.some(handler => handler.$wheelEvent && handler.$wheelEvent(target.x, target.y, angleDelta, pixelDelta, buttons, modifiers))){
                accepted = true
                break
            }
            if(target.disabled) continue
            if(item.$wheel && item.$wheel(target.x, target.y, angleDelta, pixelDelta, buttons, modifiers, fromBrowser)){
                accepted = true
                break
            }
        }
    })
    return accepted
}

// the grab ends, like QQuickWindow::ungrabMouse when the grabber hides or gets disabled; the item is no longer hovered
function ungrab(item){
    if(scene.grabber === item) scene.grabber = null
    let index = scene.hovered.indexOf(item)
    if(index >= 0) scene.hovered.splice(index, 1)
}

// QQuickItem::isUnderMouse: the last pointer position inside the item (its shape, not what covers it), in its
// coordinates, or null
function pointerOver(item){
    if(scene.x < 0 || scene.y < 0) return false
    let p = local(item, scene.x, scene.y)
    return contains(item, p.x, p.y) ? p : null
}

// QQuickDeliveryAgentPrivate::deliverHoverEvent at the last pointer position (QQuickMouseArea::itemChange)
function deliverHover(){
    if(scene.x < 0 || scene.y < 0) return
    hover(scene.x, scene.y, scene.modifiers)
}

// the item is among the hovered items (QQuickDeliveryAgentPrivate::hoverItems)
function isHovered(item){
    return scene.hovered.indexOf(item) >= 0
}

// QQuickDeliveryAgentPrivate::flushFrameSynchronousEvents: when the scene changed, a still pointer gets a hover
// event at its last position with the next frame (items appear, hide or move under it), unless an item grabs it
const frameHover = {
    $f: 0,
    $frameQueued: false,
    $frame(){
        if(scene.grabber || scene.x < 0 || scene.y < 0) return
        hover(scene.x, scene.y, scene.modifiers)
    },
}

// the hover of a still pointer again with the next frame
function queueHover(){
    if(!scene.grabber && scene.x >= 0 && scene.y >= 0 && scene.roots.length) engine.queueFrame(frameHover)
}

engine.onSceneChanged(queueHover)

// a HoverHandler disabled is left at once (QQuickHoverHandler::setEnabled -> setHovered(false))
function leaveHandler(handler){
    scene.hoverHandlers.delete(handler)
    handler.$leave()
}

// Qt::CursorShape -> the CSS cursor that looks like it (QCursor shapes by number; BitmapCursor / CustomCursor have none)
const CSS_CURSORS = ['default', 'default', 'crosshair', 'wait', 'text', 'ns-resize', 'ew-resize', 'nesw-resize', 'nwse-resize',
    'move', 'none', 'row-resize', 'col-resize', 'pointer', 'not-allowed', 'help', 'progress', 'grab', 'grabbing', 'copy', 'move',
    'alias']

function cssCursor(shape){
    if(typeof shape === 'number') return CSS_CURSORS[shape] || 'default'
    return shape || ''
}

// QGuiApplication::setOverrideCursor / restoreOverrideCursor: a cursor over every item (TableView resizing a column);
// the last one set wins, an owner takes its own off
const overrides = []
function setOverrideCursor(owner, shape){
    let at = overrides.findIndex(o => o.owner === owner)
    if(at >= 0) overrides.splice(at, 1)
    if(shape !== null && shape !== undefined) overrides.push({ owner, shape })
    setCursor(scene.lastCursor === undefined ? null : scene.lastCursor)
}

function setCursor(cursor){
    scene.lastCursor = cursor
    if(overrides.length) cursor = overrides[overrides.length - 1].shape
    if(scene.element) scene.element.style.cursor = cursor === null || cursor === undefined ? '' : cssCursor(cursor)
}

// ---- DOM ------------------------------------------------------------------------------------

const DOM_BUTTON = [LeftButton, MiddleButton, RightButton, 8, 16]

// Qt on macOS (Qt::AA_MacDontSwapCtrlAndMeta off): the Command key is Qt::ControlModifier, the Control key Qt::MetaModifier
const isMac = () => typeof navigator !== 'undefined' && !!navigator && /Mac|iPhone|iPad|iPod/.test(String(navigator.platform || ''))

function modifiersOf(e){
    let mac = isMac()
    return (e.shiftKey ? 0x02000000 : 0) | (e.altKey ? 0x08000000 : 0)
        | (e.ctrlKey ? (mac ? 0x10000000 : 0x04000000) : 0) | (e.metaKey ? (mac ? 0x04000000 : 0x10000000) : 0)
}

// e: an event of the mouse or a Touch, which alone has an identifier
function pointOf(e){
    scene.device = e.identifier >= 0 ? 2 : 1
    let rect = scene.element.getBoundingClientRect()
    return { x: e.clientX - rect.left, y: e.clientY - rect.top }
}

// a native control (input, textarea) handles its own pointer events
function isNative(e){
    let target = e.target
    return target && (target.tagName === 'INPUT' || target.tagName === 'TEXTAREA' || target.isContentEditable)
}

let listening = false
function listen(element){
    scene.element = element
    if(listening || typeof window === 'undefined') return
    listening = true
    window.addEventListener('mousedown', (e) => {
        let p = pointOf(e)
        // a native control (input, textarea) not made by a TextInput or TextEdit handles its own pointer events
        if(isNative(e) && !e.target.$item) return
        // the second press of a double click also delivers MouseButtonDblClick to the grabber. The press goes down
        // the scene as in Qt: when it reaches the TextInput of the native control under it, that control takes it
        let native = isNative(e) ? e.target.$item : null
        if(press(p.x, p.y, DOM_BUTTON[e.button] || LeftButton, e.buttons, modifiersOf(e), e.detail === 2, native)){
            // only now: a control behind other items (a dialog) must not take the focus by a press on them
            engine.batch(() => native.$mouseDown(e))
            return
        }
        // the browser would blur the focused input and start a text selection; in Qt a press moves focus only
        // when QML asks for it (forceActiveFocus, activeFocusOnPress)
        e.preventDefault()
    })
    window.addEventListener('mousemove', (e) => {
        let p = pointOf(e)
        // A DragHandler needs the held buttons while it is still waiting for the drag threshold.
        move(p.x, p.y, scene.grabber || scene.passive.length ? e.buttons : NoButton, modifiersOf(e))
    })
    window.addEventListener('mouseup', (e) => {
        let p = pointOf(e)
        release(p.x, p.y, DOM_BUTTON[e.button] || LeftButton, e.buttons, modifiersOf(e))
    })
    window.addEventListener('contextmenu', (e) => {
        if(scene.contextMenuGrabbed) e.preventDefault()
    })
    window.addEventListener('wheel', (e) => {
        let p = pointOf(e)
        // DOM delta points down for "scroll down", Qt's angleDelta points away from the user; 120 per notch
        let unit = e.deltaMode === 1 ? 40 : e.deltaMode === 2 ? 120 * 3 : 1.2
        let angleDelta = { x: Math.round(-e.deltaX * unit), y: Math.round(-e.deltaY * unit) }
        let pixelDelta = e.deltaMode === 0 ? { x: -e.deltaX, y: -e.deltaY } : { x: 0, y: 0 }
        if(wheel(p.x, p.y, angleDelta, pixelDelta, e.buttons, modifiersOf(e), true)) e.preventDefault()
    }, { passive: false })
    document.documentElement.addEventListener('mouseleave', leaveWindow)
    // QQuickDeliveryAgent: a single touch point is delivered as the left button (mouse synthesized from touch); the
    // browser does not pan or zoom the page, the views flick
    if(element && element.style) element.style.touchAction = 'none'
    let touchId = null
    // Keep ownership across moves, even when the centroid leaves the area.
    let touchOwner = null
    function deliverTouch(event){
        if(!touchOwner && (event.type !== 'touchstart' || !event.touches.length)) return false
        const points = Array.from(event.touches, touch => ({
            ...pointOf(touch), id: touch.identifier, pressure: touch.force,
        })).sort((a, b) => a.id - b.id)
        if(!touchOwner){
            for(let { item } of targetsAt(points[0].x, points[0].y, true)){
                let receiver = [...(item.$handlers || []), item].find(o => o.$acceptTouch && o.$acceptTouch(points.length))
                if(!receiver) continue
                if(!points.every(p => { const at = local(item, p.x, p.y); return contains(item, at.x, at.y) })) continue
                touchOwner = { receiver, item }
                break
            }
        }
        if(!touchOwner) return false
        const { receiver, item } = touchOwner
        const canceled = event.type === 'touchcancel' || !item.visible || !item.enabled || !receiver.enabled
        const localPoints = points.map(p => ({ ...local(item, p.x, p.y), sx: p.x, sy: p.y, id: p.id, pressure: p.pressure }))
        engine.batch(() => {
            if(touchId !== null){
                touchId = null
                endPassive(true)
                transferGrab(null)
                scene.pressedButtons = NoButton
            }
            if(receiver.$f & engine.DESTROYED || !receiver.$touch(localPoints, canceled)) touchOwner = null
        })
        if(event.cancelable) event.preventDefault()
        return true
    }
    const touchPoint = (e) => {
        for(let touch of e.changedTouches) if(touch.identifier === touchId) return touch
        return null
    }
    window.addEventListener('touchstart', (e) => {
        if(deliverTouch(e) || touchId !== null || e.touches.length !== 1) return
        let touch = e.changedTouches[0]
        if(isNative(e) && !e.target.$item) return
        touchId = touch.identifier
        let p = pointOf(touch)
        let native = isNative(e) ? e.target.$item : null
        if(press(p.x, p.y, LeftButton, LeftButton, modifiersOf(e), false, native)) return
        if(e.cancelable) e.preventDefault()
    }, { passive: false })
    window.addEventListener('touchmove', (e) => {
        if(deliverTouch(e)) return
        let touch = touchPoint(e)
        if(!touch) return
        let p = pointOf(touch)
        move(p.x, p.y, LeftButton, modifiersOf(e))
        if(scene.grabber && e.cancelable) e.preventDefault()
    }, { passive: false })
    const touchEnd = (e) => {
        if(deliverTouch(e)) return
        let touch = touchPoint(e)
        if(!touch) return
        touchId = null
        let p = pointOf(touch)
        release(p.x, p.y, LeftButton, NoButton, modifiersOf(e))
    }
    window.addEventListener('touchend', touchEnd)
    window.addEventListener('touchcancel', touchEnd)
}

function addRoot(item, element){
    scene.roots.push(item)
    listen(element)
}

// ---- Item API: coordinate mapping (QQuickItem::mapToItem, mapFromItem, ...) ----------------

function pointArgs(args){
    let a = args[0]
    if(a && typeof a === 'object'){
        return 'width' in a ? { x: a.x, y: a.y, width: a.width, height: a.height } : { x: a.x, y: a.y }
    }
    return args.length >= 4 ? { x: args[0], y: args[1], width: args[2], height: args[3] } : { x: args[0], y: args[1] }
}

function translated(p, dx, dy){
    let out = { x: p.x + dx, y: p.y + dy }
    if('width' in p){
        out.width = p.width
        out.height = p.height
    }
    return out
}

// the screen point of the scene of an item: the position its window was given (a window of the page keeps x and y as
// its place on the screen, Window.js), else where the page is
function windowOrigin(item){
    for(let it = item; it; it = it.$parent){
        if(it.$screen) return { x: it.$screen[0], y: it.$screen[1] }
    }
    if(!scene.element) return { x: 0, y: 0 }
    let rect = scene.element.getBoundingClientRect()
    return { x: rect.left + (window.screenX || 0), y: rect.top + (window.screenY || 0) }
}

// a point (or a rectangle: the bounds of its corners) from the coordinates of an item to those of another (null: the
// scene), through the positions and the transforms of both (QQuickItem::mapToItem)
function mapBetween(from, to, p){
    const T = require('./Transform')
    let a = from instanceof Item ? T.itemToScene(from, Item) : { x: 0, y: 0 }
    let b = to instanceof Item ? T.itemToScene(to, Item) : { x: 0, y: 0 }
    if(!Array.isArray(a) && !Array.isArray(b)) return translated(p, a.x - b.x, a.y - b.y)
    let toM = (m) => (Array.isArray(m) ? m : [1, 0, 0, 1, m.x, m.y])
    let back = T.invert(toM(b))
    if(!back) return translated(p, 0, 0)
    let m = T.mul(back, toM(a))
    if(!('width' in p)) return T.apply(m, p.x, p.y)
    let corners = [T.apply(m, p.x, p.y), T.apply(m, p.x + p.width, p.y), T.apply(m, p.x, p.y + p.height), T.apply(m, p.x + p.width, p.y + p.height)]
    let xs = corners.map(c => c.x), ys = corners.map(c => c.y)
    let x = Math.min(...xs), y = Math.min(...ys)
    return { x, y, width: Math.max(...xs) - x, height: Math.max(...ys) - y }
}

Object.assign(Item.prototype, {
    mapToItem(item, ...args){ return mapBetween(this, item, pointArgs(args)) },
    mapFromItem(item, ...args){ return mapBetween(item, this, pointArgs(args)) },
    mapToGlobal(...args){
        let p = pointArgs(args)
        let from = scenePos(this), origin = windowOrigin(this)
        return translated(p, from.x + origin.x, from.y + origin.y)
    },
    mapFromGlobal(...args){
        let p = pointArgs(args)
        let to = scenePos(this), origin = windowOrigin(this)
        return translated(p, -to.x - origin.x, -to.y - origin.y)
    },
    contains(point){
        return !!point && contains(this, point.x, point.y)
    },
    // "the first visible child item found at point (x, y) within the item's coordinate system"
    childAt(x, y){
        let children = paintOrder(this)
        if(!children) return null
        for(let i = children.length - 1; i >= 0; i--){
            let child = children[i]
            if(!child.$v[Item.VISIBLE]) continue
            let lx = x - child.$v[Item.X], ly = y - child.$v[Item.Y]
            if(lx >= 0 && ly >= 0 && lx < child.$v[Item.WIDTH] && ly < child.$v[Item.HEIGHT]) return child
        }
        return null
    },
})

{
    let mount = Item.prototype.$mount
    Item.prototype.$mount = function(element){
        mount.call(this, element)
        addRoot(this, element)
    }
}

module.exports = { setContextMenuHandler, setOverrideCursor, modifiersOf, NoButton, LeftButton, scenePos, contains, scene, targetsAt, press, move, release, leaveWindow, wheel, ungrab, pointerOver, deliverHover, isHovered, queueHover, leaveHandler }
