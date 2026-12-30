const engine = require('../Core/engine')
const { toCss } = require('../Core/color')
const { defineType, makeReadonly } = require('../Core/type')
const { Font } = require('./Font')
const { Item, bits } = require('./Item')
const { NOWRAP, familyCss, measure, advance, boundaries, style, wrapParagraph } = require('./TextLayout')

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
// the longest form of line with an ellipsis that fits width
function elide(line, mode, width, font, force = false){
    let fits = s => advance(s, font) <= width
    if(!force && fits(line)) return line
    if(!fits(ELLIPSIS)) return ''
    let offsets = boundaries(line)
    let at = i => offsets ? offsets[i] : i
    let count = offsets ? offsets.length - 1 : line.length
    let lo = 0, hi = count
    let make = (n) => {
        if(mode === ELIDE_LEFT) return ELLIPSIS + line.slice(at(count - n))
        if(mode === ELIDE_MIDDLE){
            let head = Math.ceil(n / 2)
            return line.slice(0, at(head)) + ELLIPSIS + line.slice(at(count - (n - head)))
        }
        return line.slice(0, at(n)) + ELLIPSIS
    }
    while(lo < hi){
        let mid = (lo + hi + 1) >> 1
        if(fits(make(mid))) lo = mid
        else hi = mid - 1
    }
    return make(lo)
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
            let hover = (link) => engine.batch(() => {
                if(this.$v[Text.HOVEREDLINK] === link) return
                this.$write(Text.HOVEREDLINK, link)
                engine.emitArgs(this, Text.SIGNAL_linkHovered, [link])
            })
            this.$dom.addEventListener('pointermove', (e) => {
                let link = e.target && e.target.closest ? e.target.closest('[data-href]') : null
                hover(link && this.$text.contains(link) ? link.dataset.href : '')
            })
            this.$dom.addEventListener('pointerleave', () => hover(''))
            this.$dom.addEventListener('click', (e) => {
                let link = e.target && e.target.closest ? e.target.closest('a,[data-href]') : null
                if(!link) return
                e.preventDefault()
                engine.batch(() => engine.emitArgs(this, Text.SIGNAL_linkActivated, [link.getAttribute('href') || link.dataset.href || '']))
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
        let natural = require('./TextDocument/TextMetrics').textMetrics('M', font).height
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
        if(this.$v[Text.TEXTFORMAT] !== Text.RichText){
            this.$richDocument = null
            this.$richSource = null
            if(this.$text) this.$text.$jq2Blocks = null
        }
        if(!this.$isRich() || v[Text.TEXTFORMAT] === Text.RichText){
            this.$styledDocument = null
            this.$styledSource = null
        }
        if(this.$isRich()){
            this.$layout = { rich: true, text, lh, left, right, top, bottom }
            return this.$layout
        }
        let paragraphs = text.replace(/\r\n?/g, '\n').replace(/\u2028/g, '\n').split('\n')
        let natural = 0
        for(let p of paragraphs) natural = Math.max(natural, p ? require('./TextDocument/TextMetrics').textMetrics(p, font).advance : 0)

        let explicitWidth = this.$explicit & 1
        let explicitHeight = this.$explicit & 2
        let available = explicitWidth ? Math.max(0, v[Item.WIDTH] - left - right) : Infinity
        let wrap = v[Text.WRAPMODE]
        let mode = v[Text.ELIDE]
        let noRoom = mode !== ELIDE_NONE && available === 0 && text.length > 0
        let lines = []
        if(noRoom) lines.push('')
        else if(wrap !== NOWRAP && available !== Infinity) for(let p of paragraphs) wrapParagraph(p, wrap, available, font, lines)
        else lines = paragraphs.slice()

        let maxLines = v[Text.MAXIMUMLINECOUNT]
        let limit = maxLines > 0 ? maxLines : Infinity
        if(mode !== ELIDE_NONE && wrap !== NOWRAP && explicitHeight && lh > 0){
            limit = Math.min(limit, Math.max(1, Math.floor((v[Item.HEIGHT] - top - bottom) / lh)))
        }
        let truncated = noRoom
        if(lines.length > limit){
            truncated = true
            lines.length = limit
            if(mode === ELIDE_RIGHT && available !== Infinity){
                lines[limit - 1] = elide(lines[limit - 1], mode, available, font, true)
            }
        } else if(mode !== ELIDE_NONE && available > 0 && available !== Infinity && lines.length === 1){
            let line = lines[0]
            let result = elide(line, mode, available, font)
            truncated = result !== line
            // QTextEngine preserves a single UTF-16 code unit even if it overflows.
            if(line.length !== 1) lines[0] = result
        }
        let contentWidth = 0
        for(let line of lines) contentWidth = Math.max(contentWidth, line ? require('./TextDocument/TextMetrics').textMetrics(line, font).advance : 0)
        let lineCount = noRoom ? 0 : lines.length
        this.$layout = { rich: false, lines, lineCount, lh, left, right, top, bottom, natural, contentWidth, contentHeight: lines.length * lh, truncated }
        return this.$layout
    }

    $updateImplicitSize(){
        if(!engine.inUpdate()) return engine.batch(() => this.$updateImplicitSize())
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
        this.$write(Item.IMPLICITWIDTH, width)
        // A binding such as width: implicitWidth can synchronously replace this layout.
        if(layout !== this.$layout) return
        this.$write(Item.IMPLICITHEIGHT, layout.rich ? height : Math.ceil(height))
        if(layout !== this.$layout) return
        let contentWidth = layout.contentWidth
        let contentHeight = layout.rich ? layout.naturalHeight : layout.contentHeight
        this.$write(Text.CONTENTWIDTH, contentWidth)
        this.$write(Text.CONTENTHEIGHT, contentHeight)
        this.$write(Text.PAINTEDWIDTH, contentWidth)
        this.$write(Text.PAINTEDHEIGHT, contentHeight)
        // QQuickTextPrivate::updateBaselineOffset: the first line's ascent below the top padding
        this.$write(Item.BASELINEOFFSET, layout.top + (layout.baseline === undefined ? measure('M', this.$font()).ascent : layout.baseline))
        this.$write(Text.LINECOUNT, v[Text.TEXTFORMAT] === Text.RichText ? 1 : layout.lineCount)
        this.$write(Text.TRUNCATED, !!layout.truncated)
    }

    $measureRich(layout){
        if(this.$v[Text.TEXTFORMAT] === Text.RichText) return this.$measureDocument(layout)
        const { parseRichText, layoutRichText } = require('./StyledTextLayout')
        const { textMetrics } = require('./TextDocument/TextMetrics')
        if(this.$styledSource !== layout.text){
            this.$styledDocument = parseRichText(layout.text, true)
            this.$styledSource = layout.text
        }
        for(let block of this.$styledDocument.blocks) for(let run of block.runs){
            if(!run.img) continue
            let size = this.$richImageSizes && this.$richImageSizes.get(run.src)
            if(!size) continue
            let w = run.requestedWidth, h = run.requestedHeight
            run.width = Number.isFinite(w) ? w : Number.isFinite(h) ? size.width * h / size.height : size.width
            run.height = Number.isFinite(h) ? h : Number.isFinite(w) ? size.height * w / size.width : size.height
        }
        let base = this.$font()
        let fonts = new Map()
        let get = (family, size, bold, italic) => {
            let key = [family, size, bold, italic].join('|')
            if(fonts.has(key)) return fonts.get(key)
            let font = Object.assign({}, base, { family, pixelSize: size, weight: bold ? 700 : base.weight, italic })
            let metric = textMetrics('', font)
            let info = { font, size, ascent: metric.ascent, lineHeight: metric.line, lineSpacing: metric.line,
                advance: text => advance(text, font) }
            fonts.set(key, info)
            return info
        }
        let width = this.$explicit & 1 ? Math.max(0, this.$v[Item.WIDTH] - layout.left - layout.right) : 0
        let mode = this.$v[Text.WRAPMODE]
        if(this.$v[Text.LINEHEIGHTMODE] === 1){
            for(let block of this.$styledDocument.blocks) block.lineHeight = { px: this.$v[Text.LINEHEIGHT] }
        } else {
            for(let block of this.$styledDocument.blocks) block.lineHeight = null
        }
        let styled = layoutRichText(this.$styledDocument, {
            fonts: { get }, family: base.family, size: base.pixelSize, bold: base.weight >= 700, italic: base.italic,
            width, wrap: mode === NOWRAP ? 'none' : mode === 1 ? 'word' : 'anywhere', styled: true,
            lineHeightFactor: this.$v[Text.LINEHEIGHTMODE] === 1 ? 1 : this.$v[Text.LINEHEIGHT], align: this.$effectiveHAlign(),
        })
        layout.styled = styled
        let first = styled.lines[0]
        if(first){
            let ascent = 0
            for(let item of first.items) ascent = Math.max(ascent, item.img ? item.height : item.info.ascent)
            layout.baseline = first.y + ascent
        }
        layout.naturalWidth = styled.naturalWidth
        layout.naturalHeight = layout.contentHeight = styled.contentHeight
        layout.implicitHeight = styled.implicitHeight
        layout.contentWidth = styled.contentWidth
        layout.lineCount = Math.max(1, styled.lines.filter(line => !line.trailingSynthetic && !line.spacer).length)
        // QQuickText elides a single StyledText line while preserving the formatted runs.
        if((this.$explicit & 1) && this.$v[Text.ELIDE] === ELIDE_RIGHT && layout.lineCount === 1 && styled.contentWidth > width){
            layout.truncated = true
            if(width > 0 && first && first.items.length === 1 && first.items[0].text && first.items[0].text.length === 1) return
            let dots = advance(ELLIPSIS, base)
            layout.styledElide = { width: dots, available: width }
            layout.contentWidth = dots <= width ? width : 0
            if(width === 0) layout.lineCount = 0
        }
    }

    $measureDocument(layout){
        const RT = require('./TextDocument/RichText')
        const { Layouter } = require('./TextDocument/Layout')
        let source = '<style>a { color:' + toCss(this.$v[Text.LINKCOLOR]) + ' }</style>' + layout.text
        if(!this.$richDocument || this.$richSource !== source){
            this.$richDocument = RT.createDocument()
            RT.setDocumentHtml(this.$richDocument, source)
            this.$richSource = source
        }
        let font = Object.assign({ pointSize: 9, sizeUnit: 'px' }, this.$font())
        let width = this.$explicit & 1 ? Math.max(0, this.$v[Item.WIDTH] - layout.left - layout.right) : Infinity
        let options = {
            textMarkers: true,
            font, measure: (text, font) => require('./TextDocument/TextMetrics').textMetrics(text, font, true), width, wrapMode: width === Infinity ? NOWRAP : this.$v[Text.WRAPMODE],
            alignment: this.$effectiveHAlign(), margin: 0, alignWidth: width === Infinity ? 0 : width,
            imageSize: name => this.$richImageSizes && this.$richImageSizes.get(name),
            lineHeightOverride: this.$v[Text.LINEHEIGHTMODE] || this.$v[Text.LINEHEIGHT] !== 1
                ? { type: this.$v[Text.LINEHEIGHTMODE] === 1 ? 2 : 1, value: this.$v[Text.LINEHEIGHTMODE] === 1 ? this.$v[Text.LINEHEIGHT] : this.$v[Text.LINEHEIGHT] * 100 } : null,
        }
        let layouter = new Layouter(this.$richDocument, options)
        let painted = layouter.layout()
        let natural = width === Infinity ? painted : new Layouter(this.$richDocument, Object.assign({}, options, { width: Infinity, wrapMode: NOWRAP, alignWidth: 0 })).layout()
        layout.document = { doc: this.$richDocument, layout: painted, layouter }
        let first = painted.blocks[0] && painted.blocks[0].lines[0]
        if(first) layout.baseline = first.top + first.ascent
        layout.naturalWidth = natural.width
        layout.contentWidth = !layout.text ? 0 : width === Infinity ? painted.width : Math.max(width, painted.width)
        layout.naturalHeight = layout.implicitHeight = Math.ceil(painted.height)
        layout.lineCount = 1
    }

    $paintDocument(layout){
        let rich = layout.document
        let inner = this.$text
        inner.style.position = 'relative'
        inner.style.whiteSpace = 'normal'
        inner.style.width = layout.contentWidth + 'px'
        inner.style.height = layout.naturalHeight + 'px'
        require('./TextDocument/View').render(inner, {
            doc: rich.doc, layout: rich.layout, layouter: rich.layouter,
            color: this.$v[Text.COLOR], selectionStart: 0, selectionEnd: 0,
            selectionColor: '#000000', selectedTextColor: '#ffffff', width: layout.contentWidth,
            resolveUrl: name => this.$resolveRichUrl(name),
            onImageLoad: (name, image) => this.$richImageLoaded(name, image, layout),
        })
        for(let link of inner.querySelectorAll('[data-href]')){
            link.style.pointerEvents = 'auto'
            link.style.cursor = 'pointer'
        }
    }

    $resolveRichUrl(name){
        let base = this.$v[Text.BASEURL]
        try { if(base) name = new URL(name, String(base)).href } catch(error) {}
        return require('../Core/Resources').resolveUrl(name)
    }

    $richImageLoaded(name, image, layout){
        if(this.$f & engine.DESTROYED || this.$layout !== layout) return
        if(!this.$richImageSizes) this.$richImageSizes = new Map()
        let previous = this.$richImageSizes.get(name)
        if(previous && previous.width === image.naturalWidth && previous.height === image.naturalHeight) return
        if(!image.naturalWidth || !image.naturalHeight) return
        if(this.$richImageSizes.size > 256) this.$richImageSizes.clear()
        this.$richImageSizes.set(name, { width: image.naturalWidth, height: image.naturalHeight })
        this.$updateImplicitSize()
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
        if(dirty & (TEXT | bits.GEOMETRY) || dirty & STYLE && this.$layout && this.$layout.rich){
            let layout = this.$layout || this.$relayout()
            let v = this.$v
            if(dirty & TEXT || layout.rich){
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
                if(layout.document){
                    this.$paintDocument(layout)
                } else if(layout.styled){
                    inner.style.position = 'relative'
                    inner.style.whiteSpace = 'normal'
                    inner.style.width = (this.$explicit & 1 ? Math.max(0, this.$v[Item.WIDTH] - layout.left - layout.right) : layout.contentWidth) + 'px'
                    inner.style.height = layout.naturalHeight + 'px'
                    inner.style.overflow = layout.styledElide ? 'hidden' : ''
                    require('./StyledTextView').render(inner, layout.styled, this.$font(), v[Text.COLOR], v[Text.LINKCOLOR], {
                        resolveUrl: name => this.$resolveRichUrl(name),
                        onImageLoad: (name, image) => this.$richImageLoaded(name, image, layout),
                        ellipsis: layout.styledElide,
                    })
                } else {
                    inner.style.position = ''
                    inner.style.width = ''
                    inner.style.height = ''
                    inner.style.overflow = ''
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
        let link = el && el.closest ? el.closest('a,[data-href]') : null
        return link && this.$dom.contains(link) ? link.getAttribute('href') || link.dataset.href || '' : ''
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
                t.$updateImplicitSize()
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
        linkColor: { kind: 'color', initial: '#0000ff', effect: relayoutText },
        style: 'int',
        styleColor: 'color',
        baseUrl: { kind: 'string', effect: (t) => { t.$richImageSizes = null; relayoutText(t) } },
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
        this.$updateImplicitSize()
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
