const { familyCss, boundaries } = require('./TextLayout')
const { toCss } = require('../Core/color')

// Draw the same run positions used to report StyledText metrics. The DOM never interprets the input markup.
function render(container, layout, base, color, linkColor, options = {}){
    let children = document.createDocumentFragment()
    let firstLine = layout.lines[0]
    for(let line of layout.lines){
        let ascent = 0
        for(let item of line.items) ascent = Math.max(ascent, item.img ? item.height : item.info.ascent)
        for(let item of line.items){
            let text = item.text
            if(options.ellipsis && line === firstLine){
                let limit = options.ellipsis.available - options.ellipsis.width
                if(item.x >= limit) continue
                if(!item.img && text && item.x + item.info.advance(text) > limit){
                    let offsets = boundaries(text)
                    let at = i => offsets ? offsets[i] : i
                    let low = 0, high = offsets ? offsets.length - 1 : text.length
                    while(low < high){
                        let mid = Math.ceil((low + high) / 2)
                        if(item.x + item.info.advance(text.slice(0, at(mid))) <= limit) low = mid
                        else high = mid - 1
                    }
                    text = text.slice(0, at(low))
                }
            }
            if(item.img){
                let image = document.createElement('img')
                image.style.cssText = 'position:absolute;left:' + item.x + 'px;top:' + (line.y + ascent - item.height) + 'px;width:' + item.width + 'px;height:' + item.height + 'px;'
                image.onload = () => options.onImageLoad && options.onImageLoad(item.src, image)
                image.src = options.resolveUrl ? options.resolveUrl(item.src) : item.src
                children.appendChild(image)
                continue
            }
            if(!text) continue
            let style = item.style, font = item.info.font
            let span = document.createElement('span')
            span.textContent = text
            let shift = style.script === -1 ? item.info.size * 0.35 : style.script === 1 ? -item.info.size * 0.55 : 0
            span.style.cssText = 'position:absolute;white-space:pre;line-height:normal;left:' + item.x + 'px;top:' + (line.y + ascent - item.info.ascent + shift) + 'px;'
            span.style.fontFamily = familyCss(font.family)
            span.style.fontSize = font.pixelSize + 'px'
            span.style.fontWeight = String(font.weight)
            span.style.fontStyle = font.italic ? 'italic' : 'normal'
            span.style.textDecoration = [style.underline || base.underline ? 'underline' : '', style.strike || base.strikeout ? 'line-through' : ''].filter(Boolean).join(' ')
            // Letter and word spacing inherit from the Text element.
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
    if(options.ellipsis && firstLine && options.ellipsis.width <= options.ellipsis.available){
        // A trailing space can be a separate formatted run. Drop it before the ellipsis.
        while(children.lastChild && children.lastChild.tagName === 'SPAN'){
            let tail = children.lastChild
            tail.textContent = tail.textContent.replace(/[ \t]+$/, '')
            if(tail.textContent) break
            tail.remove()
        }
        let line = firstLine
        let ellipsis = document.createElement('span')
        ellipsis.textContent = '…'
        ellipsis.style.cssText = 'position:absolute;white-space:pre;line-height:normal;left:' + (options.ellipsis.available - options.ellipsis.width) + 'px;top:' + line.y + 'px;'
        ellipsis.style.fontFamily = familyCss(base.family)
        ellipsis.style.fontSize = base.pixelSize + 'px'
        ellipsis.style.fontWeight = String(base.weight)
        ellipsis.style.fontStyle = base.italic ? 'italic' : 'normal'
        ellipsis.style.color = toCss(color)
        children.appendChild(ellipsis)
    }
    container.replaceChildren(children)
}

module.exports = { render }
