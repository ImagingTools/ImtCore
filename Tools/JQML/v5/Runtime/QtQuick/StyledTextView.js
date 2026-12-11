const { familyCss } = require('./TextLayout')
const { toCss } = require('../Core/color')

// Draw the same run positions used to report StyledText metrics. The DOM never interprets the input markup.
function render(container, layout, base, color, linkColor, options = {}){
    let children = document.createDocumentFragment()
    for(let line of layout.lines){
        let ascent = 0
        for(let item of line.items) ascent = Math.max(ascent, item.img ? item.height : item.info.ascent)
        for(let item of line.items){
            if(item.img){
                let image = document.createElement('img')
                image.style.cssText = 'position:absolute;left:' + item.x + 'px;top:' + (line.y + ascent - item.height) + 'px;width:' + item.width + 'px;height:' + item.height + 'px;'
                image.onload = () => options.onImageLoad && options.onImageLoad(item.src, image)
                image.src = options.resolveUrl ? options.resolveUrl(item.src) : item.src
                children.appendChild(image)
                continue
            }
            if(!item.text) continue
            let style = item.style, font = item.info.font
            let span = document.createElement('span')
            span.textContent = item.text
            let shift = style.script === -1 ? item.info.size * 0.35 : style.script === 1 ? -item.info.size * 0.55 : 0
            span.style.cssText = 'position:absolute;white-space:pre;line-height:normal;left:' + item.x + 'px;top:' + (line.y + ascent - item.info.ascent + shift) + 'px;'
            span.style.fontFamily = familyCss(font.family)
            span.style.fontSize = font.pixelSize + 'px'
            span.style.fontWeight = String(font.weight)
            span.style.fontStyle = font.italic ? 'italic' : 'normal'
            span.style.textDecoration = [style.underline || base.underline ? 'underline' : '', style.strike || base.strikeout ? 'line-through' : ''].filter(Boolean).join(' ')
            span.style.letterSpacing = base.letterSpacing ? base.letterSpacing + 'px' : ''
            span.style.color = toCss(style.href !== null ? linkColor : style.color !== null ? style.color : color)
            if(style.background) span.style.backgroundColor = toCss(style.background)
            if(style.href !== null){
                span.dataset.href = style.href
                span.style.pointerEvents = 'auto'
                span.style.cursor = 'pointer'
            }
            children.appendChild(span)
        }
    }
    container.replaceChildren(children)
}

module.exports = { render }
