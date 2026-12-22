// QQuickText's document uses the same browser font for measurement and painting. Canvas font bounds are rounded
// differently from CSS line boxes, so use a normal line box for the font's line spacing.
const { measure, fontCss } = require('../TextLayout')
const metrics = new Map()

function textMetrics(text, font, fractional = false){
    let measured = measure(text, font)
    if(typeof document === 'undefined') return measured
    let css = fontCss(font)
    let key = css + fractional
    let height = metrics.get(key)
    if(height === undefined){
        let span = document.createElement('span')
        span.style.cssText = 'position:absolute;visibility:hidden;white-space:pre;line-height:normal;font:' + css + ';'
        // Measure at a large size to retain the font's fractional line spacing.
        if(fractional) span.style.fontSize = '1000px'
        span.textContent = 'Mg'
        document.body.appendChild(span)
        height = span.getBoundingClientRect().height * (fractional ? font.pixelSize / 1000 : 1)
        span.remove()
        if(metrics.size > 1000) metrics.clear()
        metrics.set(key, height)
    }
    return Object.assign({}, measured, { line: height, height, advance: Math.trunc(measured.advance * 64) / 64 })
}

module.exports = { textMetrics }
