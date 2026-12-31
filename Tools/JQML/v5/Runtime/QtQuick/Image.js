const engine = require('../Core/engine')
const activity = require('../Core/activity')
const { GroupObject } = require('../Core/QtObject')
const { defineType, makeReadonly } = require('../Core/type')
const { Item, bits } = require('./Item')

const STYLE = bits.STYLE

const Stretch = 0, PreserveAspectFit = 1, PreserveAspectCrop = 2, Tile = 3, TileVertically = 4, TileHorizontally = 5, Pad = 6
const Null = 0, Ready = 1, Loading = 2, Error = 3

// Qt loads local files (and qrc) synchronously unless `asynchronous`, remote ones asynchronously; the page loads every
// image asynchronously. As Qt's QQuickPixmapCache an image the page has loaded is Ready at once; a new local source keeps
// the image it replaces (status, size, picture) until it is loaded, so no Loading state shows in between; a remote
// source goes through Loading as in Qt.
// As QQuickPixmapStore a url is loaded once: the Images of a url share its load, also while it is in progress, and
// draw what it loaded. An image of the page's own server is read once into a blob and drawn from it, so the browser
// does not ask the server again for every new element that shows it (icons come with Cache-Control: no-cache);
// another server's image is drawn from its url. An Image with cache: false loads its source on its own (QQuickPixmap::Cache)
const pixmaps = new Map()       // url -> { size: { width, height } | null, paint: url to draw, waiters: Set<Image> | null }
const isRemote = (source) => /^(https?|ftp):/i.test(String(source))
const nativeImage = () => typeof globalThis !== 'undefined' && globalThis.Image ? globalThis.Image : null

// the url of the page's own server, as a fetch and a blob can read it; null otherwise (another server, data:, no page)
function ownUrl(url){
    let g = globalThis
    if(typeof g.fetch !== 'function' || !g.URL || typeof g.URL.createObjectURL !== 'function' || !g.location || !g.location.origin) return null
    try {
        let absolute = new g.URL(url, g.location.href)
        return absolute.origin === g.location.origin && /^https?:$/.test(absolute.protocol) ? absolute.href : null
    } catch(error) {
        return null
    }
}

function svgSize(text){
    let tag = /<svg\b([^>]*)>/i.exec(text)
    if(!tag) return null
    let attrs = tag[1]
    // Keep browser intrinsic sizing whenever either explicit dimension is present; only viewBox-only SVGs
    // use Qt's viewBox dimensions instead of the browser's default 300x150 intrinsic size.
    if(/(?:^|\s)width\s*=/i.test(attrs) || /(?:^|\s)height\s*=/i.test(attrs)) return null
    let viewBox = /(?:^|\s)viewBox\s*=\s*["']\s*[-+\d.eE]+[\s,]+[-+\d.eE]+[\s,]+([-+\d.eE]+)[\s,]+([-+\d.eE]+)\s*["']/i.exec(attrs)
    if(!viewBox) return null
    let width = Number(viewBox[1]), height = Number(viewBox[2])
    return Number.isFinite(width) && Number.isFinite(height) && width > 0 && height > 0 ? { width, height } : null
}

function svgDataSize(url){
    let data = /^data:image\/svg\+xml([^,]*),(.*)$/is.exec(String(url))
    if(!data) return null
    try {
        let text
        if(/;base64/i.test(data[1])){
            let binary = globalThis.atob(decodeURIComponent(data[2]))
            let bytes = new Uint8Array(binary.length)
            for(let i = 0; i < binary.length; i++) bytes[i] = binary.charCodeAt(i)
            text = new TextDecoder().decode(bytes)
        } else text = decodeURIComponent(data[2])
        return svgSize(text)
    } catch(error) {
        return null
    }
}

// The images of the page's own server stand for files Qt has at hand (qrc), so a load that got no answer is made again: after
// a pause that doubles up to RETRY_LIMIT, and at once when the browser is online again. An answer such as 404 is final, one of a
// proxy that does not reach the server is not
const RETRY_FIRST = 2000, RETRY_LIMIT = 60000
const UNREACHED = [502, 503, 504]
const unanswered = new Set()        // the Images whose load got no answer
let retryDelay = RETRY_FIRST
let retryTimer = null

function retryLoads(){
    clearTimeout(retryTimer)
    retryTimer = null
    let images = [...unanswered]
    unanswered.clear()
    engine.batch(() => {
        for(let image of images) if(!(image.$f & engine.DESTROYED) && image.$v[Image.STATUS] === Error) image.$load()
    })
}

function retryLater(image){
    if(!unanswered.size && typeof globalThis.addEventListener === 'function') globalThis.addEventListener('online', retryLoads, { once: true })
    unanswered.add(image)
    if(retryTimer !== null) return
    retryTimer = setTimeout(retryLoads, retryDelay)
    if(typeof retryTimer.unref === 'function') retryTimer.unref()
    retryDelay = Math.min(retryDelay * 2, RETRY_LIMIT)
}

// loads url into an image element and reads its size; the blob of an own url is read first and the element shows it.
// loaded(size, paint, isUnanswered): without a size the load has failed, isUnanswered when the server did not answer
function readImage(url, loaded){
    let token = {}
    activity.loading.add(token)
    let done = (size, paint, isUnanswered = false) => {
        activity.loading.delete(token)
        loaded(size, paint, isUnanswered)
    }
    let Native = nativeImage()
    let decode = (src, paint, intrinsic = null) => {
        let loader = new Native()
        loader.onload = () => done(intrinsic || { width: loader.naturalWidth, height: loader.naturalHeight }, paint)
        loader.onerror = () => {
            if(paint !== url) globalThis.URL.revokeObjectURL(paint)
            done(null, url)
        }
        loader.src = src
    }
    let own = ownUrl(url)
    if(!own) return decode(url, url, svgDataSize(url))
    let isRefused = false
    globalThis.fetch(own).then((response) => {
        isRefused = !response.ok && !UNREACHED.includes(response.status)
        if(!response.ok) throw new TypeError(String(response.status))
        return response.blob()
    }).then((blob) => {
        retryDelay = RETRY_FIRST
        let paint = globalThis.URL.createObjectURL(blob)
        if(typeof blob.text === 'function' && (/\.svgz?($|[?#])/i.test(url) || /image\/svg\+xml/i.test(blob.type))){
            blob.text().then(text => decode(paint, paint, svgSize(text)), () => decode(paint, paint))
        } else decode(paint, paint)
    }, () => done(null, url, !isRefused))
}

function loadPixmap(url, image){
    let entry = pixmaps.get(url)
    if(entry){
        if(entry.waiters) entry.waiters.add(image)
        return entry
    }
    entry = { size: null, paint: url, waiters: new Set([image]) }
    pixmaps.set(url, entry)
    readImage(url, (size, paint, isUnanswered) => engine.batch(() => {
        let waiters = entry.waiters
        entry.waiters = null
        entry.size = size
        entry.paint = paint
        entry.isUnanswered = isUnanswered
        if(!size) pixmaps.delete(url)       // a failed load is tried again by the next Image of the url
        for(let waiting of waiters) waiting.$loaded(url, entry)
    }))
    return entry
}
// sourceSize: a QSize value type of width and height; -1 is a part not set.
// QQuickImageBase::sourceSize reads a part not set as the size of the loaded picture (0 without one). Writing one part is
// a write of the whole QSize read first: the other part not set takes its value read back (sourceSize.width: 10 before
// the picture loads leaves the height 0). A change emits sourceSizeChanged of the image
class SourceSize extends GroupObject {
    $write(id, value){
        let other = id === SourceSize.WIDTH ? SourceSize.HEIGHT : SourceSize.WIDTH
        if(this.$v[other] === -1) this.$v[other] = this.$readBack(other)
        super.$write(id, value)
    }

    $readBack(id){
        let value = this.$v[id]
        if(value !== -1) return value
        let natural = this.$owner.$natural
        return natural ? (id === SourceSize.WIDTH ? natural.width : natural.height) : 0
    }
}
// QQuickImageBase::setSourceSize: sourceSizeChanged, then a load of a complete image (that emits it again when the size
// differs from the one of the last load)
const sourceSizeChanged = (size) => {
    let image = size.$owner
    image.$updateSize()
    engine.emit(image, Image.SIGNAL_sourceSizeChanged)
    if(image.$f & engine.COMPLETED) image.$load()
}
const readBack = (name) => function(){
    let id = SourceSize[name.toUpperCase()]
    engine.track(this, SourceSize.$type.props[id].signal)
    return this.$readBack(id)
}
defineType(SourceSize, {
    props: {
        width: { kind: 'real', initial: -1, effect: sourceSizeChanged, get: readBack('width') },
        height: { kind: 'real', initial: -1, effect: sourceSizeChanged, get: readBack('height') },
    },
})

// QQuickImageProviderWithOptions::loadSize: the size a picture of originalSize is loaded at for the requested size (0 is a
// part not requested). A raster picture is only made smaller, a vector one (svg) takes the size; with PreserveAspectFit
// or PreserveAspectCrop the picture covers the box. Nothing requested: null (the natural size)
function loadSize(original, requested, scalable, cropOrFit){
    let rw = requested.width, rh = requested.height
    if((rw <= 0 && rh <= 0) || original.width <= 0 || original.height <= 0) return null
    if(!cropOrFit && scalable && rw > 0 && rh > 0) return { width: rw, height: rh }
    let ratio = 0
    if(rw > 0 && (cropOrFit || scalable || rw < original.width)) ratio = rw / original.width
    if(rh > 0 && (cropOrFit || scalable || rh < original.height)){
        let hr = rh / original.height
        if(ratio === 0) ratio = hr
        else if(!cropOrFit && hr < ratio) ratio = hr
        else if(cropOrFit && hr > ratio) ratio = hr
    }
    return ratio > 0 ? { width: Math.round(original.width * ratio), height: Math.round(original.height * ratio) } : null
}

const isScalable = (url) => /\.svgz?$/i.test(String(url || '').replace(/[?#].*$/, ''))

class Image extends Item {
    constructor(parent = null){
        super(parent)
        this.$pixmap = null       // the pixmap entry this Image waits for (not $pending: the engine counts pending bindings there)
        this.$natural = null      // { width, height } of the loaded image
        this.$reportedUrl = ''    // the url whose failed load was told already
        this.$paintUrl = ''       // what the element draws: the blob of an own url, or the url
        this.$oldSourceSize = null    // sourceSize at the end of the last load (QQuickImageBasePrivate::oldSourceSize)
        engine.scheduleComponentComplete(this)
    }

    // QQuickImageBase::sourceSize: a part not set is the size of the loaded picture (0 without one)
    $sourceSize(){
        let group = this.$v[Image.SOURCESIZE]
        if(group) return [group.$readBack(SourceSize.WIDTH), group.$readBack(SourceSize.HEIGHT)]
        let natural = this.$natural
        return natural ? [natural.width, natural.height] : [0, 0]
    }

    // the end of a load (QQuickImageBase::requestFinished, loadEmptyUrl): sourceSizeChanged when the size differs from
    // the one at the end of the last load
    $loadFinished(){
        let size = this.$sourceSize()
        let old = this.$oldSourceSize
        if(old && old[0] === size[0] && old[1] === size[1]) return
        this.$oldSourceSize = size
        let group = this.$v[Image.SOURCESIZE]
        if(group){
            engine.emit(group, SourceSize.SIGNAL_widthChanged)
            engine.emit(group, SourceSize.SIGNAL_heightChanged)
        }
        engine.emit(this, Image.SIGNAL_sourceSizeChanged)
    }

    $stopWaiting(){
        let pending = this.$pixmap
        this.$pixmap = null
        if(pending && pending.waiters) pending.waiters.delete(this)
    }

    $resetDecoder(){
        clearTimeout(this.$timer)
        this.$generation = (this.$generation || 0) + 1
        if(this.$decoder) this.$decoder.close()
        this.$decoder = null
        this.$write(Image.FRAMECOUNT, 0)
    }

    $load(){
        if(this.$generation || this.$decoder || this.$v[Image.FRAMECOUNT]) this.$resetDecoder()
        let source = this.$v[Image.SOURCE]
        this.$stopWaiting()
        if(!source){
            this.$natural = null
            this.$url = this.$paintUrl = ''
            this.$write(Image.PROGRESS, 0)
            this.$write(Image.STATUS, Null)
            this.$updateSize()
            if(this.$f & engine.COMPLETED) this.$loadFinished()
            return
        }
        if(!nativeImage()) return
        let url = require('../Core/Resources').resolveUrl(source)
        let cached = this.$v[Image.CACHE] ? pixmaps.get(url) : null
        if(cached && cached.size){
            this.$ready(url, cached.size, cached.paint)
            return
        }
        let keep = !isRemote(source) && this.$v[Image.STATUS] === Ready && !this.$v[Image.ASYNCHRONOUS]
        if(!keep){
            this.$url = url
            if(!this.$v[Image.RETAINWHILELOADING]){
                this.$natural = null
                this.$paintUrl = ''
                this.$updateSize()
            }
            this.$write(Image.PROGRESS, 0)
            this.$write(Image.STATUS, Loading)
        }
        if(this.$v[Image.CACHE]){
            this.$pixmap = loadPixmap(url, this)
            return
        }
        let entry = { size: null, paint: url, waiters: new Set([this]) }
        this.$pixmap = entry
        readImage(url, (size, paint, isUnanswered) => engine.batch(() => {
            entry.waiters = null
            entry.size = size
            entry.paint = paint
            entry.isUnanswered = isUnanswered
            this.$loaded(url, entry)
        }))
    }

    // the load of url this Image waits for has ended
    $loaded(url, entry){
        if(this.$pixmap !== entry) return
        this.$pixmap = null
        if(entry.size){
            this.$reportedUrl = ''
            this.$ready(url, entry.size, entry.paint)
            return
        }
        // told once, not after every further attempt
        if(this.$reportedUrl !== url) engine.reportError('Cannot open: ' + this.$v[Image.SOURCE], 'Image')
        this.$reportedUrl = url
        this.$natural = null
        this.$url = url
        this.$paintUrl = ''
        this.$updateSize()
        this.$write(Image.STATUS, Error)
        this.$loadFinished()
        if(entry.isUnanswered) retryLater(this)
    }

    $ready(url, size, paint){
        const generation = this.$generation = (this.$generation || 0) + 1
        this.$natural = { width: size.width, height: size.height }
        this.$url = url
        this.$paintUrl = paint
        this.$updateSize()
        this.$write(Image.PROGRESS, 1)
        this.$write(Image.FRAMECOUNT, 1)
        this.$write(Image.STATUS, Ready)
        this.$loadFinished()
        if(generation !== this.$generation || typeof ImageDecoder === 'undefined') return
        if(this instanceof AnimatedImage || this.$v[Image.CURRENTFRAME] || this.$v[Image.COLORSPACE] ||
           /\.(gif|webp|apng)(?:$|[?#])|^data:image\/(gif|webp|apng)/i.test(url)){
            this.$decode(paint, generation).catch(error => {
                if(generation === this.$generation) console.warn('Image: ' + error.message)
            })
        }
    }

    async $decode(paint, generation){
        const data = await (await fetch(paint)).blob()
        if(!await ImageDecoder.isTypeSupported(data.type)) return
        const bytes = await data.arrayBuffer()
        if(generation !== this.$generation) return
        const decoder = this.$decoder = new ImageDecoder({ type: data.type, data: bytes, preferAnimation: true })
        await decoder.tracks.ready
        if(generation !== this.$generation) return
        engine.batch(() => {
            this.$write(Image.FRAMECOUNT, decoder.tracks.selectedTrack.frameCount)
            this.$showFrame()
        })
    }

    $showFrame(){
        clearTimeout(this.$timer)
        const decoder = this.$decoder
        if(!decoder || !this.frameCount) return
        const index = Math.max(0, Math.min(this.currentFrame, this.frameCount - 1))
        const request = this.$request = {}
        decoder.decode({ frameIndex: index }).then(({ image }) => {
            try {
                if(decoder !== this.$decoder || this.$request !== request) return
                const canvas = document.createElement('canvas')
                canvas.width = image.displayWidth
                canvas.height = image.displayHeight
                canvas.getContext('2d', { colorSpace: this.colorSpace === 'display-p3' ? 'display-p3' : 'srgb' }).drawImage(image, 0, 0)
                this.$paintUrl = canvas.toDataURL()
                engine.markDirty(this, bits.STYLE)
                if(this instanceof AnimatedImage && this.playing && !this.paused && this.speed > 0 && this.frameCount > 1){
                    this.$timer = setTimeout(() => engine.batch(() => {
                        this.currentFrame = (index + 1) % this.frameCount
                    }), (image.duration || 100000) / (1000 * this.speed))
                }
            } finally { image.close() }
        }).catch(error => {
            if(decoder === this.$decoder) console.warn('AnimatedImage: ' + error.message)
        })
    }

    // implicit size: the loaded size scaled to sourceSize (one dimension keeps the aspect ratio)
    $updateSize(){
        let natural = this.$natural
        let width = 0, height = 0
        if(natural){
            const rect = this.$v[Image.SOURCECLIPRECT]
            if(rect && rect.width > 0 && rect.height > 0) natural = rect
            width = natural.width
            height = natural.height
            // the values themselves: a binding being evaluated when the size updates does not depend on them
            let group = this.$v[Image.SOURCESIZE]
            if(group){
                let mode = this.$v[Image.FILLMODE]
                let size = loadSize(natural, { width: group.$v[SourceSize.WIDTH], height: group.$v[SourceSize.HEIGHT] },
                    isScalable(this.$url), mode === PreserveAspectFit || mode === PreserveAspectCrop)
                if(size){
                    width = size.width
                    height = size.height
                }
            }
        }
        this.$write(Item.IMPLICITWIDTH, width)
        this.$write(Item.IMPLICITHEIGHT, height)
        this.$updatePainted()
        engine.markDirty(this, STYLE)
    }

    $updatePainted(){
        let w = this.$v[Item.WIDTH], h = this.$v[Item.HEIGHT]
        let iw = this.$v[Item.IMPLICITWIDTH], ih = this.$v[Item.IMPLICITHEIGHT]
        let mode = this.$v[Image.FILLMODE]
        let pw = w, ph = h
        if(iw > 0 && ih > 0){
            if(mode === PreserveAspectFit){
                let scale = Math.min(w / iw, h / ih)
                pw = iw * scale
                ph = ih * scale
            } else if(mode === Pad){
                pw = iw
                ph = ih
            }
        }
        this.$write(Image.PAINTEDWIDTH, pw)
        this.$write(Image.PAINTEDHEIGHT, ph)
    }

    $paint(dirty){
        super.$paint(dirty)
        if(!(dirty & (STYLE | bits.GEOMETRY)) || !this.$dom) return
        let s = this.$dom.style
        let url = this.$paintUrl || ''
        s.backgroundImage = url ? 'url(' + JSON.stringify(String(url)) + ')' : ''
        s.imageOrientation = this.$v[Image.AUTOTRANSFORM] ? 'from-image' : ''
        const rect = this.$v[Image.SOURCECLIPRECT]
        if(this.$natural && rect && rect.width > 0 && rect.height > 0){
            let clip = this.$clip
            if(!clip){
                clip = this.$clip = document.createElement('div')
                clip.style.cssText = 'position:absolute;overflow:hidden;pointer-events:none'
                this.$dom.prepend(clip)
            }
            const width = this.paintedWidth, height = this.paintedHeight
            const sx = width / rect.width, sy = height / rect.height
            Object.assign(clip.style, {
                width: width + 'px', height: height + 'px',
                left: (this.width - width) / 2 + 'px', top: (this.height - height) / 2 + 'px',
                backgroundImage: s.backgroundImage, backgroundRepeat: 'no-repeat',
                backgroundPosition: -rect.x * sx + 'px ' + -rect.y * sy + 'px',
                backgroundSize: this.$natural.width * sx + 'px ' + this.$natural.height * sy + 'px',
            })
            s.backgroundImage = 'none'
            return
        }
        if(this.$clip){ this.$clip.remove(); this.$clip = null }
        let mode = this.$v[Image.FILLMODE]
        let size = { [Stretch]: '100% 100%', [PreserveAspectFit]: 'contain', [PreserveAspectCrop]: 'cover', [Pad]: 'auto' }[mode] || 'auto'
        s.backgroundSize = size
        s.backgroundRepeat = mode === Tile ? 'repeat' : mode === TileVertically ? 'repeat-y' : mode === TileHorizontally ? 'repeat-x' : 'no-repeat'
        let h = this.$v[Image.HORIZONTALALIGNMENT], v = this.$v[Image.VERTICALALIGNMENT]
        s.backgroundPosition = (h === 1 ? 'left' : h === 2 ? 'right' : 'center') + ' ' + (v === 32 ? 'top' : v === 64 ? 'bottom' : 'center')
    }

    $disposeNative(){
        if(this.$generation) this.$resetDecoder()
        this.$stopWaiting()
        super.$disposeNative()
    }
}

const reload = (image) => image.$load()
const repaint = (image) => {
    image.$updatePainted()
    engine.markDirty(image, STYLE)
}

defineType(Image, {
    props: {
        source: { kind: 'string', effect: reload },
        // the fill mode decides the size a picture is loaded at too (preserveAspectRatioCrop / Fit)
        fillMode: { kind: 'int', effect: (image) => image.$updateSize() },
        sourceSize: { group: SourceSize },
        paintedWidth: { kind: 'real', readonly: true },
        paintedHeight: { kind: 'real', readonly: true },
        status: { kind: 'int', readonly: true },
        progress: { kind: 'real', readonly: true },
        asynchronous: 'bool',
        retainWhileLoading: 'bool',
        frameCount: { kind: 'int', readonly: true },
        currentFrame: { kind: 'int', effect: image => image.$showFrame() },
        colorSpace: { kind: 'var', effect: reload },
        sourceClipRect: { kind: 'rect', effect: image => image.$updateSize() },
        autoTransform: { kind: 'bool', effect: repaint },
        cache: { kind: 'bool', initial: true },
        smooth: { kind: 'bool', initial: true },
        mipmap: 'bool',
        mirror: { kind: 'bool', effect: repaint },
        mirrorVertically: 'bool',
        horizontalAlignment: { kind: 'int', initial: 4, effect: repaint },
        verticalAlignment: { kind: 'int', initial: 128, effect: repaint },
    },
})
Object.assign(Image, { AlignLeft: 0x1, AlignRight: 0x2, AlignHCenter: 0x4, AlignJustify: 0x8, AlignTop: 0x20, AlignBottom: 0x40, AlignVCenter: 0x80 })
Object.assign(Image, { Stretch, PreserveAspectFit, PreserveAspectCrop, Tile, TileVertically, TileHorizontally, Pad, Null, Ready, Loading, Error })

// painted size follows the item size
{
    let base = Image.prototype.$write
    Image.prototype.$write = function(id, value){
        base.call(this, id, value)
        if((id === Item.WIDTH || id === Item.HEIGHT) && this.$natural !== undefined) this.$updatePainted()
    }
}

// read-only in Qt, writable in the base class
makeReadonly(Image, 'implicitWidth')
makeReadonly(Image, 'implicitHeight')

class AnimatedImage extends Image {}
const refresh = image => image.$showFrame()
defineType(AnimatedImage, {
    props: {
        playing: { kind: 'bool', initial: true, effect: refresh },
        paused: { kind: 'bool', effect: refresh },
        speed: { kind: 'real', initial: 1, effect: refresh },
    },
})
module.exports = { SourceSize, Image, AnimatedImage }
