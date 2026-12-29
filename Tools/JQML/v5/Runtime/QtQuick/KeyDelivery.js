// Focus and keys of the window (QQuickDeliveryAgent: setFocusInScope, clearFocusInScope, deliverKeyEvent;
// QQuickItem: setFocus, forceActiveFocus, the focus part of setParentItem and setEffectiveEnableRecur).
// The mounted root item is the window's contentItem, a focus scope that has focus while the page has.
const engine = require('../Core/engine')
const { Item } = require('./Item')
const { Keys } = require('./Keys')
const { KeyNavigation } = require('./KeyNavigation')
const { KeyEvent } = require('./KeyEvent')
const QtEnums = require('../Qt/enums')

// focusReason: the Qt::FocusReason of the focus change in progress (Tab, Backtab, a press of the mouse...); OtherFocusReason
const agent = { root: null, activeFocusItem: null, windowFocused: false, windowFocusReason: false, focusReason: 7 }
const MouseFocusReason = 0, TabFocusReason = 1, BacktabFocusReason = 2, ActiveWindowFocusReason = 3, OtherFocusReason = 7

// runs fn with the Qt::FocusReason of the focus changes it makes (QQuickItemPrivate::setFocusInScope(.., reason))
function withFocusReason(reason, fn){
    let previous = agent.focusReason
    agent.focusReason = reason
    try {
        return fn()
    } finally {
        agent.focusReason = previous
    }
}

// setFocusInScope / clearFocusInScope options
const DONT_CHANGE_FOCUS_PROPERTY = 1
const DONT_CHANGE_SUB_FOCUS_ITEM = 2

// key delivery results: a QML handler accepted the key, or a text field takes it as typing
const ACCEPTED = 1
const CONSUMED = 2

let syncingDom = false

// the effective enabled of an item (Item.enabled holds it)
function isEnabled(item){
    return item instanceof Item ? !!item.$v[Item.ENABLED] : true
}

// (a test page stands for JQMLHost, which builds an Item root without a window and shows a Window root)
let windowShown = false
const noWindow = () => !windowShown && typeof window !== 'undefined' && !!window.__jqmlNoWindow

function inWindow(item){
    if(noWindow()) return false
    for(let it = item; it; it = it.$parent){
        if(it === agent.root) return true
    }
    return false
}

// the focus scope of an item: the nearest focus scope above it, or the topmost item
function scopeOf(item){
    let scope = item.$parent instanceof Item ? item.$parent : null
    while(scope && !scope.$isFocusScope && scope.$parent instanceof Item) scope = scope.$parent
    return scope
}

// QQuickItemPrivate::updateSubFocusItem: the chain from the scope down to the item that has focus in it
function updateSubFocusItem(item, scope, focus){
    let old = scope.$subFocusItem
    if(old){
        for(let it = old.$parent; it && it !== scope; it = it.$parent) it.$subFocusItem = null
    }
    if(focus){
        scope.$subFocusItem = item
        for(let it = item.$parent; it && it !== scope; it = it.$parent) it.$subFocusItem = item
    } else {
        scope.$subFocusItem = null
    }
}

// notifyFocusChangesRecur: focusChanged, then activeFocusChanged, for each item in order whose value moved
// since it was last notified
function notify(changed){
    for(let item of changed){
        if(item.$f & engine.DESTROYED) continue
        let focus = item.$v[Item.FOCUS], active = item.$v[Item.ACTIVEFOCUS]
        if(item.$notifiedFocus !== focus){
            item.$notifiedFocus = focus
            engine.emit(item, Item.SIGNAL_focusChanged, !focus, focus)
        }
        if(item.$notifiedActiveFocus !== active){
            item.$notifiedActiveFocus = active
            // QQuickItem::focusInEvent / focusOutEvent with their reason (QQuickControl: focusReason, visualFocus)
            if(item.$focusEvent) item.$focusEvent(active, agent.windowFocusReason ? ActiveWindowFocusReason : agent.focusReason)
            engine.emit(item, Item.SIGNAL_activeFocusChanged, !active, active)
        }
    }
}

function dropActiveFocus(oldActive, scope, changed){
    agent.activeFocusItem = null
    for(let it = oldActive; it && it !== scope; it = it.$parent){
        if(it.$v[Item.ACTIVEFOCUS]){
            it.$v[Item.ACTIVEFOCUS] = false
            changed.push(it)
        }
    }
}

function setFocusInScope(scope, item, options = 0){
    let root = agent.root
    let changed = []
    let oldActive = agent.activeFocusItem, newActive = null
    if(item === root || (scope && scope.$v[Item.ACTIVEFOCUS])){
        if(isEnabled(item)){
            newActive = item
            while(newActive.$isFocusScope && newActive.$subFocusItem && isEnabled(newActive.$subFocusItem)) newActive = newActive.$subFocusItem
        } else {
            newActive = scope
        }
        if(oldActive) dropActiveFocus(oldActive, scope, changed)
    }
    if(item !== root && !(options & DONT_CHANGE_SUB_FOCUS_ITEM)){
        let oldSub = scope.$subFocusItem
        if(oldSub){
            oldSub.$v[Item.FOCUS] = false
            changed.push(oldSub)
        }
        updateSubFocusItem(item, scope, true)
    }
    if(!(options & DONT_CHANGE_FOCUS_PROPERTY) && (item !== root || agent.windowFocused)){
        item.$v[Item.FOCUS] = true
        changed.push(item)
    }
    if(newActive && root.$v[Item.FOCUS]){
        agent.activeFocusItem = newActive
        newActive.$v[Item.ACTIVEFOCUS] = true
        changed.push(newActive)
        for(let it = newActive.$parent; it && it !== scope; it = it.$parent){
            if(it.$isFocusScope){
                it.$v[Item.ACTIVEFOCUS] = true
                changed.push(it)
            }
        }
    }
    if(oldActive !== agent.activeFocusItem){
        syncDomFocus()
        activeFocusItemChanged()
    }
    notify(changed)
}

function clearFocusInScope(scope, item, options = 0){
    if(scope && !scope.$subFocusItem) return
    let root = agent.root
    let changed = []
    let oldActive = agent.activeFocusItem, newActive = null
    if(item === root || (scope && scope.$v[Item.ACTIVEFOCUS])){
        newActive = scope
        if(oldActive) dropActiveFocus(oldActive, scope, changed)
    }
    if(item !== root && !(options & DONT_CHANGE_SUB_FOCUS_ITEM)){
        let oldSub = scope.$subFocusItem
        if(!(options & DONT_CHANGE_FOCUS_PROPERTY)){
            oldSub.$v[Item.FOCUS] = false
            changed.push(oldSub)
        }
        updateSubFocusItem(oldSub, scope, false)
    } else if(item === root && !(options & DONT_CHANGE_FOCUS_PROPERTY)){
        item.$v[Item.FOCUS] = false
        changed.push(item)
    }
    if(newActive) agent.activeFocusItem = newActive
    if(oldActive !== agent.activeFocusItem){
        syncDomFocus()
        activeFocusItemChanged()
    }
    notify(changed)
}

// QQuickWindow::activeFocusItemChanged, before the items are told (QQuickDeliveryAgentPrivate::setFocusInScope)
function activeFocusItemChanged(){
    let Window = require('./Window/Window').Window
    for(let window of Array.from(Window.$all || [])){
        if(window.$f & engine.DESTROYED) Window.$all.delete(window)
        else engine.emit(window, Window.SIGNAL_activeFocusItemChanged)
    }
    Window.$activeFocusItemChanged()
}

// The DOM follows the active focus: a text field's input is focused, any other item blurs the input that has it. A hidden
// input takes no focus: the field that had it is blurred too, else it goes on taking the keys ($restoreDomFocus follows)
function syncDomFocus(){
    if(typeof document === 'undefined') return
    let input = agent.activeFocusItem && agent.activeFocusItem.$input
    let current = document.activeElement
    syncingDom = true
    try {
        if(input && current !== input) input.focus({ preventScroll: true })
        if(current && current !== input && document.activeElement === current && current.classList && current.classList.contains('jq2-input')){
            current.blur()
        }
    } finally {
        syncingDom = false
    }
}

// The browser focuses no hidden input and blurs one that gets hidden, the active focus item stays the same: a shown item
// gives the DOM focus back to the active input in it
Item.prototype.$restoreDomFocus = function(){
    let input = agent.activeFocusItem && agent.activeFocusItem.$input
    if(!input || typeof document === 'undefined' || document.activeElement !== document.body) return
    if(this.$dom && this.$dom.contains(input)) syncDomFocus()
}

// QQuickWindow::focusInEvent / focusOutEvent: the contentItem takes or loses focus with the window
function setWindowFocused(focused){
    if(!agent.root || agent.windowFocused === focused) return
    if(focused && noWindow()) return
    agent.windowFocused = focused
    // the focus events of this change have Qt::ActiveWindowFocusReason
    agent.windowFocusReason = true
    try {
        engine.batch(() => agent.root.$setFocus(focused))
    } finally {
        agent.windowFocusReason = false
    }
}

function windowCreated(){
    windowShown = true
}

// a shown Window is activated (QWindow::show -> requestActivate)
function activateWindow(){
    windowShown = true
    setWindowFocused(true)
}

// ---- keys -------------------------------------------------------------------------------------

// QQuickItemPrivate::deliverKeyEvent for one item: its key filters before the item, the item itself, the
// filters after it (Keys and KeyNavigation, each in its priority's phase)
function deliverTo(item, event, kind){
    if(filterKey(item, event, kind, false)) return ACCEPTED
    if(item.$keyEvent){
        let result = item.$keyEvent(event, kind)
        if(result) return result
    }
    if(filterKey(item, event, kind, true)) return ACCEPTED
    // QQuickItemPrivate::deliverKeyEvent: a Tab nobody took moves the focus along the chain, from the contentItem or an
    // item that takes the focus by Tab; not with Ctrl or Alt
    if(kind === 'pressed' && (item === agent.root || item.$v[Item.ACTIVEFOCUSONTAB]) && !(event.modifiers & (QtEnums.ControlModifier | QtEnums.AltModifier))){
        let backward = event.key === QtEnums.Key_Backtab || (event.key === QtEnums.Key_Tab && (event.modifiers & QtEnums.ShiftModifier))
        if((backward || event.key === QtEnums.Key_Tab) && focusNextPrev(item, !backward)) return ACCEPTED
    }
    return 0
}

// ---- the tab focus chain (QQuickItemPrivate::nextPrevItemInTabFocusChain) ----

const childItems = (item) => (item.$children || []).filter((child) => child instanceof Item)
const parentItem = (item) => item.$parent instanceof Item ? item.$parent : null

// depth-first through the items of the window, children in their order; the first visible, enabled item with
// activeFocusOnTab (Qt::TabFocusAllControls: QQuickItemPrivate::canAcceptTabFocus takes any item of the window).
// With wrap the chain goes on from the start; it gives the item itself when no other one takes the focus
function nextPrevItemInTabFocusChain(item, forward, wrap = true){
    if(!inWindow(item)) return item
    let from = null
    if(forward) from = parentItem(item)
    else {
        let children = childItems(item)
        from = children.length ? children[0] : parentItem(item)
    }
    let startItem = item
    let originalStartItem = startItem
    while(startItem && !startItem.$v[Item.VISIBLE]) startItem = parentItem(startItem)
    if(!startItem) return item
    let firstFromItem = from
    let current = item
    let seen = new Set()
    let skip
    do {
        skip = false
        let last = current
        let children = childItems(current)
        let hasChildren = children.length > 0 && isEnabled(current) && current.$v[Item.VISIBLE]
        let firstChild = hasChildren ? children[0] : null
        let lastChild = hasChildren ? children[children.length - 1] : null
        let parent = parentItem(current)
        if(hasChildren && from === parent){
            if(forward) current = firstChild
            else {
                current = lastChild
                if(childItems(current).length) skip = true
            }
        } else if(hasChildren && forward && from !== lastChild){
            current = children[children.indexOf(from) + 1]
        } else if(hasChildren && !forward && from !== firstChild){
            current = children[children.indexOf(from) - 1]
            if(!current) return item
            if(childItems(current).length) skip = true
        } else if(parent){
            // the parent would be visited twice
            if(forward) skip = true
            else {
                let firstSibling = childItems(parent)[0]
                if(firstSibling && (last !== firstSibling || (parent.$isFocusScope && parent.$v[Item.ACTIVEFOCUSONTAB] && parent.$v[Item.ACTIVEFOCUS]))) skip = true
            }
            current = parent
        } else if(hasChildren){
            if(!wrap) return null
            if(forward) current = firstChild
            else {
                current = lastChild
                if(childItems(current).length) skip = true
            }
        }
        from = last
        let cycle = false
        if(!skip){
            cycle = seen.has(current)
            seen.add(current)
        }
        if(((current === startItem || current === originalStartItem) && from === firstFromItem) || cycle){
            return item === agent.root ? item : startItem
        }
        if(!firstFromItem){
            startItem = current
            firstFromItem = from
        }
    } while(skip || !current.$v[Item.ACTIVEFOCUSONTAB] || !isEnabled(current) || !current.$v[Item.VISIBLE])
    return current
}

// QQuickItemPrivate::focusNextPrev
function focusNextPrev(item, forward){
    let next = nextPrevItemInTabFocusChain(item, forward, true)
    if(!next || next === item) return false
    withFocusReason(forward ? TabFocusReason : BacktabFocusReason, () => next.forceActiveFocus())
    return true
}

// Item.nextItemInFocusChain(forward = true)
Item.prototype.nextItemInFocusChain = function(forward = true){
    return nextPrevItemInTabFocusChain(this, forward !== false, true)
}

// QQuickItemKeyFilter chain: the attached object made last comes first
function filterKey(item, event, kind, post){
    let filters = item.$keyFilters
    if(filters){
        for(let filter of filters) if(filter.$filterKey(event, kind, post)) return true
    }
    return false
}

// from the item with active focus up the parents until one accepts; a Shortcut that matched has the key already
// QObject::installEventFilter of an item on the focus object: an object that sees the key before the focus item does
// (TableView on the focus item of its editor); $filterEditKey(event, kind, target) returns true to take it
const keyFilters = []
function addKeyFilter(filter){ if(keyFilters.indexOf(filter) < 0) keyFilters.push(filter) }
function removeKeyFilter(filter){ let i = keyFilters.indexOf(filter); if(i >= 0) keyFilters.splice(i, 1) }

function deliverKey(e, kind){
    if(engine.isStopped() || e.defaultPrevented) return
    let item = agent.activeFocusItem
    if(!item) return
    let event = new KeyEvent(e)
    let result = 0
    engine.batch(() => {
        for(let filter of keyFilters.slice()){
            if(!(filter.$f & engine.DESTROYED) && filter.$filterEditKey(event, kind, item)){
                result = ACCEPTED
                return
            }
        }
        for(let it = item; it instanceof Item && !result; it = it.$parent) result = deliverTo(it, event, kind)
        // an Escape nothing took: the topmost popup of the window that closes on it (the Overlay)
        if(!result && kind === 'pressed' && event.key === QtEnums.Key_Escape){
            let top = item
            while(top.$parent instanceof Item) top = top.$parent
            if(top.$overlay && top.$overlay.$escape && top.$overlay.$escape()) result = ACCEPTED
        }
    })
    if(result === ACCEPTED) e.preventDefault()
}

let listening = false
function listen(){
    if(listening || typeof window === 'undefined') return
    listening = true
    window.addEventListener('keydown', (e) => deliverKey(e, 'pressed'))
    window.addEventListener('keyup', (e) => deliverKey(e, 'released'))
    window.addEventListener('focus', () => setWindowFocused(true))
    window.addEventListener('blur', () => setWindowFocused(false))
}

// ---- Item API -------------------------------------------------------------------------------------

Item.prototype.$isFocusScope = false

// QQuickItem::setFocus
Item.prototype.$setFocus = function(value, force = false){
    let focus = !!value
    let scope = scopeOf(this)
    if(!force && this.$v[Item.FOCUS] === focus && (!focus || !scope || scope.$subFocusItem === this)) return
    if(inWindow(this)){
        if(focus) setFocusInScope(scope, this)
        else clearFocusInScope(scope, this)
        return
    }
    let changed = []
    if(scope){
        let oldSub = scope.$subFocusItem
        if(oldSub){
            updateSubFocusItem(oldSub, scope, false)
            oldSub.$v[Item.FOCUS] = false
            changed.push(oldSub)
        } else if(!scope.$isFocusScope && scope.$v[Item.FOCUS]){
            scope.$v[Item.FOCUS] = false
            changed.push(scope)
        }
        updateSubFocusItem(this, scope, focus)
    } else {
        let oldSub = this.$subFocusItem
        if(!this.$isFocusScope && oldSub){
            updateSubFocusItem(oldSub, this, false)
            oldSub.$v[Item.FOCUS] = false
            changed.push(oldSub)
        }
    }
    this.$v[Item.FOCUS] = focus
    changed.push(this)
    engine.emit(this, Item.SIGNAL_focusChanged, !focus, focus)
    notify(changed)
}

// QQuickItem::forceActiveFocus(reason = Qt.OtherFocusReason): the item and every focus scope above it take focus
Item.prototype.forceActiveFocus = function(reason){
    if(reason !== undefined && reason !== OtherFocusReason) return withFocusReason(reason, () => this.forceActiveFocus())
    engine.batch(() => {
        // A declarative focus:true is retained before a window has a focused sub-item. forceActiveFocus must still
        // commit that item to its scope so focusChanged is emitted and the scope's focus chain is updated.
        this.$setFocus(true, true)
        for(let parent = this.$parent; parent instanceof Item; parent = parent.$parent){
            if(parent.$isFocusScope) parent.$setFocus(true, true)
        }
    })
}

// the focus part of QQuickItem::setParentItem: a focused item keeps focus in its new scope unless that scope
// already has a focused item
{
    let parentChanged = Item.prototype.$parentChanged
    Item.prototype.$parentChanged = function(old, parent){
        parentChanged.call(this, old, parent)
        let scopeFocusedItem = null
        if(old instanceof Item){
            if(this.$v[Item.FOCUS] || old.$subFocusItem === this) scopeFocusedItem = this
            else if(!this.$isFocusScope && this.$subFocusItem) scopeFocusedItem = this.$subFocusItem
            if(scopeFocusedItem){
                let scopeItem = old
                while(!scopeItem.$isFocusScope && scopeItem.$parent instanceof Item) scopeItem = scopeItem.$parent
                if(inWindow(old)){
                    clearFocusInScope(scopeItem, scopeFocusedItem, DONT_CHANGE_FOCUS_PROPERTY)
                    if(scopeFocusedItem !== this) updateSubFocusItem(scopeFocusedItem, this, true)
                } else {
                    updateSubFocusItem(scopeFocusedItem, scopeItem, false)
                }
            }
        }
        if(parent instanceof Item){
            if(!scopeFocusedItem){
                if(this.$v[Item.FOCUS]) scopeFocusedItem = this
                else if(!this.$isFocusScope && this.$subFocusItem) scopeFocusedItem = this.$subFocusItem
            }
            if(scopeFocusedItem){
                let scopeItem = parent
                while(!scopeItem.$isFocusScope && scopeItem.$parent instanceof Item) scopeItem = scopeItem.$parent
                if(scopeItem.$subFocusItem || (!scopeItem.$isFocusScope && scopeItem.$v[Item.FOCUS])){
                    if(scopeFocusedItem !== this) updateSubFocusItem(scopeFocusedItem, this, false)
                    scopeFocusedItem.$v[Item.FOCUS] = false
                    engine.emit(scopeFocusedItem, Item.SIGNAL_focusChanged, true, false)
                } else if(inWindow(parent)){
                    setFocusInScope(scopeItem, scopeFocusedItem, DONT_CHANGE_FOCUS_PROPERTY)
                } else {
                    updateSubFocusItem(scopeFocusedItem, scopeItem, true)
                }
            }
        }
    }
}

// the focus part of setEffectiveEnableRecur: a disabled item gives its active focus to its scope and gets it back
// when enabled again
function enableChanged(item, scope, enabled){
    let options = DONT_CHANGE_FOCUS_PROPERTY | DONT_CHANGE_SUB_FOCUS_ITEM
    if(scope && !enabled && item.$v[Item.ACTIVEFOCUS]) clearFocusInScope(scope, item, options)
    let childScope = item.$isFocusScope && scope ? item : scope
    for(let child of item.$children || []){
        if(child instanceof Item && child.$ownEnabled !== false) enableChanged(child, childScope, enabled)
    }
    if(scope && enabled && item.$v[Item.FOCUS] && inWindow(item)) setFocusInScope(scope, item, options)
}

Item.prototype.$enabledChanged = function(){
    if(!agent.root || !inWindow(this)) return
    enableChanged(this, scopeOf(this), isEnabled(this))
}

// the Keys and KeyNavigation attached group properties of every Item, key filters of the item
Item.prototype.$keyFilters = null
for(let [name, Group] of [['Keys', Keys], ['KeyNavigation', KeyNavigation]]){
    let prop = Item.$type.propByName.get(name)
    prop.group = Group
    let id = prop.id
    Object.defineProperty(Item.prototype, name, {
        get(){
            if(this.$v[id]) return this.$v[id]
            let group = this.$v[id] = new Group(this)
            if(!this.hasOwnProperty('$keyFilters')) this.$keyFilters = []
            this.$keyFilters.unshift(group)
            return group
        },
        configurable: true,
    })
}

// the window's contentItem
{
    let mount = Item.prototype.$mount
    Item.prototype.$mount = function(element){
        mount.call(this, element)
        if(agent.root) return
        agent.root = this
        this.$isFocusScope = true
        listen()
        if(typeof document !== 'undefined' && document.hasFocus()) setWindowFocused(true)
    }
}

module.exports = { agent, withFocusReason, MouseFocusReason, TabFocusReason, BacktabFocusReason, OtherFocusReason, addKeyFilter, removeKeyFilter, deliverKey, deliverTo, nextPrevItemInTabFocusChain, focusNextPrev, isEnabled, setWindowFocused, activateWindow, windowCreated, isSyncingDom: () => syncingDom, ACCEPTED, CONSUMED }
