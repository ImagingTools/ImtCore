const engine = require('../Core/engine')
const { toCss } = require('../Core/color')
const { defineType, makeReadonly } = require('../Core/type')
const { Font } = require('./Font')
const { Item, bits } = require('./Item')
const { NOWRAP, familyCss, measure, style, wrapParagraph } = require('./TextLayout')

const STYLE = bits.STYLE

const TEXT = 64

const relayoutText = (text) => text.$updateImplicitSize()

const DEFAULT_FONT = { pixelSize: 12, family: 'Segoe UI', weight: 400, italic: false, underline: false, strikeout: false, capitalization: 0, letterSpacing: 0, wordSpacing: 0 }

function capitalize(text, mode){
    if(mode === 1) return text.toUpperCase()
    if(mode === 2) return text.toLowerCase()
    if(mode === 4) return text.replace(/(^|\s)(\S)/g, (m, s, c) => s + c.toUpperCase())
    return text
}

const ELIDE_LEFT = 0, ELIDE_RIGHT = 1, ELIDE_MIDDLE = 2, ELIDE_NONE = 3
const ELLIPSIS = '…'
// Qt's QTextDocument font-size levels for <font size="1"> through <font size="7">.
const RICH_HEADINGS = {
    H1: { level: 6, top: 18, bottom: 12 }, H2: { level: 5, top: 16, bottom: 12 },
    H3: { level: 4, top: 14, bottom: 12 }, H4: { level: 3, top: 12, bottom: 12 },
    H5: { level: 2, top: 12, bottom: 12 }, H6: { level: 3, top: 0, bottom: 0 },
}
const RICH_FLOW_BLOCKS = new Set(['DIV', 'CENTER', 'P', 'PRE', 'UL', 'OL', 'LI', 'BLOCKQUOTE', 'TABLE', 'HR', 'DL', 'DT', 'DD', 'H1', 'H2', 'H3', 'H4', 'H5', 'H6'])
const RICH_FLOW_SELECTOR = Array.from(RICH_FLOW_BLOCKS).join(',')
const RICH_BLOCKS = new Set(['P', 'PRE', 'UL', 'OL', 'BLOCKQUOTE'])
const RICH_SIZE_FACTORS = [0, 0.7, 0.8, 1, 1.2, 1.5, 2, 2.4]

// the longest form of line with an ellipsis that fits width
function elide(line, mode, width, font){
    if(measure(line, font).advance <= width) return line
    let fits = (s) => measure(s, font).advance <= width
    let lo = 0, hi = line.length
    let make = (n) => {
        if(mode === ELIDE_LEFT) return ELLIPSIS + line.slice(line.length - n)
        if(mode === ELIDE_MIDDLE){
            let head = Math.ceil(n / 2)
            return line.slice(0, head) + ELLIPSIS + line.slice(line.length - (n - head))
        }
        return line.slice(0, n) + ELLIPSIS
    }
    while(lo < hi){
        let mid = (lo + hi + 1) >> 1
        if(fits(make(mid))) lo = mid
        else hi = mid - 1
    }
    return lo > 0 || fits(ELLIPSIS) ? make(lo) : ''
}

// elements of QTextHtmlParser (qtexthtmlparser.cpp)
const HTML_ELEMENTS = new Set(['a', 'address', 'b', 'big', 'blockquote', 'body', 'br', 'caption', 'center', 'cite', 'code', 'dd', 'dfn',
    'div', 'dl', 'dt', 'em', 'font', 'h1', 'h2', 'h3', 'h4', 'h5', 'h6', 'head', 'hr', 'html', 'i', 'img', 'kbd', 'li', 'link', 'meta',
    'nobr', 'ol', 'p', 'pre', 'qt', 's', 'samp', 'script', 'small', 'span', 'strike', 'strong', 'style', 'sub', 'sup', 'table', 'tbody',
    'td', 'tfoot', 'th', 'thead', 'title', 'tr', 'tt', 'u', 'ul', 'var'])

// Qt::mightBeRichText (qtextdocument.cpp): the first tag of the first line must be an element Qt knows, so "<no name>" is plain
function mightBeRichText(text){
    let n = text.length, start = 0
    while(start < n && /\s/.test(text[start])) start++
    if(text.substr(start, 5) === '<?xml'){
        while(start < n){
            if(text[start] === '?' && start + 2 < n && text[start + 1] === '>'){ start += 2; break }
            start++
        }
        while(start < n && /\s/.test(text[start])) start++
    }
    if(text.substr(start, 5).toLowerCase() === '<!doc') return true
    let open = start
    while(open < n && text[open] !== '<' && text[open] !== '\n'){
        if(text[open] === '&' && text.substr(open + 1, 3) === 'lt;') return true
        open++
    }
    if(open >= n || text[open] !== '<') return false
    let close = text.indexOf('>', open)
    if(close < 0) return false
    let tag = ''
    for(let i = open + 1; i < close; i++){
        let c = text[i]
        let space = /\s/.test(c)
        if(/[\p{L}\p{Nd}]/u.test(c)) tag += c.toLowerCase()
        else if(tag && space) break
        else if(tag && c === '/' && i + 1 === close) break
        else if(!space && (tag || c !== '!')) return false
    }
    return HTML_ELEMENTS.has(tag)
}

const RICH_TAGS = new Set(['A', 'B', 'BIG', 'BLOCKQUOTE', 'BR', 'CENTER', 'CITE', 'CODE', 'DD', 'DFN', 'DIV', 'DL', 'DT', 'EM', 'FONT',
    'H1', 'H2', 'H3', 'H4', 'H5', 'H6', 'HR', 'I', 'IMG', 'KBD', 'LI', 'NOBR', 'OL', 'P', 'PRE', 'Q', 'S', 'SAMP', 'SMALL', 'SPAN',
    'STRIKE', 'STRONG', 'SUB', 'SUP', 'TABLE', 'TBODY', 'TD', 'TFOOT', 'TH', 'THEAD', 'TR', 'TT', 'U', 'UL', 'VAR'])
const RICH_ATTRIBUTES = new Set(['href', 'color', 'size', 'face', 'style', 'align', 'width', 'height', 'src', 'colspan', 'rowspan', 'alt', 'title'])

const URL_SCHEMES = new Set(['http', 'https', 'mailto', 'tel', 'ftp', 'qrc', 'file'])
// CSS properties of Qt's rich text subset (richtext-html-subset), none of them loads a url
const RICH_CSS = new Set(['color', 'background-color', 'font-family', 'font-size', 'font-style', 'font-weight', 'font-variant',
    'text-decoration', 'text-transform', 'text-indent', 'text-align', 'line-height', 'word-spacing', 'letter-spacing', 'white-space',
    'vertical-align', 'margin', 'margin-top', 'margin-bottom', 'margin-left', 'margin-right', 'padding', 'padding-top',
    'padding-bottom', 'padding-left', 'padding-right', 'border', 'border-width', 'border-style', 'border-color', 'border-collapse'])

// relative or of a known scheme, read the way a browser does: without tabs, line breaks and leading
// controls or spaces
function safeUrl(value, image){
    let url = value.replace(/[\t\n\r]/g, '').replace(/^[\u0000- ]+/, '')
    let scheme = /^([a-z][a-z0-9+.-]*):/i.exec(url)
    if(!scheme) return true
    let name = scheme[1].toLowerCase()
    return URL_SCHEMES.has(name) || (image && name === 'data' && /^data:image\/(png|gif|jpeg|webp|bmp)[;,]/i.test(url))
}

function safeStyle(value){
    return value.split(';').filter(rule => {
        let colon = rule.indexOf(':')
        return colon > 0 && RICH_CSS.has(rule.slice(0, colon).trim().toLowerCase()) && !/url\s*\(|expression\s*\(|\\/i.test(rule)
    }).join(';')
}

// the subset of HTML Qt renders, without scripts, handlers, unsafe urls or css that loads or covers the page
function sanitize(html, baseSize = 12, richBlocks = false){
    let template = document.createElement('template')
    template.innerHTML = html
    let walk = (node, parentLevel = 3) => {
        for(let child of Array.from(node.childNodes)){
            if(child.nodeType === 1){
                if(!RICH_TAGS.has(child.tagName)){
                    if(child.tagName === 'SCRIPT' || child.tagName === 'STYLE') child.remove()
                    else {
                        walk(child, parentLevel)
                        child.replaceWith(...child.childNodes)
                    }
                    continue
                }
                for(let attr of Array.from(child.attributes)){
                    let name = attr.name.toLowerCase()
                    if(!RICH_ATTRIBUTES.has(name) || ((name === 'href' || name === 'src') && !safeUrl(attr.value, name === 'src'))) child.removeAttribute(attr.name)
                    else if(name === 'style') child.setAttribute(attr.name, safeStyle(attr.value))
                }
                let heading = RICH_HEADINGS[child.tagName]
                let level = heading ? heading.level : parentLevel
                if(heading && !child.style.fontSize) child.style.fontSize = baseSize * RICH_SIZE_FACTORS[level] + 'px'
                if(richBlocks && (heading || RICH_BLOCKS.has(child.tagName))){
                    if(!child.style.marginTop) child.style.marginTop = (heading ? heading.top : 12) + 'px'
                    if(!child.style.marginBottom) child.style.marginBottom = (heading ? heading.bottom : 12) + 'px'
                }
                if(child.tagName === 'FONT' && child.hasAttribute('size')){
                    let size = child.getAttribute('size').trim()
                    let offset = parseInt(size, 10)
                    if(Number.isFinite(offset)){
                        level = Math.max(1, Math.min(7, /^[+-]/.test(size) ? parentLevel + offset : offset))
                        child.style.fontSize = baseSize * RICH_SIZE_FACTORS[level] + 'px'
                    }
                    child.removeAttribute('size')
                }
                if(child.tagName === 'A') child.style.pointerEvents = 'auto'
                if(richBlocks && child.tagName === 'DIV' && !child.style.cssText && !child.querySelector(RICH_FLOW_SELECTOR)){
                    // QTextDocument starts a block at <div>, while text after </div> continues that block.
                    let following = child.nextSibling
                    while(following && !(following.nodeType === 1 && RICH_FLOW_BLOCKS.has(following.tagName))){
                        let next = following.nextSibling
                        child.appendChild(following)
                        following = next
                    }
                }
                walk(child, level)
            } else if(child.nodeType !== 3){
                child.remove()
            }
        }
    }
    walk(template.content)
    if(richBlocks){
        // QTextDocument omits the outer block margins and collapses adjacent block margins.
        for(let edge of ['first', 'last']){
            let node = template.content
            while(node){
                let children = Array.from(node.childNodes).filter(child => child.nodeType !== 3 || child.textContent.trim())
                node = edge === 'first' ? children[0] : children[children.length - 1]
                if(!node || node.nodeType !== 1) break
                if(RICH_HEADINGS[node.tagName] || RICH_BLOCKS.has(node.tagName)){
                    node.style[edge === 'first' ? 'marginTop' : 'marginBottom'] = '0px'
                }
                if(!['DIV', 'CENTER', 'BLOCKQUOTE', 'UL', 'OL', 'LI'].includes(node.tagName)) break
            }
        }
    }
    return template.content
}

class Text extends Item {
    constructor(parent = null){
        super(parent)
        this.$layout = null
        this.$text = null
        if(this.$dom){
            // the text sits in an inner block, aligned by the flex box like the current runtime renders it;
            // child items of the Text stay next to it
            this.$dom.className = 'jq2 jq2-text'
            this.$text = document.createElement('div')
            this.$text.className = 'jq2-text-inner'
            this.$dom.appendChild(this.$text)
            this.$dom.addEventListener('click', (e) => {
                let link = e.target && e.target.closest ? e.target.closest('a') : null
                if(!link) return
                e.preventDefault()
                engine.batch(() => engine.emitArgs(this, Text.SIGNAL_linkActivated, [link.getAttribute('href') || '']))
            })
        }
        // QQuickTextPrivate::updateLayout: a Text made by a component lays out once at componentComplete, not after
        // each property its creation sets (outside a creation it completes at once)
        engine.scheduleComponentComplete(this)
        this.$updateImplicitSize()
    }

    $componentComplete(){
        super.$componentComplete()
        if(this.$layoutPending){
            this.$layoutPending = false
            this.$updateImplicitSize()
        }
    }

    $font(){
        let font = this.$v[Text.FONT]
        return font ? font.$info() : DEFAULT_FONT
    }

    $isRich(){
        let format = this.$v[Text.TEXTFORMAT]
        if(format === Text.RichText || format === Text.StyledText) return true
        if(format === Text.AutoText) return mightBeRichText(this.$v[Text.TEXT])
        return false
    }

    $lineHeight(font){
        let natural = measure('M', font).height
        let lh = this.$v[Text.LINEHEIGHT]
        return this.$v[Text.LINEHEIGHTMODE] === 1 ? lh : natural * lh
    }

    $padding(side){
        let v = this.$v
        let own = v[side]
        return own === undefined || own < 0 || own !== own ? v[Text.PADDING] : own
    }

    // QQuickTextPrivate::updateSize: natural size for the implicit size, wrapped / elided lines for painting
    $relayout(){
        let v = this.$v
        let font = this.$font()
        let text = capitalize(String(v[Text.TEXT]), font.capitalization)
        let left = this.$padding(Text.LEFTPADDING), right = this.$padding(Text.RIGHTPADDING)
        let top = this.$padding(Text.TOPPADDING), bottom = this.$padding(Text.BOTTOMPADDING)
        let lh = this.$lineHeight(font)
        if(this.$isRich()){
            this.$layout = { rich: true, text, lh, left, right, top, bottom }
            return this.$layout
        }
        let paragraphs = text.replace(/\r\n?/g, '\n').replace(/\u2028/g, '\n').split('\n')
        let natural = 0
        for(let p of paragraphs) natural = Math.max(natural, p ? measure(p, font).width : 0)

        let explicitWidth = this.$explicit & 1
        let explicitHeight = this.$explicit & 2
        let available = explicitWidth ? Math.max(0, v[Item.WIDTH] - left - right) : Infinity
        let wrap = v[Text.WRAPMODE]
        let lines = []
        if(wrap !== NOWRAP && available !== Infinity) for(let p of paragraphs) wrapParagraph(p, wrap, available, font, lines)
        else lines = paragraphs.slice()

        let mode = v[Text.ELIDE]
        let maxLines = v[Text.MAXIMUMLINECOUNT]
        let limit = maxLines > 0 ? maxLines : Infinity
        if(mode !== ELIDE_NONE && wrap !== NOWRAP && explicitHeight && lh > 0){
            limit = Math.min(limit, Math.max(1, Math.floor((v[Item.HEIGHT] - top - bottom) / lh)))
        }
        let truncated = false
        if(lines.length > limit){
            truncated = true
            let rest = lines.slice(limit - 1).join(' ')
            lines = lines.slice(0, limit)
            if(mode === ELIDE_RIGHT && available !== Infinity) lines[limit - 1] = elide(rest, ELIDE_RIGHT, available, font)
        }
        if(mode !== ELIDE_NONE && available !== Infinity && (wrap === NOWRAP || mode !== ELIDE_RIGHT)){
            lines = lines.map(line => {
                let e = elide(line, mode, available, font)
                if(e !== line) truncated = true
                return e
            })
        }
        let contentWidth = 0
        for(let line of lines) contentWidth = Math.max(contentWidth, line ? measure(line, font).width : 0)
        this.$layout = { rich: false, lines, lh, left, right, top, bottom, natural, contentWidth, contentHeight: lines.length * lh, truncated }
        return this.$layout
    }

    $updateImplicitSize(){
        if(!(this.$f & engine.COMPLETED)){
            this.$layoutPending = true
            return
        }
        let layout = this.$relayout()
        let v = this.$v
        engine.markDirty(this, TEXT)
        if(layout.rich){
            this.$measureRich(layout)
        }
        let unwrappedLines = layout.rich ? 1 : String(v[Text.TEXT]).split('\n').length
        let maxLines = v[Text.MAXIMUMLINECOUNT]
        let heightLines = layout.rich ? 1 : (this.$explicit & 1) && v[Text.WRAPMODE] !== NOWRAP ? layout.lines.length : Math.min(unwrappedLines, maxLines > 0 ? maxLines : Infinity)
        let width = (layout.rich ? layout.naturalWidth : layout.natural) + layout.left + layout.right
        let textHeight = heightLines * layout.lh
        // several lines at the font's own line height are one block, rounded once like the current runtime measures it
        if(heightLines > 1 && v[Text.LINEHEIGHTMODE] === 0 && v[Text.LINEHEIGHT] === 1) textHeight = Math.ceil(heightLines * measure('M', this.$font()).line + 1)
        let height = (layout.rich ? layout.implicitHeight : textHeight) + layout.top + layout.bottom
        this.$write(Item.IMPLICITWIDTH, Math.ceil(width))
        this.$write(Item.IMPLICITHEIGHT, layout.rich ? height : Math.ceil(height))
        let contentWidth = layout.contentWidth
        let contentHeight = layout.rich ? layout.naturalHeight : layout.contentHeight
        this.$write(Text.CONTENTWIDTH, contentWidth)
        this.$write(Text.CONTENTHEIGHT, contentHeight)
        this.$write(Text.PAINTEDWIDTH, contentWidth)
        this.$write(Text.PAINTEDHEIGHT, contentHeight)
        // QQuickTextPrivate::updateBaselineOffset: the first line's ascent below the top padding
        this.$write(Item.BASELINEOFFSET, layout.top + measure('M', this.$font()).ascent)
        this.$write(Text.LINECOUNT, layout.rich ? (v[Text.TEXTFORMAT] === Text.RichText ? 1 : layout.lineCount) : layout.lines.length)
        this.$write(Text.TRUNCATED, !!layout.truncated)
    }

    $measureRich(layout){
        if(typeof document === 'undefined'){
            layout.naturalWidth = layout.text.length * 7
            layout.naturalHeight = layout.implicitHeight = layout.lh
            layout.contentWidth = (this.$explicit & 1) && this.$v[Text.TEXTFORMAT] === Text.RichText
                ? Math.max(0, this.$v[Item.WIDTH] - layout.left - layout.right, layout.naturalWidth)
                : layout.naturalWidth
            layout.lineCount = 1
            return
        }
        const wrapping = this.$v[Text.WRAPMODE] !== NOWRAP && (this.$explicit & 1)
        const width = Math.max(0, this.$v[Item.WIDTH] - layout.left - layout.right)
        const makeProbe = (wrap) => {
            let probe = document.createElement('div')
            probe.className = 'jq2-text-inner'
            probe.style.cssText = 'position:absolute;display:inline-block;box-sizing:content-box;visibility:hidden;left:-10000px;top:0;white-space:' + (wrap ? 'normal' : 'nowrap') + ';'
            this.$styleFont(probe.style, this.$font(), layout.lh)
            probe.style.width = wrap ? width + 'px' : 'max-content'
            probe.appendChild(sanitize(layout.text, this.$font().pixelSize || 12, this.$v[Text.TEXTFORMAT] === Text.RichText))
            document.body.appendChild(probe)
            return probe
        }
        let natural = makeProbe(false)
        let probe = wrapping ? makeProbe(true) : natural
        layout.naturalWidth = Math.ceil(natural.scrollWidth)
        layout.contentWidth = layout.naturalWidth
        if(this.$explicit & 1){
            if(this.$v[Text.TEXTFORMAT] === Text.RichText) layout.contentWidth = Math.max(width, Math.ceil(probe.scrollWidth))
            else if(wrapping){
                let walker = document.createTreeWalker(probe, NodeFilter.SHOW_TEXT)
                let left = Infinity, right = -Infinity, node
                let textRange = document.createRange()
                while((node = walker.nextNode())){
                    textRange.selectNodeContents(node)
                    for(let rect of textRange.getClientRects()){
                        left = Math.min(left, rect.left)
                        right = Math.max(right, rect.right)
                    }
                }
                layout.contentWidth = right >= left ? Math.ceil(right - left) : 0
            }
        }
        layout.naturalHeight = layout.implicitHeight = Math.ceil(probe.scrollHeight)
        let range = document.createRange()
        range.selectNodeContents(probe)
        let lines = new Set(Array.from(range.getClientRects(), rect => Math.round(rect.top * 10) / 10))
        layout.lineCount = Math.max(1, lines.size)
        // a QTextDocument with a line height: each line is the height in QFixed (1/64), and the last one does not count its extra space
        if(this.$v[Text.LINEHEIGHTMODE] !== 0 || this.$v[Text.LINEHEIGHT] !== 1){
            let span = Math.floor(layout.lh * 64) / 64
            layout.naturalHeight = Math.max(1, Math.round(probe.scrollHeight / layout.lh)) * span
            layout.implicitHeight = layout.naturalHeight - Math.floor(span - measure('M', this.$font()).height)
        }
        if(probe !== natural) probe.remove()
        natural.remove()
    }

    $styleFont(s, font, lh){
        s.fontSize = font.pixelSize + 'px'
        s.fontFamily = familyCss(font.family)
        s.fontWeight = font.weight
        s.fontStyle = font.italic ? 'italic' : ''
        s.textDecoration = [font.underline ? 'underline' : '', font.strikeout ? 'line-through' : ''].join(' ').trim()
        s.fontVariant = font.capitalization === 3 ? 'small-caps' : ''
        s.letterSpacing = font.letterSpacing ? font.letterSpacing + 'px' : ''
        s.wordSpacing = font.wordSpacing ? font.wordSpacing + 'px' : ''
        // the default line height is the font's own, as the current runtime renders it
        let natural = this.$v[Text.LINEHEIGHTMODE] === 0 && this.$v[Text.LINEHEIGHT] === 1
        s.lineHeight = natural ? 'normal' : lh + 'px'
    }

    $write(id, value){
        super.$write(id, value)
        if((id === Item.WIDTH && (this.$explicit & 1)) || (id === Item.HEIGHT && (this.$explicit & 2))){
            if(this.$v[Text.WRAPMODE] !== NOWRAP || this.$v[Text.ELIDE] !== ELIDE_NONE || this.$isRich()) this.$updateImplicitSize()
            else engine.markDirty(this, TEXT)
        }
    }

    $paint(dirty){
        super.$paint(dirty)
        if(!this.$dom) return
        let s = this.$dom.style
        if(dirty & STYLE) s.color = toCss(this.$v[Text.COLOR])
        if(dirty & (TEXT | bits.GEOMETRY)){
            let layout = this.$layout || this.$relayout()
            let v = this.$v
            if(dirty & TEXT){
                this.$styleFont(s, this.$font(), layout.lh)
                let h = this.$effectiveHAlign()
                s.textAlign = h & 2 ? 'right' : h & 4 ? 'center' : h & 8 ? 'justify' : 'left'
                s.justifyContent = h & 2 ? 'flex-end' : h & 4 ? 'center' : 'flex-start'
                let valign = v[Text.VERTICALALIGNMENT]
                s.alignItems = valign & 0x40 ? 'flex-end' : valign & 0x80 ? 'center' : 'flex-start'
                s.paddingLeft = layout.left + 'px'
                s.paddingRight = layout.right + 'px'
                s.paddingTop = layout.top + 'px'
                s.paddingBottom = layout.bottom + 'px'
                let inner = this.$text
                if(layout.rich){
                    inner.style.whiteSpace = v[Text.WRAPMODE] !== NOWRAP && (this.$explicit & 1) ? 'normal' : 'nowrap'
                    inner.replaceChildren(sanitize(layout.text, this.$font().pixelSize || 12, this.$v[Text.TEXTFORMAT] === Text.RichText))
                    // a link is drawn in linkColor, unless its HTML gives it a color (QQuickTextDocumentWithImageResources)
                    for(let link of inner.querySelectorAll('a[href]')){
                        if(!link.style.color) link.style.color = toCss(v[Text.LINKCOLOR])
                    }
                } else {
                    inner.style.whiteSpace = 'pre'
                    inner.textContent = layout.lines.join('\n')
                }
            }
        }
    }

    linkAt(x, y){
        if(!this.$dom || typeof document === 'undefined') return ''
        let rect = this.$dom.getBoundingClientRect()
        let el = document.elementFromPoint(rect.left + x, rect.top + y)
        let link = el && el.closest ? el.closest('a') : null
        return link && this.$dom.contains(link) ? link.getAttribute('href') || '' : ''
    }

    forceLayout(){ this.$updateImplicitSize() }
}

const paddingChanged = (text) => text.$updateImplicitSize()

defineType(Text, {
    props: {
        text: { kind: 'string', effect: relayoutText },
        color: { kind: 'color', effect: style },
        font: { group: Font },
        horizontalAlignment: {
            kind: 'int',
            initial: 1,
            effect: (t) => {
                engine.markDirty(t, TEXT)
                engine.emit(t, Text.SIGNAL_effectiveHorizontalAlignmentChanged)
            },
        },
        // QQuickText::effectiveHAlign: an alignment set explicitly is to the other side in a mirrored item
        effectiveHorizontalAlignment: {
            kind: 'int',
            readonly: true,
            get(){
                engine.track(this, Text.SIGNAL_effectiveHorizontalAlignmentChanged)
                return this.$effectiveHAlign()
            },
        },
        verticalAlignment: { kind: 'int', initial: 32, effect: (t) => engine.markDirty(t, TEXT) },
        wrapMode: { kind: 'int', effect: relayoutText },
        elide: { kind: 'int', initial: ELIDE_NONE, effect: relayoutText },
        maximumLineCount: { kind: 'int', initial: 2147483647, effect: relayoutText },
        lineHeight: { kind: 'real', initial: 1, effect: relayoutText },
        lineHeightMode: { kind: 'int', effect: relayoutText },
        textFormat: { kind: 'int', initial: 2, effect: relayoutText },
        padding: { kind: 'real', effect: paddingChanged },
        leftPadding: { kind: 'real', initial: NaN, effect: paddingChanged },
        rightPadding: { kind: 'real', initial: NaN, effect: paddingChanged },
        topPadding: { kind: 'real', initial: NaN, effect: paddingChanged },
        bottomPadding: { kind: 'real', initial: NaN, effect: paddingChanged },
        lineCount: { kind: 'int', initial: 1, readonly: true },
        contentWidth: { kind: 'real', readonly: true },
        contentHeight: { kind: 'real', readonly: true },
        paintedWidth: { kind: 'real', readonly: true },
        paintedHeight: { kind: 'real', readonly: true },
        truncated: { kind: 'bool', readonly: true },
        hoveredLink: { kind: 'string', readonly: true },
        linkColor: { kind: 'color', initial: '#0000ff', effect: (t) => engine.markDirty(t, TEXT) },
        style: 'int',
        styleColor: 'color',
        baseUrl: 'string',
        renderType: 'int',
        fontSizeMode: 'int',
        minimumPixelSize: { kind: 'int', initial: 12 },
        minimumPointSize: { kind: 'int', initial: 12 },
        antialiasing: { kind: 'bool', initial: true },
    },
    signals: ['linkActivated(link)', 'linkHovered(link)', 'lineLaidOut(line)'],
})
Object.assign(Text.prototype, {
    $effectiveHAlign(){
        let h = this.$v[Text.HORIZONTALALIGNMENT]
        if(!this.$hAlignExplicit || !require('./LayoutMirroring').mirrored(this)) return h
        return h === 1 ? 2 : h === 2 ? 1 : h
    },
    $mirrorChanged(){
        engine.markDirty(this, TEXT)
        engine.emit(this, Text.SIGNAL_effectiveHorizontalAlignmentChanged)
    },
})
// a written alignment is explicit (hAlignImplicit false); undefined resets it (resetHAlign)
{
    let base = Text.prototype.$write
    Text.prototype.$write = function(id, value){
        if(id === Text.HORIZONTALALIGNMENT){
            this.$hAlignExplicit = value !== undefined
            if(value === undefined) value = 1
        }
        base.call(this, id, value)
    }
}

Object.assign(Text, { AlignLeft: 0x1, AlignRight: 0x2, AlignHCenter: 0x4, AlignJustify: 0x8, AlignTop: 0x20, AlignBottom: 0x40, AlignVCenter: 0x80 }, {
    NoWrap: 0, WordWrap: 1, WrapAnywhere: 3, Wrap: 4, WrapAtWordBoundaryOrAnywhere: 4,
    ElideLeft: 0, ElideRight: 1, ElideMiddle: 2, ElideNone: 3,
    PlainText: 0, RichText: 1, AutoText: 2, StyledText: 4, MarkdownText: 3,
    ProportionalHeight: 0, FixedHeight: 1,
    Normal: 0, Outline: 1, Raised: 2, Sunken: 3,
    FixedSize: 0, HorizontalFit: 1, VerticalFit: 2, Fit: 3,
    QtRendering: 0, NativeRendering: 1, CurveRendering: 2,
})

// read-only in Qt, writable in the base class
makeReadonly(Text, 'implicitWidth')
makeReadonly(Text, 'implicitHeight')

module.exports = { Text }
