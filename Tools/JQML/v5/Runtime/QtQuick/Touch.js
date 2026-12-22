const engine = require('../Core/engine')
const { defineType } = require('../Core/type')
const { QtObject, GroupObject } = require('../Core/QtObject')
const { Item } = require('./Item')
const { PointerHandler, PointerDevice } = require('./PointerHandlers')
const { QPointF } = require('../Core/ValueTypes')

const clamp = (x, min, max) => Math.max(min, Math.min(max, x))

function geometry(points){
    const [a, b] = points
    return {
        center: new QPointF((a.x + b.x) / 2, (a.y + b.y) / 2),
        distance: Math.hypot(a.x - b.x, a.y - b.y),
        angle: Math.atan2(a.y - b.y, b.x - a.x) * 180 / Math.PI,
    }
}

function pinch(owner, points, canceled){
    const handler = owner instanceof PinchHandler
    const settings = handler ? owner : owner.pinch
    const target = handler ? owner.$target() : settings.target
    const start = owner.$start
    if(points.length < 2 || canceled){
        if(!start) return false
        owner.$start = null
        if(handler){
            owner.$write(PointerHandler.ACTIVE, false)
            if(canceled) engine.emitArgs(owner, PointerHandler.SIGNAL_canceled, [owner.centroid])
        } else {
            settings.$write(Pinch.ACTIVE, false)
            engine.emitArgs(owner, PinchArea.SIGNAL_pinchFinished, [owner.$event])
        }
        return false
    }
    const current = geometry(points)
    if(!start){
        if(!current.distance) return false
        owner.$start = { ...current, scale: target ? target.scale : 1, rotation: target ? target.rotation : 0,
            x: target ? target.x : 0, y: target ? target.y : 0 }
    }
    const base = owner.$start
    const scale = current.distance / base.distance
    const rotation = (current.angle - base.angle + 540) % 360 - 180
    const delta = new QPointF(current.center.x - base.center.x, current.center.y - base.center.y)
    if(handler){
        owner.$write(PinchHandler.CENTROID, { position: current.center, pressPosition: base.center })
        owner.$write(PinchHandler.ACTIVESCALE, scale)
        owner.$write(PinchHandler.ACTIVEROTATION, rotation)
        owner.$write(PinchHandler.ACTIVETRANSLATION, delta)
        owner.$write(PointerHandler.ACTIVE, true)
    } else {
        const event = owner.$event = { center: current.center, startCenter: base.center, scale,
            rotation, angle: current.angle, pointCount: points.length, accepted: true,
            point1: new QPointF(points[0].x, points[0].y), point2: new QPointF(points[1].x, points[1].y) }
        engine.emitArgs(owner, start ? PinchArea.SIGNAL_pinchUpdated : PinchArea.SIGNAL_pinchStarted, [event])
        if(!event.accepted){ owner.$start = null; return false }
        settings.$write(Pinch.ACTIVE, true)
    }
    if(start && target && !(target.$f & engine.DESTROYED)){
        target.scale = clamp(base.scale * scale, settings.minimumScale, settings.maximumScale)
        target.rotation = clamp(base.rotation + rotation, settings.minimumRotation, settings.maximumRotation)
        if(handler || settings.dragAxis & 1) target.x = clamp(base.x + delta.x, settings.minimumX, settings.maximumX)
        if(handler || settings.dragAxis & 2) target.y = clamp(base.y + delta.y, settings.minimumY, settings.maximumY)
    }
    return true
}

const low = { kind: 'real', initial: -Number.MAX_VALUE }
const high = { kind: 'real', initial: Number.MAX_VALUE }
const limits = { minimumX: low, maximumX: high, minimumY: low, maximumY: high }
class Pinch extends GroupObject {}
defineType(Pinch, {
    props: { ...limits, target: 'var', active: { kind: 'bool', readonly: true }, dragAxis: 'int',
        minimumScale: { kind: 'real', initial: 1 }, maximumScale: { kind: 'real', initial: 1 },
        minimumRotation: 'real', maximumRotation: 'real' },
})
const axes = { NoDrag: 0, XAxis: 1, YAxis: 2, XAndYAxis: 3 }
Object.assign(Pinch, axes)
class PinchArea extends Item {
    $touch(points, canceled){ return pinch(this, points, canceled) }
    $acceptTouch(count){ return count === 2 }
}
defineType(PinchArea, {
    props: { pinch: { group: Pinch } },
    signals: ['pinchStarted(pinch)', 'pinchUpdated(pinch)', 'pinchFinished(pinch)'],
})
class PinchHandler extends PointerHandler {
    $touch(points, canceled){ return pinch(this, points, canceled) }
    $acceptTouch(count){
        return count === 2 && this.enabled && (this.acceptedDevices & PointerDevice.TouchScreen) &&
            (this.acceptedPointerTypes & PointerDevice.Finger)
    }
}
defineType(PinchHandler, {
    props: { ...limits, minimumScale: 'real', maximumScale: high, minimumRotation: low, maximumRotation: high,
        activeScale: { kind: 'real', readonly: true }, activeRotation: { kind: 'real', readonly: true },
        activeTranslation: { kind: 'var', readonly: true }, centroid: { kind: 'var', readonly: true } },
})

class TouchPoint extends QtObject {}
defineType(TouchPoint, {
    props: { pointId: 'int', pressed: 'bool', x: 'real', y: 'real', startX: 'real', startY: 'real',
        previousX: 'real', previousY: 'real', sceneX: 'real', sceneY: 'real', pressure: 'real' },
})

class MultiPointTouchArea extends Item {
    $mousePress(x, y, button){
        if(!this.mouseEnabled || button !== 1 || !this.$acceptTouch(1)) return false
        this.$mouseMove(x, y)
        return true
    }
    $mouseMove(x, y){
        const scene = this.mapToItem(null, x, y)
        this.$touch([{ id: -1, x, y, sx: scene.x, sy: scene.y, pressure: 1 }], false)
    }
    $mouseRelease(){ this.$touch([], false) }
    $ungrabMouse(){ this.$touch([], true) }

    $acceptTouch(count){ return count >= this.minimumTouchPoints && count <= this.maximumTouchPoints }

    $touch(points, canceled){
        const active = this.$points || (this.$points = new Map())
        const released = [], pressed = [], updated = []
        for(let [id, point] of active){
            if(!canceled && points.some(p => p.id === id)) continue
            active.delete(id)
            point.pressed = false
            released.push(point)
        }
        if(released.length) engine.emitArgs(this, canceled ? MultiPointTouchArea.SIGNAL_canceled : MultiPointTouchArea.SIGNAL_released, [released])
        if(canceled) return false
        for(let p of points){
            let point = active.get(p.id)
            if(!point){
                if(active.size >= this.maximumTouchPoints) continue
                const pool = this.touchPoints && [].concat(this.touchPoints)
                const spare = this.$spare || (this.$spare = [])
                point = pool?.find(obj => !obj.pressed) || spare.find(obj => !obj.pressed)
                if(!point){ point = new TouchPoint(this); spare.push(point) }
                active.set(p.id, point)
                point.pointId = p.id
                point.startX = point.x = p.x
                point.startY = point.y = p.y
                point.pressed = true
                pressed.push(point)
            } else if(p.x !== point.x || p.y !== point.y) updated.push(point)
            point.previousX = point.x
            point.previousY = point.y
            point.x = p.x
            point.y = p.y
            point.sceneX = p.sx
            point.sceneY = p.sy
            point.pressure = p.pressure
        }
        if(pressed.length) engine.emitArgs(this, MultiPointTouchArea.SIGNAL_pressed, [pressed])
        if(updated.length) engine.emitArgs(this, MultiPointTouchArea.SIGNAL_updated, [updated])
        engine.emitArgs(this, MultiPointTouchArea.SIGNAL_touchUpdated, [[...active.values()]])
        return !!active.size
    }
}
defineType(MultiPointTouchArea, {
    props: { minimumTouchPoints: 'int', maximumTouchPoints: { kind: 'int', initial: 2147483647 },
        mouseEnabled: { kind: 'bool', initial: true }, touchPoints: 'var' },
    signals: ['pressed(touchPoints)', 'updated(touchPoints)', 'released(touchPoints)', 'canceled(touchPoints)', 'touchUpdated(touchPoints)'],
})

module.exports = { Pinch, PinchArea, PinchHandler, MultiPointTouchArea, TouchPoint }
