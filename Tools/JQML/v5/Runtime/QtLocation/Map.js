const engine = require('../Core/engine')
const { defineType } = require('../Core/type')
const { GroupObject, QtObject } = require('../Core/QtObject')
const { Item, bits } = require('../QtQuick/Item')
const { Repeater } = require('../QtQuick/Repeater')
const { Coordinate, asCoordinate } = require('../QtPositioning/Coordinate')
const { toCss } = require('../Core/color')

const TILE_SIZE = 256
const MAX_TILE_ZOOM = 19
const MAX_ZOOM = 30
const MAX_LATITUDE = 85.05112878
const EARTH_CIRCUMFERENCE = 40075016.68557849
const MAX_CACHED_TILES = 256
const rad = value => value * Math.PI / 180
const degrees = value => value * 180 / Math.PI
const clamp = (value, min, max) => Math.max(min, Math.min(max, value))
const worldSize = zoom => TILE_SIZE * Math.pow(2, zoom)
const worldX = (longitude, size) => (longitude + 180) * size / 360
const worldY = (latitude, size) => {
    let sine = Math.sin(rad(clamp(latitude, -MAX_LATITUDE, MAX_LATITUDE)))
    return (0.5 - Math.log((1 + sine) / (1 - sine)) / (4 * Math.PI)) * size
}
const longitudeAt = (x, size) => x * 360 / size - 180
const latitudeAt = (y, size) => degrees(Math.atan(Math.sinh(Math.PI * (1 - 2 * clamp(y, 0, size) / size))))
const wrapLongitude = value => ((value + 180) % 360 + 360) % 360 - 180

function sameCoordinate(left, right){
    if(!left || !right) return false
    return ['latitude', 'longitude', 'altitude'].every(key => Object.is(left[key], right[key]))
}

function liveCoordinate(coordinate, changed, accepts = null){
    return new Proxy(coordinate, {
        set(target, key, value){
            const next = ['latitude', 'longitude', 'altitude'].includes(key) ? Number(value) : value
            if(Object.is(target[key], next)) return true
            if(accepts && !accepts(target, key, next)) return true
            target[key] = next
            changed()
            return true
        },
    })
}

class Plugin extends QtObject {
    constructor(){
        super(null)
        this.$defaultProperty = 'parameters'
    }
}
Plugin.$defaultProperty = 'parameters'
defineType(Plugin, { props: { name: 'string', parameters: { kind: 'list' } } })

class PluginParameter extends QtObject {}
defineType(PluginParameter, { props: { name: 'string', value: 'var' } })

class Map extends Item {
    constructor(parent = null){
        super(parent)
        this.$center = new Coordinate(51.5073, -0.1277)
        this.$liveCenter = null
        this.$zoom = 8
        this.$bearing = 0
        this.$minimumZoom = 0
        this.$viewportMinimumZoom = 0
        this.$maximumZoom = MAX_ZOOM
        this.$plugin = null
        this.$ready = false
        if(this.$dom){
            this.$dom.style.overflow = 'hidden'
            this.$canvas = document.createElement('canvas')
            this.$canvas.style.cssText = 'position:absolute;left:0;top:0;pointer-events:none'
            this.$dom.insertBefore(this.$canvas, this.$dom.firstChild)
        }
        engine.scheduleComponentComplete(this)
    }

    $componentComplete(){
        super.$componentComplete()
        const previous = this.$effectiveMinimumZoom()
        this.$updateViewportMinimumZoom()
        if(this.$zoom < this.$effectiveMinimumZoom()) this.zoomLevel = this.$effectiveMinimumZoom()
        if(previous !== this.$effectiveMinimumZoom()) engine.emit(this, Map.SIGNAL_minimumZoomLevelChanged)
    }

    $paint(dirty){
        super.$paint(dirty)
        this.$positionItems()
        if(!this.$canvas) return

        const width = this.$v[Item.WIDTH]
        const height = this.$v[Item.HEIGHT]
        const ratio = (typeof window !== 'undefined' && window.devicePixelRatio) || 1
        const canvas = this.$canvas
        const pixelWidth = Math.max(0, Math.round(width * ratio))
        const pixelHeight = Math.max(0, Math.round(height * ratio))
        if(canvas.width !== pixelWidth) canvas.width = pixelWidth
        if(canvas.height !== pixelHeight) canvas.height = pixelHeight
        if(canvas.style.width !== width + 'px') canvas.style.width = width + 'px'
        if(canvas.style.height !== height + 'px') canvas.style.height = height + 'px'

        const context = canvas.getContext('2d')
        context.setTransform(ratio, 0, 0, ratio, 0, 0)
        context.globalAlpha = 1
        context.fillStyle = '#e5e3df'
        context.fillRect(0, 0, width, height)
        if(!this.$center.isValid || width <= 0 || height <= 0) return

        this.$paintAttribution()
        this.$paintTiles(context, width, height)
        this.$paintMapItems(context, width, height)
    }

    $paintTiles(context, width, height){
        if(!this.$plugin || this.$plugin.name !== 'osm') return
        const zoom = Math.floor(clamp(this.$zoom, 0, MAX_TILE_ZOOM))
        const count = Math.pow(2, zoom)
        const tileWorld = worldSize(zoom)
        const mapWorld = worldSize(this.$zoom)
        const scale = mapWorld / tileWorld
        const tileSize = TILE_SIZE * scale
        const centerX = worldX(this.$center.longitude, tileWorld)
        const centerY = worldY(this.$center.latitude, tileWorld)
        const left = width / 2 - centerX * scale
        const top = height / 2 - centerY * scale
        const template = this.$tileTemplate()
        const angle = rad(this.$bearing)
        const halfWidth = (Math.abs(Math.cos(angle)) * width + Math.abs(Math.sin(angle)) * height) / 2
        const halfHeight = (Math.abs(Math.sin(angle)) * width + Math.abs(Math.cos(angle)) * height) / 2
        const minX = Math.floor((width / 2 - halfWidth - left) / tileSize)
        const maxX = Math.ceil((width / 2 + halfWidth - left) / tileSize)
        const minY = Math.max(0, Math.floor((height / 2 - halfHeight - top) / tileSize))
        const maxY = Math.min(count, Math.ceil((height / 2 + halfHeight - top) / tileSize))

        context.save()
        context.translate(width / 2, height / 2)
        context.rotate(-rad(this.$bearing))
        context.translate(-width / 2, -height / 2)
        for(let tileX = minX; tileX < maxX; tileX++){
            for(let tileY = minY; tileY < maxY; tileY++){
                const wrappedX = ((tileX % count) + count) % count
                const image = this.$tile(zoom, wrappedX, tileY, template)
                if(image && image.complete && image.naturalWidth)
                    context.drawImage(image, left + tileX * tileSize, top + tileY * tileSize, tileSize, tileSize)
            }
        }
        context.restore()
    }

    $paintAttribution(){
        let text = ''
        if(this.$v[Map.COPYRIGHTSVISIBLE] && this.$plugin && this.$plugin.name === 'osm'){
            if(this.$tileTemplate() === 'https://tile.openstreetmap.org/{z}/{x}/{y}.png') text = '© OpenStreetMap contributors'
            for(const parameter of this.$plugin.parameters || [])
                if(parameter.name === 'osm.mapping.copyright') text = String(parameter.value || '')
        }
        if(!this.$attribution && text){
            this.$attribution = document.createElement('a')
            this.$attribution.className = 'jq2-map-attribution'
            this.$attribution.href = 'https://www.openstreetmap.org/copyright'
            this.$attribution.target = '_blank'
            this.$attribution.rel = 'noopener noreferrer'
            this.$attribution.style.cssText = 'position:absolute;bottom:0;right:0;padding:2px 4px;background:rgba(255,255,255,.8);color:#1565c0;font:11px sans-serif;pointer-events:auto;'
            this.$dom.appendChild(this.$attribution)
        }
        if(this.$attribution){
            if(this.$attribution.textContent !== text) this.$attribution.textContent = text
            this.$attribution.style.display = text ? '' : 'none'
        }
    }

    $tileTemplate(){
        let host = ''
        if(this.$plugin){
            const parameters = [...(this.$plugin.parameters || []), ...(this.$plugin.$children || [])]
            for(const parameter of parameters){
                if(!(parameter instanceof PluginParameter)) continue
                if(parameter.name === 'osm.mapping.custom.host' || parameter.name === 'osm.mapping.host') host = String(parameter.value || '')
            }
        }
        if(!host) return 'https://tile.openstreetmap.org/{z}/{x}/{y}.png'
        host = host.replace(/%z/g, '{z}').replace(/%x/g, '{x}').replace(/%y/g, '{y}')
        return /\{z\}/.test(host) ? host : `${host.replace(/\/+$/, '')}/{z}/{x}/{y}.png`
    }

    $tile(zoom, x, y, template = this.$tileTemplate()){
        const url = template.replace(/\{z\}/g, zoom).replace(/\{x\}/g, x).replace(/\{y\}/g, y)
        let entry = Map.tiles.get(url)
        if(entry){
            Map.tiles.delete(url)
            Map.tiles.set(url, entry)
        } else {
            if(typeof globalThis.Image !== 'function') return null
            const image = new globalThis.Image()
            entry = { image, users: new Set() }
            image.crossOrigin = 'anonymous'
            image.onload = () => {
                for(const map of entry.users) if(!(map.$f & engine.DESTROYED)) engine.markDirty(map, 32)
            }
            image.onerror = () => {}
            image.src = url
            Map.tiles.set(url, entry)
            while(Map.tiles.size > MAX_CACHED_TILES) Map.tiles.delete(Map.tiles.keys().next().value)
        }
        entry.users.add(this)
        return entry.image
    }

    $turn(dx, dy){
        const angle = rad(this.$bearing)
        const cosine = Math.cos(angle)
        const sine = Math.sin(angle)
        return { x: dx * cosine + dy * sine, y: dy * cosine - dx * sine }
    }

    $unturn(dx, dy){
        const angle = rad(this.$bearing)
        const cosine = Math.cos(angle)
        const sine = Math.sin(angle)
        return { x: dx * cosine - dy * sine, y: dx * sine + dy * cosine }
    }

    $project(coordinate, width = this.$v[Item.WIDTH], height = this.$v[Item.HEIGHT]){
        const size = worldSize(this.$zoom)
        let dx = worldX(coordinate.longitude, size) - worldX(this.$center.longitude, size)
        dx -= Math.round(dx / size) * size
        const dy = worldY(coordinate.latitude, size) - worldY(this.$center.latitude, size)
        const offset = this.$turn(dx, dy)
        return { x: width / 2 + offset.x, y: height / 2 + offset.y }
    }

    $paintMapItems(context, width, height){
        for(const item of this.mapItems){
            if(!item.$v[Item.VISIBLE]) continue
            context.save()
            context.globalAlpha = item.$v[Item.OPACITY]
            context.beginPath()
            if(item instanceof MapCircle && item.center.isValid && item.radius > 0){
                const point = this.$project(item.center, width, height)
                const radius = item.radius * worldSize(this.$zoom) / (EARTH_CIRCUMFERENCE * Math.max(0.01, Math.cos(rad(item.center.latitude))))
                context.arc(point.x, point.y, Math.max(1, radius), 0, Math.PI * 2)
                this.$fillAndStroke(context, item)
            } else if(item instanceof MapRectangle && item.topLeft.isValid && item.bottomRight.isValid){
                const points = [
                    this.$project(item.topLeft, width, height),
                    this.$project({ latitude: item.topLeft.latitude, longitude: item.bottomRight.longitude }, width, height),
                    this.$project(item.bottomRight, width, height),
                    this.$project({ latitude: item.bottomRight.latitude, longitude: item.topLeft.longitude }, width, height),
                ]
                context.moveTo(points[0].x, points[0].y)
                for(let index = 1; index < points.length; index++) context.lineTo(points[index].x, points[index].y)
                context.closePath()
                this.$fillAndStroke(context, item)
            } else if(item instanceof MapPolyline || item instanceof MapPolygon){
                if(item instanceof MapPolyline && (!item.line.$valid || item.line.width <= 0)){
                    context.restore()
                    continue
                }
                // Read the owned coordinates directly. The public path view copies each point.
                const size = worldSize(this.$zoom)
                const cx = worldX(this.$center.longitude, size), cy = worldY(this.$center.latitude, size)
                const angle = rad(this.$bearing), cos = Math.cos(angle), sin = Math.sin(angle)
                let started = false
                for(const point of item.$path){
                    if(!point || !point.isValid) continue
                    let dx = worldX(point.longitude, size) - cx
                    dx -= Math.round(dx / size) * size
                    const dy = worldY(point.latitude, size) - cy
                    const x = width / 2 + dx * cos + dy * sin
                    const y = height / 2 + dy * cos - dx * sin
                    if(started) context.lineTo(x, y)
                    else { context.moveTo(x, y); started = true }
                }
                if(started){
                    if(item instanceof MapPolygon){
                        context.closePath()
                        this.$fillAndStroke(context, item)
                    } else {
                        context.lineWidth = item.line.width
                        context.strokeStyle = toCss(item.line.color)
                        context.stroke()
                    }
                }
            }
            context.restore()
        }
    }

    $fillAndStroke(context, item){
        context.fillStyle = toCss(item.color)
        context.fill()
        if(item.border.$valid && item.border.width > 0){
            context.lineWidth = item.border.width
            context.strokeStyle = toCss(item.border.color)
            context.stroke()
        }
    }

    $positionItems(){
        const width = this.$v[Item.WIDTH]
        const height = this.$v[Item.HEIGHT]
        for(const child of this.$children || []){
            if(!(child instanceof MapQuickItem)) continue
            const coordinate = child.coordinate
            if(!coordinate.isValid){
                if(!child.$culled){
                    child.$culled = true
                    engine.markDirty(child, bits.VISIBILITY)
                }
                continue
            }
            if(child.$culled){
                child.$culled = false
                engine.markDirty(child, bits.VISIBILITY)
            }
            const point = this.$project(coordinate, width, height)
            const anchor = child.anchorPoint
            let scale = 1
            if(child.zoomLevel > 0) scale = Math.pow(2, this.$zoom - child.zoomLevel)
            if(child.zoomLevel > 0 && child.$v[Item.TRANSFORMORIGIN] !== 0) child.$write(Item.TRANSFORMORIGIN, 0)
            child.$write(Item.X, point.x - anchor.x * scale)
            child.$write(Item.Y, point.y - anchor.y * scale)
            child.$write(Item.SCALE, scale)
        }
    }

    fromCoordinate(value, clipToViewPort = true){
        const coordinate = asCoordinate(value)
        if(!coordinate.isValid) return { x: NaN, y: NaN }
        const point = this.$project(coordinate)
        const width = this.$v[Item.WIDTH]
        const height = this.$v[Item.HEIGHT]
        if(clipToViewPort && (point.x < 0 || point.y < 0 || point.x > width || point.y > height)) return { x: NaN, y: NaN }
        return point
    }

    toCoordinate(point, clipToViewPort = true){
        if(!point || typeof point !== 'object') return new Coordinate()
        const x = Number(point.x)
        const y = Number(point.y)
        const width = this.$v[Item.WIDTH]
        const height = this.$v[Item.HEIGHT]
        if(!Number.isFinite(x) || !Number.isFinite(y)) return new Coordinate()
        if(clipToViewPort && (x < 0 || y < 0 || x > width || y > height)) return new Coordinate()
        const size = worldSize(this.$zoom)
        const offset = this.$unturn(x - width / 2, y - height / 2)
        return new Coordinate(latitudeAt(worldY(this.$center.latitude, size) + offset.y, size), wrapLongitude(longitudeAt(worldX(this.$center.longitude, size) + offset.x, size)))
    }

    alignCoordinateToPoint(value, point){
        const coordinate = asCoordinate(value)
        if(!coordinate.isValid || !point || typeof point !== 'object') return
        const width = this.$v[Item.WIDTH]
        const height = this.$v[Item.HEIGHT]
        const offset = this.$unturn(Number(point.x) - width / 2, Number(point.y) - height / 2)
        const size = worldSize(this.$zoom)
        const longitude = worldX(coordinate.longitude, size) - offset.x
        const latitude = worldY(coordinate.latitude, size) - offset.y
        this.center = new Coordinate(latitudeAt(latitude, size), wrapLongitude(longitudeAt(longitude, size)))
    }

    pan(dx, dy){
        const offset = this.$unturn(Number(dx), Number(dy))
        const size = worldSize(this.$zoom)
        this.center = new Coordinate(latitudeAt(worldY(this.$center.latitude, size) + offset.y, size), wrapLongitude(longitudeAt(worldX(this.$center.longitude, size) + offset.x, size)))
    }

    *$collectPoints(visibleOnly){
        for(const item of this.mapItems){
            if(visibleOnly && !item.$v[Item.VISIBLE]) continue
            if(item instanceof MapQuickItem){
                if(item.coordinate.isValid) yield item.coordinate
            } else if(item instanceof MapCircle && item.center.isValid && item.radius > 0){
                for(const azimuth of [0, 90, 180, 270]) yield item.center.atDistanceAndAzimuth(item.radius, azimuth)
            } else if(item instanceof MapRectangle){
                if(item.topLeft.isValid) yield item.topLeft
                if(item.bottomRight.isValid) yield item.bottomRight
            } else if(item instanceof MapPolyline || item instanceof MapPolygon){
                for(const point of item.$path) if(point && point.isValid) yield point
            }
        }
    }

    $fitPoints(points){
        if(this.$v[Item.WIDTH] <= 0 || this.$v[Item.HEIGHT] <= 0) return
        let minLatitude = Infinity, maxLatitude = -Infinity
        let minLongitude = Infinity, maxLongitude = -Infinity
        for(const point of points){
            minLatitude = Math.min(minLatitude, point.latitude)
            maxLatitude = Math.max(maxLatitude, point.latitude)
            minLongitude = Math.min(minLongitude, point.longitude)
            maxLongitude = Math.max(maxLongitude, point.longitude)
        }
        if(minLatitude === Infinity) return
        const top = worldY(maxLatitude, 1)
        const bottom = worldY(minLatitude, 1)
        let zoom = this.$maximumZoomValue()
        if(maxLongitude > minLongitude) zoom = Math.min(zoom, Math.log2(this.$v[Item.WIDTH] / (TILE_SIZE * (maxLongitude - minLongitude) / 360)))
        if(bottom > top) zoom = Math.min(zoom, Math.log2(this.$v[Item.HEIGHT] / (TILE_SIZE * (bottom - top))))
        this.zoomLevel = Math.floor(zoom)
        this.center = new Coordinate(latitudeAt((top + bottom) / 2, 1), (minLongitude + maxLongitude) / 2)
    }

    fitViewportToMapItems(){ this.$fitPoints(this.$collectPoints(false)) }
    fitViewportToVisibleMapItems(){ this.$fitPoints(this.$collectPoints(true)) }
    addMapItem(item){ if(item instanceof MapObject) item.$setParent(this) }
    removeMapItem(item){ if(item instanceof MapObject && item.$parent === this) item.$setParent(null) }
    clearMapItems(){ for(const item of this.mapItems) item.$setParent(null) }
    clearData(){
        for(const [url, entry] of Map.tiles){
            entry.users.delete(this)
            if(entry.users.size === 0){ Map.tiles.delete(url); entry.image.src = '' }
        }
        engine.markDirty(this, 32)
    }

    get mapItems(){ return (this.$children || []).filter(child => child instanceof MapObject) }
    get mapReady(){ return this.$ready }
    $updateViewportMinimumZoom(){
        const size = Math.max(this.$v[Item.WIDTH], this.$v[Item.HEIGHT])
        this.$viewportMinimumZoom = this.$plugin && this.$plugin.name === 'osm' && size > TILE_SIZE ? Math.log2(size / TILE_SIZE) : 0
    }
    $effectiveMinimumZoom(){
        return Math.max(this.$minimumZoom, Math.min(this.$viewportMinimumZoom, this.$maximumZoom))
    }
    $maximumZoomValue(){ return this.$maximumZoom }
    get gesture(){ return undefined }

    $write(id, value){
        const oldMinimumZoom = this.$effectiveMinimumZoom()
        if(id === Map.ZOOMLEVEL){
            if(value < 0) return
            value = clamp(value, this.$effectiveMinimumZoom(), this.$maximumZoom)
        } else if(id === Map.BEARING){
            if(!Number.isFinite(Number(value))) return
            value = ((Number(value) % 360) + 360) % 360
        } else if(id === Map.CENTER){
            value = asCoordinate(value)
            if(!value.isValid || sameCoordinate(this.$center, value)) return
            this.$liveCenter = null
        } else if(id === Map.MINIMUMZOOMLEVEL){
            this.$minimumZoom = clamp(Number(value), 0, MAX_ZOOM)
            if(this.$zoom < this.$effectiveMinimumZoom()) this.zoomLevel = this.$effectiveMinimumZoom()
        } else if(id === Map.MAXIMUMZOOMLEVEL){
            this.$maximumZoom = clamp(Number(value), 0, MAX_ZOOM)
            if(this.$zoom > this.$maximumZoom) this.zoomLevel = this.$maximumZoom
        }
        if(id === Map.CENTER) this.$center = value
        if(id === Map.ZOOMLEVEL) this.$zoom = value
        if(id === Map.BEARING) this.$bearing = value
        super.$write(id, value)
        if(id === Map.PLUGIN){
            this.$plugin = value
            engine.markDirty(this, 32)
        }
        if(id === Item.WIDTH || id === Item.HEIGHT || id === Map.PLUGIN){
            this.$updateViewportMinimumZoom()
            this.$updateReady()
            if(this.$zoom < this.$effectiveMinimumZoom()) this.zoomLevel = this.$effectiveMinimumZoom()
            if(oldMinimumZoom !== this.$effectiveMinimumZoom()) engine.emit(this, Map.SIGNAL_minimumZoomLevelChanged)
        }
        if(id === Map.CENTER || id === Map.ZOOMLEVEL || id === Map.BEARING) engine.markDirty(this, 32)
        if(id === Map.MINIMUMZOOMLEVEL || id === Map.MAXIMUMZOOMLEVEL) engine.markDirty(this, 32)
    }

    $updateReady(){
        const ready = !!this.$plugin && this.$plugin.name === 'osm' && this.$v[Item.WIDTH] > 0 && this.$v[Item.HEIGHT] > 0
        if(ready !== this.$ready){
            this.$ready = ready
            engine.emit(this, Map.SIGNAL_mapReadyChanged)
        }
    }

    $centerValue(){
        if(!this.$liveCenter){
            this.$liveCenter = liveCoordinate(this.$center, () => {
                engine.emit(this, Map.SIGNAL_centerChanged)
                engine.markDirty(this, 32)
            }, (target, key, value) => {
                if(key !== 'latitude' && key !== 'longitude') return true
                const candidate = asCoordinate(target)
                candidate[key] = value
                return candidate.isValid
            })
        }
        return this.$liveCenter
    }

    $disposeNative(){
        for(const entry of Map.tiles.values()) entry.users.delete(this)
        super.$disposeNative()
    }
}

Map.tiles = new globalThis.Map()
defineType(Map, { props: {
    plugin: 'var',
    copyrightsVisible: { kind: 'bool', initial: true, effect: map => engine.markDirty(map, 32) },
    center: { kind: 'var', get(){ engine.track(this, Map.SIGNAL_centerChanged); return this.$centerValue() } },
    zoomLevel: { kind: 'real', initial: 8, get(){ engine.track(this, Map.SIGNAL_zoomLevelChanged); return this.$zoom } },
    bearing: { kind: 'real', initial: 0, get(){ engine.track(this, Map.SIGNAL_bearingChanged); return this.$bearing } },
    mapReady: { kind: 'bool', readonly: true, get(){ engine.track(this, Map.SIGNAL_mapReadyChanged); return this.$ready } },
    minimumZoomLevel: { kind: 'real', initial: 0, get(){ engine.track(this, Map.SIGNAL_minimumZoomLevelChanged); return this.$effectiveMinimumZoom() } },
    maximumZoomLevel: { kind: 'real', initial: MAX_ZOOM, get(){ engine.track(this, Map.SIGNAL_maximumZoomLevelChanged); return this.$maximumZoomValue() } },
    mapItems: { kind: 'var', readonly: true, get(){ engine.track(this, Item.SIGNAL_childrenChanged); return (this.$children || []).filter(child => child instanceof MapObject) } },
    gesture: { kind: 'var', readonly: true, get(){ return undefined } },
} })

class MapObject extends Item {
    $parentChanged(old, parent){
        super.$parentChanged(old, parent)
        if(old instanceof Map) engine.markDirty(old, 32)
        if(parent instanceof Map) engine.markDirty(parent, 32)
    }

    $write(id, value){
        if(this.$coordinateProperty(id)){
            value = asCoordinate(value)
            if(sameCoordinate(this.$v[id] || new Coordinate(), value)) return
            if(this.$liveCoordinates) this.$liveCoordinates.delete(id)
        }
        super.$write(id, value)
        if(this.$parent instanceof Map) engine.markDirty(this.$parent, 32)
    }

    $coordinateProperty(id){
        return (this instanceof MapCircle && id === MapCircle.CENTER)
            || (this instanceof MapRectangle && (id === MapRectangle.TOPLEFT || id === MapRectangle.BOTTOMRIGHT))
    }

    $coordinateValue(id){
        const signal = this.constructor.$type.props[id].signal
        engine.track(this, signal)
        if(!this.$liveCoordinates) this.$liveCoordinates = new globalThis.Map()
        if(!this.$liveCoordinates.has(id)){
            if(!(this.$v[id] instanceof Coordinate)) this.$v[id] = new Coordinate()
            this.$liveCoordinates.set(id, liveCoordinate(this.$v[id], () => {
                engine.emit(this, signal)
                if(this.$parent instanceof Map) engine.markDirty(this.$parent, 32)
            }))
        }
        return this.$liveCoordinates.get(id)
    }
}

class AnchorPoint extends GroupObject {
    $write(id, value){
        super.$write(id, value)
        if(this.$owner && this.$owner.$parent instanceof Map) engine.markDirty(this.$owner.$parent, 32)
    }
}
defineType(AnchorPoint, { props: { x: 'real', y: 'real' } })

class Border extends GroupObject {
    constructor(owner){ super(owner); this.$valid = true }
    $write(id, value){
        this.$valid = true
        super.$write(id, value)
        if(this.$owner && this.$owner.$parent instanceof Map) engine.markDirty(this.$owner.$parent, 32)
    }
}
defineType(Border, { props: { width: { kind: 'real', initial: 1 }, color: { kind: 'color', initial: 'black' } } })

class Line extends GroupObject {
    constructor(owner){ super(owner); this.$valid = true }
    $write(id, value){
        this.$valid = true
        super.$write(id, value)
        if(this.$owner && this.$owner.$parent instanceof Map) engine.markDirty(this.$owner.$parent, 32)
    }
}
defineType(Line, { props: { width: { kind: 'real', initial: 1 }, color: { kind: 'color', initial: 'black' } } })

class MapQuickItem extends MapObject {
    constructor(parent = null){
        super(parent)
        this.$defaultProperty = 'sourceItem'
        this.$liveCoordinate = null
        this.$coordinateAssigned = false
    }
    $write(id, value){
        if(id === MapQuickItem.COORDINATE){
            value = asCoordinate(value)
            if(sameCoordinate(this.$v[id] || new Coordinate(), value)) return
            this.$liveCoordinate = null
            this.$coordinateAssigned = true
        }
        Item.prototype.$write.call(this, id, value)
        if(id === MapQuickItem.COORDINATE){
            if(this.$parent instanceof Map) engine.markDirty(this.$parent, 32)
        }
        if(id === MapQuickItem.SOURCEITEM && value instanceof Item){
            if(value.$parent !== this) value.$setParent(this)
            this.$write(Item.WIDTH, value.$v[Item.WIDTH] || value.$v[Item.IMPLICITWIDTH] || 0)
            this.$write(Item.HEIGHT, value.$v[Item.HEIGHT] || value.$v[Item.IMPLICITHEIGHT] || 0)
        }
        if((id === MapQuickItem.COORDINATE || id === MapQuickItem.SOURCEITEM || id === MapQuickItem.ZOOMLEVEL) && this.$parent instanceof Map)
            engine.markDirty(this.$parent, 32)
    }
    $componentComplete(){
        super.$componentComplete()
        if(this.$coordinateAssigned) engine.emit(this, MapQuickItem.SIGNAL_coordinateChanged)
    }
    $coordinateValue(){
        let coordinate = this.$v[MapQuickItem.COORDINATE]
        if(!(coordinate instanceof Coordinate)) coordinate = this.$v[MapQuickItem.COORDINATE] = new Coordinate()
        if(!this.$liveCoordinate){
            this.$liveCoordinate = liveCoordinate(coordinate, () => {
                engine.emit(this, MapQuickItem.SIGNAL_coordinateChanged)
                if(this.$parent instanceof Map) engine.markDirty(this.$parent, 32)
            })
        }
        engine.track(this, MapQuickItem.SIGNAL_coordinateChanged)
        return this.$liveCoordinate
    }
}
MapQuickItem.$defaultProperty = 'sourceItem'
defineType(MapQuickItem, { props: {
    coordinate: { kind: 'var', get(){ engine.track(this, MapQuickItem.$type.propByName.get('coordinate').signal); return this.$coordinateValue() } },
    zoomLevel: 'real',
    sourceItem: 'var',
    anchorPoint: { group: AnchorPoint },
} })

class MapCircle extends MapObject {
    $collect(points){
        if(!this.center.isValid || this.radius <= 0) return
        for(const azimuth of [0, 90, 180, 270]) points.push(this.center.atDistanceAndAzimuth(this.radius, azimuth))
    }
}
defineType(MapCircle, { props: {
    center: { kind: 'var', get(){ return this.$coordinateValue(MapCircle.CENTER) }, set(value){ this.$assign(MapCircle.CENTER, value) } },
    radius: 'real', color: { kind: 'color', initial: 'transparent' }, border: { group: Border },
} })

class MapRectangle extends MapObject {
    $collect(points){
        if(this.topLeft.isValid) points.push(this.topLeft)
        if(this.bottomRight.isValid) points.push(this.bottomRight)
    }
}
defineType(MapRectangle, { props: {
    topLeft: { kind: 'var', get(){ return this.$coordinateValue(MapRectangle.TOPLEFT) }, set(value){ this.$assign(MapRectangle.TOPLEFT, value) } },
    bottomRight: { kind: 'var', get(){ return this.$coordinateValue(MapRectangle.BOTTOMRIGHT) }, set(value){ this.$assign(MapRectangle.BOTTOMRIGHT, value) } },
    color: { kind: 'color', initial: 'transparent' }, border: { group: Border },
} })

class MapPathShape extends MapObject {
    constructor(parent = null){ super(parent); this.$path = []; this.$pathView = this.$makePathView() }
    $collect(points){ for(let point of this.path) if(point.isValid) points.push(point) }
    pathLength(){ return this.$path.length }
    coordinateAt(index){ return this.$path[index] ? asCoordinate(this.$path[index]) : new Coordinate() }
    addCoordinate(value){ this.insertCoordinate(this.$path.length, value) }
    insertCoordinate(index, value){
        index = Math.trunc(Number(index))
        const point = asCoordinate(value)
        if(!point.isValid || !Number.isInteger(index) || index < 0 || index > this.$path.length) return
        this.$path.splice(index, 0, point)
        this.$pathChanged()
    }
    replaceCoordinate(index, value){
        const point = asCoordinate(value)
        if(!point.isValid || !Number.isInteger(index) || index < 0 || index >= this.$path.length) return
        this.$path[index] = point
        this.$pathChanged()
    }
    setCoordinate(index, value){ this.replaceCoordinate(index, value) }
    $coordinateIndex(value){
        const point = asCoordinate(value)
        if(point.isValid){
            for(let i = this.$path.length - 1; i >= 0; i--) if(sameCoordinate(this.$path[i], point)) return i
        }
        return -1
    }
    containsCoordinate(value){ return this.$coordinateIndex(value) >= 0 }
    removeCoordinate(value){
        const index = typeof value === 'number' ? value : this.$coordinateIndex(value)
        if(!Number.isInteger(index) || index < 0 || index >= this.$path.length) return
        this.$path.splice(index, 1)
        this.$pathChanged()
    }
    $write(id, value){
        if(id === MapPathShape.PATH){
            this.$path = Array.from(value || [], asCoordinate)
            this.$pathView = this.$makePathView()
            value = this.$path
        }
        super.$write(id, value)
    }
    $makePathView(){
        const owner = this
        return new Proxy(this.$path, {
            get(target, key){
                const value = Reflect.get(target, key, target)
                if(typeof key === 'string' && /^(0|[1-9]\d*)$/.test(key)) return value === undefined ? undefined : asCoordinate(value)
                if(['push', 'pop', 'shift', 'unshift', 'splice', 'reverse', 'sort'].includes(key) && typeof value === 'function')
                    return (...args) => {
                        if(key === 'push' || key === 'unshift') args = args.map(asCoordinate)
                        else if(key === 'splice') args = args.slice(0, 2).concat(args.slice(2).map(asCoordinate))
                        const result = value.apply(target, args)
                        owner.$pathChanged()
                        return result === target ? owner.$pathView : result
                    }
                if(key === Symbol.iterator) return function*(){ for(const coordinate of target) yield asCoordinate(coordinate) }
                return value
            },
            set(target, key, value){
                const ok = Reflect.set(target, key, key === 'length' ? value : asCoordinate(value), target)
                owner.$pathChanged()
                return ok
            },
        })
    }
    $pathChanged(){
        if(this.$parent instanceof Map) engine.markDirty(this.$parent, 32)
        engine.emit(this, MapPathShape.$type.propByName.get('path').signal)
    }
}
MapPathShape.$defaultProperty = 'path'
defineType(MapPathShape, { props: { path: { kind: 'var', get(){ engine.track(this, MapPathShape.$type.propByName.get('path').signal); return this.$pathView }, set(value){ this.$assign(MapPathShape.PATH, value) } } } })

class MapPolyline extends MapPathShape {}
defineType(MapPolyline, { props: { line: { group: Line } } })

class MapPolygon extends MapPathShape {
    $collect(points){ for(let point of this.path) if(point.isValid) points.push(point) }
}
defineType(MapPolygon, { props: { color: { kind: 'color', initial: 'transparent' }, border: { group: Border } } })

class MapItemView extends Repeater {
    constructor(parent = null){ super(parent); this.$typeName = 'MapItemView'; this.$autoFitViewport = false }
    $componentComplete(){
        super.$componentComplete()
        if(this.$autoFitViewport && this.$parent instanceof Map) this.$parent.fitViewportToMapItems()
    }
}
defineType(MapItemView, { props: { autoFitViewport: { kind: 'bool', initial: false, effect(view, value){ if(value && view.$parent instanceof Map) view.$parent.fitViewportToMapItems() } } } })

module.exports = { Map, Plugin, PluginParameter, MapObject, MapQuickItem, MapCircle, MapRectangle, MapPolyline, MapPolygon, MapItemView }
