// The pointer and the keyboard of window.qmlTest: DOM events on the element under the point or with the focus, so they
// go the way of the real ones (PointerDelivery, KeyDelivery, the listeners of the editors). A browser does nothing by
// itself on an event of a script; what it would do to the text of a native control is done here.

const NAMED_KEYS = {
    enter: 'Enter', return: 'Enter', esc: 'Escape', escape: 'Escape', tab: 'Tab', backspace: 'Backspace', delete: 'Delete', del: 'Delete',
    insert: 'Insert', home: 'Home', end: 'End', pageup: 'PageUp', pagedown: 'PageDown', space: ' ', up: 'ArrowUp', down: 'ArrowDown',
    left: 'ArrowLeft', right: 'ArrowRight', arrowup: 'ArrowUp', arrowdown: 'ArrowDown', arrowleft: 'ArrowLeft', arrowright: 'ArrowRight',
    control: 'Control', ctrl: 'Control', shift: 'Shift', alt: 'Alt', meta: 'Meta',
}
const MODIFIERS = { Control: 'ctrlKey', Shift: 'shiftKey', Alt: 'altKey', Meta: 'metaKey' }

// the fields of a KeyboardEvent for a key text such as 'a', 'Enter', 'Control+a', 'Shift+Tab'
function keyEventFor(text){
    let parts = text.length > 1 && text.includes('+') && !text.endsWith('++') ? text.split('+') : [text]
    let key = parts.pop()
    let init = { ctrlKey: false, shiftKey: false, altKey: false, metaKey: false }
    for(let part of parts){
        let modifier = MODIFIERS[NAMED_KEYS[part.toLowerCase()]]
        if(!modifier) throw new Error('\'' + part + '\' is not a modifier key')
        init[modifier] = true
    }
    let named = NAMED_KEYS[key.toLowerCase()]
    if(key.length > 1 && named !== undefined) key = named
    else if(/^F([1-9]|1[0-2])$/i.test(key)) key = key.toUpperCase()
    else if([...key].length !== 1) throw new Error('Unknown key \'' + key + '\'')
    if(/^[A-Z]$/.test(key)) init.shiftKey = true
    init.key = key
    init.code = /^[a-z]$/i.test(key) ? 'Key' + key.toUpperCase() : /^[0-9]$/.test(key) ? 'Digit' + key : ''
    return init
}

const editorOf = (element) => element && (element.tagName === 'INPUT' || element.tagName === 'TEXTAREA') ? element : null

// an edit of a native control as the browser makes it: beforeinput, which the item may take over, the change, input
function edit(input, inputType, data){
    let init = { bubbles: true, cancelable: true, inputType, data }
    if(!input.dispatchEvent(new InputEvent('beforeinput', init)) || input.readOnly || input.disabled) return
    let start = input.selectionStart, end = input.selectionEnd
    if(data !== null){
        if(input.maxLength >= 0) data = data.slice(0, Math.max(0, input.maxLength - input.value.length + end - start))
        if(!data && start === end) return
    } else if(start === end){
        // a character outside of the BMP is two units
        if(inputType === 'deleteContentBackward') start -= [...input.value.slice(0, start)].pop()?.length || 0
        else end += [...input.value.slice(end)][0]?.length || 0
        if(start === end) return
    }
    input.setRangeText(data || '', start, end, 'end')
    input.dispatchEvent(new InputEvent('input', { ...init, cancelable: false }))
}

function moveCaret(input, key, extend){
    let backward = input.selectionDirection === 'backward'
    let anchor = backward ? input.selectionEnd : input.selectionStart
    let at = backward ? input.selectionStart : input.selectionEnd
    let selected = input.selectionStart !== input.selectionEnd && !extend
    if(key === 'ArrowLeft') at = selected ? input.selectionStart : at - 1
    else if(key === 'ArrowRight') at = selected ? input.selectionEnd : at + 1
    else at = key === 'Home' ? 0 : input.value.length
    at = Math.max(0, Math.min(input.value.length, at))
    if(!extend) anchor = at
    input.setSelectionRange(Math.min(anchor, at), Math.max(anchor, at), at < anchor ? 'backward' : 'forward')
    input.dispatchEvent(new Event('selectionchange'))
}

// one key pressed and released
function pressKey(text){
    let init = { ...keyEventFor(text), bubbles: true, cancelable: true }
    let target = () => document.activeElement && document.activeElement !== document.body ? document.activeElement : window
    let input = editorOf(document.activeElement)
    let taken = !target().dispatchEvent(new KeyboardEvent('keydown', init))
    if(!taken && input && input === document.activeElement){
        let { key } = init
        if((init.ctrlKey || init.metaKey) && key.toLowerCase() === 'a'){
            input.select()
            input.dispatchEvent(new Event('selectionchange'))
        } else if(!init.ctrlKey && !init.metaKey && !init.altKey){
            if([...key].length === 1) edit(input, 'insertText', key)
            else if(key === 'Enter' && input.tagName === 'TEXTAREA') edit(input, 'insertLineBreak', '\n')
            else if(key === 'Backspace') edit(input, 'deleteContentBackward', null)
            else if(key === 'Delete') edit(input, 'deleteContentForward', null)
            else if(/^(ArrowLeft|ArrowRight|Home|End)$/.test(key)) moveCaret(input, key, init.shiftKey)
        }
    }
    target().dispatchEvent(new KeyboardEvent('keyup', init))
}

// a pointer event and its mouse event at a point of the page; type: 'move', 'down' or 'up'; button: 0, 1 or 2
function pointer(type, x, y, button = 0, detail = 0){
    let element = document.elementFromPoint(x, y) || document.documentElement
    let init = { bubbles: true, cancelable: true, view: window, clientX: x, clientY: y, button, detail,
        buttons: type === 'down' ? [1, 4, 2][button] : 0 }
    element.dispatchEvent(new PointerEvent('pointer' + type, { ...init, pointerId: 1, pointerType: 'mouse', isPrimary: true }))
    let free = element.dispatchEvent(new MouseEvent('mouse' + type, init))
    // the browser focuses the control of a press nothing took
    if(type === 'down' && button === 0 && free && editorOf(element)) element.focus({ preventScroll: true })
    if(type === 'down' && button === 2) element.dispatchEvent(new MouseEvent('contextmenu', init))
    if(type === 'up' && button === 0) element.dispatchEvent(new MouseEvent('click', init))
}

// deltas as those of a WheelEvent: positive is down and to the right
function wheel(x, y, deltaX, deltaY){
    let element = document.elementFromPoint(x, y) || document.documentElement
    element.dispatchEvent(new WheelEvent('wheel', { bubbles: true, cancelable: true, view: window, clientX: x, clientY: y, deltaX, deltaY }))
}

module.exports = { keyEventFor, pressKey, pointer, wheel }
