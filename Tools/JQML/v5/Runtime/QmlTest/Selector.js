// The selectors of window.qmlTest (Docs/JQML/TestApi.md): a small CSS-like text. The language is the one of v4
// (Tools/JQML/v4/src/testapi.js); tests/unit/TestSelector.test.js compares the two parsers.

const cache = new Map()

function fail(selector, at, why){
    throw new Error('Invalid selector \'' + selector + '\' at ' + at + ': ' + why)
}

function globToRegExp(pattern){
    return new RegExp('^' + pattern.replace(/[.+^${}()|[\]\\]/g, '\\$&').replace(/\*/g, '.*').replace(/\?/g, '.') + '$')
}

// `[prop op value]` from the text between the brackets
function parseAttribute(selector, inner, at){
    let match = /^\s*([A-Za-z_$][\w$.]*)\s*(?:(\*=|\^=|\$=|!=|>=|<=|=|>|<)\s*(.*?))?\s*$/s.exec(inner)
    if(!match) fail(selector, at, 'cannot read the property test [' + inner + ']')
    let [, name, op, raw] = match
    if(op === undefined) return { name, op: 'has', value: undefined }
    let value = raw
    if(/^(["']).*\1$/s.test(raw)) value = raw.slice(1, -1)
    else if(raw === 'true') value = true
    else if(raw === 'false') value = false
    else if(raw === 'null') value = null
    else if(raw !== '' && !Number.isNaN(Number(raw))) value = Number(raw)
    return { name, op, value }
}

// the characters of a name: letters of any alphabet, digits and _ - . : $ * ?
const NAME = /[\p{L}\p{N}_\-.:$*?]/u
// a state at `at` that is not the start of a longer word ends a name: `Name:visible` is the name `Name` and a state
const stateAt = (text, at) => /^:(visible|enabled|disabled)(?![\p{L}\p{N}_\-.$*?])/u.test(text.slice(at, at + 10))

function nameEnd(text, from){
    let end = from
    while(end < text.length && NAME.test(text[end]) && !stateAt(text, end)) end++
    return end
}

function parseCompound(selector, text, start){
    let compound = { name: null, nameRe: null, type: null, attrs: [], visible: null, enabled: null, any: false }
    let i = 0
    while(i < text.length){
        let c = text[i]
        if(c === '"' || c === '\''){
            let end = text.indexOf(c, i + 1)
            if(end < 0) fail(selector, start + i, 'a quote is not closed')
            compound.name = text.slice(i + 1, end)
            i = end + 1
        } else if(c === '#'){
            let end = nameEnd(text, i + 1)
            if(end === i + 1) fail(selector, start + i, 'a name is expected after #')
            compound.name = text.slice(i + 1, end)
            i = end
        } else if(c === '@'){
            let end = i + 1
            while(end < text.length && /[A-Za-z0-9_.]/.test(text[end])) end++
            if(end === i + 1) fail(selector, start + i, 'a type is expected after @')
            compound.type = text.slice(i + 1, end)
            i = end
        } else if(c === '['){
            let end = text.indexOf(']', i)
            if(end < 0) fail(selector, start + i, 'a bracket is not closed')
            compound.attrs.push(parseAttribute(selector, text.slice(i + 1, end), start + i))
            i = end + 1
        } else if(c === ':'){
            let match = /^:(visible|enabled|disabled)/.exec(text.slice(i))
            if(!match) fail(selector, start + i, 'a state is expected after : (visible, enabled or disabled)')
            if(match[1] === 'visible') compound.visible = true
            else compound.enabled = match[1] === 'enabled'
            i += match[0].length
        } else if(c === '*' && (!NAME.test(text[i + 1] || ' ') || stateAt(text, i + 1))){
            compound.any = true
            i++
        } else if(NAME.test(c)){
            let end = nameEnd(text, i)
            compound.name = text.slice(i, end)
            i = end
        } else fail(selector, start + i, 'unexpected \'' + c + '\'')
    }
    if(compound.name !== null && /[*?]/.test(compound.name)){
        compound.nameRe = globToRegExp(compound.name)
        compound.name = null
    }
    return compound
}

// the end of the compound that begins at `from`: a space or > outside of quotes and brackets
function compoundEnd(selector, from){
    let quote = '', depth = 0, i = from
    for(; i < selector.length; i++){
        let c = selector[i]
        if(quote){
            if(c === quote) quote = ''
        } else if(c === '"' || c === '\'') quote = c
        else if(c === '[') depth++
        else if(c === ']') depth--
        else if(depth === 0 && (/\s/.test(c) || c === '>')) break
    }
    return i
}

// a selector as its steps: [{ combinator: 'descendant' | 'child', compound }]
function parseSelector(selector){
    if(typeof selector !== 'string') throw new Error('A selector is a text')
    let steps = cache.get(selector)
    if(steps) return steps
    steps = []
    let combinator = 'descendant'
    let i = 0
    while(i < selector.length){
        let c = selector[i]
        if(/\s/.test(c)){
            i++
        } else if(c === '>'){
            if(steps.length && combinator === 'child') fail(selector, i, 'two > in a row')
            combinator = 'child'
            i++
        } else {
            let end = compoundEnd(selector, i)
            steps.push({ combinator, compound: parseCompound(selector, selector.slice(i, end), i) })
            combinator = 'descendant'
            i = end
        }
    }
    if(!steps.length) fail(selector, 0, 'it is empty')
    if(combinator === 'child') fail(selector, selector.length, 'a selector cannot end with >')
    cache.set(selector, steps)
    return steps
}

// the text of a structured selector { objectName, type, props, text, visible, enabled }
function selectorText(sel){
    if(typeof sel === 'string') return sel
    let text = ''
    if(sel.objectName !== undefined) text += /^[A-Za-z0-9_\-.:$*?]+$/.test(sel.objectName) ? '#' + sel.objectName : JSON.stringify(sel.objectName)
    if(sel.type !== undefined) text += '@' + sel.type
    for(let [name, value] of Object.entries(sel.props || {})) text += '[' + name + '=' + JSON.stringify(value) + ']'
    if(sel.text !== undefined) text += '[text=' + JSON.stringify(sel.text) + ']'
    if(sel.visible === true) text += ':visible'
    if(sel.enabled !== undefined) text += sel.enabled ? ':enabled' : ':disabled'
    return text || '*'
}

// a property test of a selector on the value of an item
function compare(actual, op, expected){
    if(op === 'has') return actual !== undefined
    if(op === '=') return actual === expected || (actual !== undefined && actual !== null && String(actual) === String(expected))
    if(op === '!=') return !compare(actual, '=', expected)
    if(op === '*=') return typeof actual === 'string' && actual.includes(String(expected))
    if(op === '^=') return typeof actual === 'string' && actual.startsWith(String(expected))
    if(op === '$=') return typeof actual === 'string' && actual.endsWith(String(expected))
    let a = Number(actual), b = Number(expected)
    return op === '>' ? a > b : op === '<' ? a < b : op === '>=' ? a >= b : a <= b
}

module.exports = { parseSelector, selectorText, compare }
