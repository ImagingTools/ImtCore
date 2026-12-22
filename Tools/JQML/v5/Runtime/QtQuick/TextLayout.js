const engine = require('../Core/engine')
const { bits } = require('./Item')

const STYLE = bits.STYLE

const style = (item) => engine.markDirty(item, STYLE)

// ---- Text ---------------------------------------------------------------------

let canvasContext = null
const measureCache = new Map()

// A family the system does not have: Qt takes the default font of the system (QFontDatabase falls back to the
// application font), the browser its own default font (a serif one); the system's UI font follows the family
const GENERIC_FAMILY = /^(serif|sans-serif|monospace|cursive|fantasy|system-ui|ui-[a-z-]+|math|emoji)$/i
function familyCss(family){
    let list = String(family || '').split(',').map((f) => f.trim()).filter(Boolean)
    let css = list.map((f) => GENERIC_FAMILY.test(f) || /^(["']).*\1$/.test(f) ? f : '"' + f.replace(/["\\]/g, '') + '"')
    if(!list.some((f) => GENERIC_FAMILY.test(f))) css.push('system-ui', 'sans-serif')
    return css.join(', ')
}

function fontCss(f){
    return (f.italic ? 'italic ' : '') + (f.weight !== 400 ? f.weight + ' ' : '') + f.pixelSize + 'px ' + familyCss(f.family)
}

// Same metrics as core/TextController.measureTextFast of the current runtime
function measure(text, pixelSize, family, bold, italic, letterSpacing){
    let f = typeof pixelSize === 'object' ? pixelSize : { pixelSize, family, weight: bold ? 700 : 400, italic: !!italic, letterSpacing: letterSpacing || 0 }
    let font = fontCss(f)
    // Do not retain large paragraphs (or their prefixes) in the shared cache.
    let key = text.length <= 1024 ? font + '\n' + (f.letterSpacing || 0) + '\n' + (f.wordSpacing || 0) + '\n' + text : null
    let size = key && measureCache.get(key)
    if(size) return size
    let spacing = (f.letterSpacing || 0) * text.length
    if(f.wordSpacing) spacing += f.wordSpacing * (text.match(/[ \u00a0]/g) || []).length
    if(typeof document === 'undefined'){
        let advance = text.length * f.pixelSize * 0.5 + spacing
        return { width: advance, advance, height: Math.ceil(f.pixelSize * 1.33), line: f.pixelSize * 1.33, ascent: f.pixelSize * 1.06 }
    }
    if(!canvasContext) canvasContext = document.createElement('canvas').getContext('2d')
    canvasContext.font = font
    // Let the browser apply spacing to shaped clusters whenever supported.
    if('letterSpacing' in canvasContext){
        let value = (f.letterSpacing || 0) + 'px'
        if(canvasContext.letterSpacing !== value) canvasContext.letterSpacing = value
        spacing -= (f.letterSpacing || 0) * text.length
    }
    let metrics = canvasContext.measureText(text)
    // advance is the pen advance (QFontMetricsF::horizontalAdvance) that elide and wrap compare with the width;
    // width also covers glyphs reaching past it, like the current runtime's implicit sizes
    let advance = metrics.width + spacing
    let width = metrics.width
    if(Number.isFinite(metrics.actualBoundingBoxLeft) && Number.isFinite(metrics.actualBoundingBoxRight)){
        width = Math.max(width, metrics.actualBoundingBoxLeft + metrics.actualBoundingBoxRight)
    }
    width += spacing
    let height = Number.isFinite(metrics.fontBoundingBoxAscent)
        ? metrics.fontBoundingBoxAscent + metrics.fontBoundingBoxDescent
        : Math.ceil(f.pixelSize * 1.2)
    let ascent = Number.isFinite(metrics.fontBoundingBoxAscent) ? metrics.fontBoundingBoxAscent : f.pixelSize
    size = { width: Math.ceil(width + 1), advance, height: Math.ceil(height), line: height, ascent }
    if(measureCache.size > 10000) measureCache.clear()
    if(key) measureCache.set(key, size)
    return size
}

const NOWRAP = 0, WORDWRAP = 1, WRAPANYWHERE = 3, WRAP = 4

// Avoid segmentation and allocation for the common simple Latin/Cyrillic case.
let segmenter
function boundaries(text){
    if(!/[^\x20-\x7e\u0400-\u0482\u048a-\u04ff]/.test(text)) return null
    let offsets = [0]
    if(typeof Intl !== 'undefined' && Intl.Segmenter){
        if(!segmenter) segmenter = new Intl.Segmenter(undefined, { granularity: 'grapheme' })
        for(let part of segmenter.segment(text)) offsets.push(part.index + part.segment.length)
    } else {
        for(let ch of text) offsets.push(offsets[offsets.length - 1] + ch.length)
    }
    return offsets
}

function advance(text, font){
    return Math.trunc(measure(text, font).advance * 64) / 64
}

// Probe from the start of each line. Measuring successively shorter suffixes
// of a long URL used to take quadratic numbers of canvas measurements.
function breakLines(text, width, font, out){
    // Keep the final piece available to combine with the next word.
    let offsets = boundaries(text)
    let end = offsets ? offsets.length - 1 : text.length
    let at = i => offsets ? offsets[i] : i
    let start = 0
    while(start < end){
        let fits = i => advance(text.slice(at(start), at(i)), font) <= width
        let low = start + 1, high = low
        while(high < end){
            high = Math.min(end, start + 2 * (high - start))
            if(!fits(high)) break
            low = high
        }
        while(low + 1 < high){
            let mid = Math.floor((low + high) / 2)
            if(fits(mid)) low = mid
            else high = mid
        }
        if(low === end) break
        out.push(text.slice(at(start), at(low)))
        start = low
    }
    return text.slice(at(start))
}

// greedy line breaking of one paragraph
function wrapParagraph(paragraph, mode, width, font, out){
    if(paragraph === ''){
        out.push('')
        return
    }
    if(mode === WRAPANYWHERE){
        out.push(advance(paragraph, font) <= width ? paragraph : breakLines(paragraph, width, font, out))
        return
    }
    let tokens = paragraph.split(/(\s+)/).filter(t => t !== '')
    let line = ''
    let breakLongWord = (word) => {
        return mode === WRAP && advance(word, font) > width ? breakLines(word, width, font, out) : word
    }
    for(let token of tokens){
        let candidate = line + token
        if(!line){
            line = /^\s+$/.test(token) ? token : breakLongWord(token)
            continue
        }
        if(advance(candidate.replace(/\s+$/, ''), font) <= width){
            line = candidate
            continue
        }
        if(/^\s+$/.test(token)){
            line = candidate
            continue
        }
        out.push(line.replace(/\s+$/, ''))
        // a word longer than the line: WordWrap lets it overflow, Wrap breaks it
        line = /^\s+$/.test(token) ? token : breakLongWord(token)
    }
    out.push(line.replace(/\s+$/, ''))
}

module.exports = { style, familyCss, fontCss, measure, advance, boundaries, breakLines, NOWRAP, wrapParagraph }
