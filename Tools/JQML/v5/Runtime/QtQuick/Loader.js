const engine = require('../Core/engine')
const { defineType, makeReadonly } = require('../Core/type')
const { resolveExact, load } = require('../QtQml/files')
const { Component, buildClass, startIncubation } = require('../QtQml/Component')
const { Item } = require('./Item')

function componentForSource(source, base){
    const resolved = resolveExact(source, base)
    const Class = load(resolved.type)
    if(!Class) return null
    const component = new Component(null, (parent, ctx, steps) => buildClass(Class, parent, steps))
    component.$fileLoad = true
    component.$v[Component.URL] = resolved.url
    return component
}

class Loader extends Item {
    constructor(parent = null){
        super(parent)
        this.$sourceComponent = null
        this.$sourceMode = null
        this.$properties = null
        this.$base = ''         // url of the file declaring the Loader
        this.$loadTimer = null
        this.$loadPending = false
        this.$loadGeneration = 0
        engine.scheduleComponentComplete(this)
    }

    $assign(id, value){
        if(id === Loader.SOURCE) this.$sourceMode = 'source'
        else if(id === Loader.SOURCECOMPONENT) this.$sourceMode = 'component'
        super.$assign(id, value)
    }

    $bind(id, fn, scope, self){
        if(id === Loader.SOURCE) this.$sourceMode = 'source'
        else if(id === Loader.SOURCECOMPONENT) this.$sourceMode = 'component'
        return super.$bind(id, fn, scope, self)
    }

    $cancelPendingLoad(){
        this.$incubator?.$cancel()
        this.$incubator = null
        if(this.$loadTimer){
            clearTimeout(this.$loadTimer)
            this.$loadTimer = null
        }
        this.$loadPending = false
        this.$loadGeneration++
    }

    // "If source or sourceComponent changes after this function is called but prior to the Loader
    // becoming active, the cached properties will be cleared." (Qt docs)
    setSource(source, properties){
        this.$sourceMode = 'source'
        this.$settingSource = true
        try {
            this.source = source
        } finally {
            this.$settingSource = false
        }
        this.$properties = properties || null
        if(this.$v[Loader.ACTIVE] && this.$f & engine.COMPLETED && !this.$v[Loader.ITEM]) this.$load()
        else if(this.$v[Loader.ACTIVE] && this.$f & engine.COMPLETED) this.$load()
    }

    $sourceChanged(){
        if(!this.$settingSource) this.$properties = null
        if(this.$f & engine.COMPLETED && !this.$settingSource) this.$load()
    }

    // "If an explicit size is not specified for the Loader, the Loader is automatically resized to the size
    // of the loaded item ... If the size of the Loader is specified explicitly ... the loaded item will be
    // resized to the size of the Loader." Both keep following later changes (Loader_006).
    $followItem(item){
        for(let link of this.$sizeLinks || []) engine.unsubscribe(link)
        this.$sizeLinks = []
        if(!(item instanceof Item)) return
        const explicitWidth = () => {
            if(this.$explicit & 1){
                item.width = this.width
                this.$write(Item.IMPLICITWIDTH, 0)
            } else this.$write(Item.IMPLICITWIDTH, item.width)
        }
        const explicitHeight = () => {
            if(this.$explicit & 2){
                item.height = this.height
                this.$write(Item.IMPLICITHEIGHT, 0)
            } else this.$write(Item.IMPLICITHEIGHT, item.height)
        }
        const implicitWidth = () => { if(!(this.$explicit & 1)) this.$write(Item.IMPLICITWIDTH, item.width) }
        const implicitHeight = () => { if(!(this.$explicit & 2)) this.$write(Item.IMPLICITHEIGHT, item.height) }
        if(this.$explicit & 1) explicitWidth()
        else implicitWidth()
        if(this.$explicit & 2) explicitHeight()
        else implicitHeight()
        let geometry = engine.PRIORITY_GEOMETRY
        this.$sizeLinks.push(engine.connect(this, Item.$type.props[Item.WIDTH].signal, explicitWidth, null, geometry))
        this.$sizeLinks.push(engine.connect(item, Item.$type.props[Item.WIDTH].signal, implicitWidth, null, geometry))
        this.$sizeLinks.push(engine.connect(this, Item.$type.props[Item.HEIGHT].signal, explicitHeight, null, geometry))
        this.$sizeLinks.push(engine.connect(item, Item.$type.props[Item.HEIGHT].signal, implicitHeight, null, geometry))
    }

    $load(){
        this.$cancelPendingLoad()
        let old = this.$v[Loader.ITEM]
        if(old){
            // QQuickLoaderPrivate::clear: the item's change listener goes with it
            this.$followItem(null)
            this.$write(Loader.ITEM, null)
            old.$releaseLater(true, true)
        }
        if(!this.$v[Loader.ACTIVE]){
            this.$write(Loader.STATUS, 0)
            this.$write(Loader.PROGRESS, 1)
            return
        }
        let component = this.$sourceMode === 'component' ? this.$v[Loader.SOURCECOMPONENT] : null
        let source = this.$v[Loader.SOURCE]
        if(this.$sourceMode !== 'component' && source){
            component = componentForSource(source, this.$base)
            // sourceComponent also exposes the component compiled from a URL.
            this.$selectingSource = true
            try { this.$write(Loader.SOURCECOMPONENT, component) }
            finally { this.$selectingSource = false }
            if(!component){
                if(this.$v[Loader.ASYNCHRONOUS]){
                    let generation = this.$loadGeneration
                    this.$loadPending = true
                    this.$write(Loader.PROGRESS, 0)
                    this.$write(Loader.STATUS, 2)
                    let finish = () => {
                        if(generation !== this.$loadGeneration || this.$f & engine.DESTROYED) return
                        this.$loadPending = false
                        this.$loadTimer = null
                        this.$write(Loader.PROGRESS, 1)
                        this.$write(Loader.STATUS, 3)
                    }
                    if(engine.inUpdate()) engine.queueCall(finish)
                    else this.$loadTimer = setTimeout(() => engine.queueCall(finish), 0)
                } else {
                    console.warn('Loader: cannot load ' + source)
                    this.$write(Loader.PROGRESS, 1)
                    this.$write(Loader.STATUS, 3)
                }
                return
            }
        }
        if(!component){
            this.$write(Loader.STATUS, 0)
            this.$write(Loader.PROGRESS, 1)
            return
        }
        if(this.$v[Loader.ASYNCHRONOUS]){
            let generation = this.$loadGeneration
            this.$loadPending = true
            this.$write(Loader.PROGRESS, 0)
            this.$write(Loader.STATUS, 2)
            const task = this.$incubator = startIncubation(component, this, this.$properties, 0)
            task.onStatusChanged = () => {
                if(this.$incubator === task){
                    this.$incubator = null
                    this.$loadPending = false
                }
                this.$acceptItem(task.object, generation)
            }
            return
        }
        this.$createItem(component)
    }

    $createItem(component){
        const generation = this.$loadGeneration
        let item = null
        let previous = engine.beginCreate()
        try {
            item = component.createObject(this, this.$properties, null, false)
            if(item) engine.creatingRoot(item)
        } finally {
            engine.endCreate(previous)
        }
        this.$acceptItem(item, generation)
    }

    $acceptItem(item, generation){
        // Component.onCompleted can change source/sourceComponent and synchronously start a
        // newer load. Do not let this stale item replace the newer result.
        if(generation !== this.$loadGeneration || this.$f & engine.DESTROYED){
            if(item && item.$releaseLater) item.$releaseLater(true, true)
            return
        }
        this.$properties = null
        if(!item){
            this.$write(Loader.PROGRESS, 1)
            this.$write(Loader.STATUS, Loader.Error)
            return
        }
        this.$followItem(item)
        this.$write(Loader.ITEM, item)
        this.$write(Loader.PROGRESS, 1)
        this.$write(Loader.STATUS, 1)
        engine.emitArgs(this, Loader.SIGNAL_loaded, [])
    }

    $asynchronousChanged(){
        if(!this.$v[Loader.ASYNCHRONOUS] && this.$loadPending){
            if(this.$incubator) return this.$incubator.forceCompletion()
            if(this.$loadTimer) clearTimeout(this.$loadTimer)
            this.$loadTimer = null
            this.$loadPending = false
            this.$loadGeneration++
            let component = this.$sourceMode === 'component' ? this.$v[Loader.SOURCECOMPONENT] : null
            if(this.$sourceMode !== 'component' && this.$v[Loader.SOURCE]) component = componentForSource(this.$v[Loader.SOURCE], this.$base)
            if(component) this.$createItem(component)
            else if(this.$v[Loader.SOURCE]){
                console.warn('Loader: cannot load ' + this.$v[Loader.SOURCE])
                this.$write(Loader.PROGRESS, 1)
                this.$write(Loader.STATUS, 3)
            }
        }
    }

    $disposeNative(){
        this.$cancelPendingLoad()
        super.$disposeNative()
    }

    $componentComplete(){
        super.$componentComplete()
        this.$load()
    }
}

const reload = (loader) => { if(loader.$f & engine.COMPLETED) loader.$load() }
function selectSource(loader, mode){
    if(loader.$selectingSource) return
    loader.$sourceMode = mode
    loader.$selectingSource = true
    try {
        if(mode === 'source') loader.$write(Loader.SOURCECOMPONENT, undefined)
        else loader.$write(Loader.SOURCE, '')
    } finally {
        loader.$selectingSource = false
    }
    loader.$sourceChanged()
}
const sourceChanged = (loader) => selectSource(loader, 'source')
const sourceComponentChanged = (loader) => selectSource(loader, 'component')

defineType(Loader, {
    props: {
        source: { kind: 'string', effect: sourceChanged, set(value){
            if(this.$v[Loader.SOURCE] === value){
                if(this.$sourceMode !== 'source') sourceChanged(this)
            } else this.$assign(Loader.SOURCE, value)
        } },
        sourceComponent: { kind: 'component', effect: sourceComponentChanged, set(value){
            if(this.$v[Loader.SOURCECOMPONENT] === value){
                if(this.$sourceMode !== 'component') sourceComponentChanged(this)
            } else this.$assign(Loader.SOURCECOMPONENT, value)
        } },
        active: { kind: 'bool', initial: true, effect: reload },
        item: { kind: 'var', initial: null, readonly: true },
        status: { kind: 'int', readonly: true },
        progress: { kind: 'real', initial: 1, readonly: true },
        asynchronous: { kind: 'bool', effect: (loader) => loader.$asynchronousChanged() },
    },
    signals: ['loaded'],
})
Loader.Null = 0
Loader.Ready = 1
Loader.Loading = 2
Loader.Error = 3

// read-only in Qt, writable in the base class
makeReadonly(Loader, 'implicitWidth')
makeReadonly(Loader, 'implicitHeight')

module.exports = { Loader }
