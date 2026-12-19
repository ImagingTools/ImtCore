const engine = require('../Core/engine')
const { defineType } = require('../Core/type')
const { Image } = require('./Image')
const { bits } = require('./Item')

// Use WebCodecs for frame control where available. Otherwise the browser
// animates the original background image at its native speed.
class AnimatedImage extends Image {
    $resetDecoder(){
        clearTimeout(this.$timer)
        this.$generation = (this.$generation || 0) + 1
        if(this.$decoder) this.$decoder.close()
        this.$decoder = null
        this.$write(AnimatedImage.FRAMECOUNT, 0)
    }

    $load(){
        this.$resetDecoder()
        super.$load()
    }

    $ready(url, size, paint){
        const generation = this.$generation
        super.$ready(url, size, paint)
        if(typeof ImageDecoder === 'undefined' || generation !== this.$generation) return
        this.$decode(paint, generation).catch(error => {
            if(generation === this.$generation) console.warn('AnimatedImage: ' + error.message)
        })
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
            this.$write(AnimatedImage.FRAMECOUNT, decoder.tracks.selectedTrack.frameCount)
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
                canvas.getContext('2d').drawImage(image, 0, 0)
                this.$paintUrl = canvas.toDataURL()
                engine.markDirty(this, bits.STYLE)
                if(this.playing && !this.paused && this.speed > 0 && this.frameCount > 1){
                    this.$timer = setTimeout(() => engine.batch(() => {
                        this.currentFrame = (index + 1) % this.frameCount
                    }), (image.duration || 100000) / (1000 * this.speed))
                }
            } finally { image.close() }
        }).catch(error => {
            if(decoder === this.$decoder) console.warn('AnimatedImage: ' + error.message)
        })
    }

    $disposeNative(){
        this.$resetDecoder()
        super.$disposeNative()
    }
}
const refresh = image => image.$showFrame()
defineType(AnimatedImage, {
    props: {
        playing: { kind: 'bool', initial: true, effect: refresh },
        paused: { kind: 'bool', effect: refresh },
        speed: { kind: 'real', initial: 1, effect: refresh },
        currentFrame: { kind: 'int', effect: refresh },
        frameCount: { kind: 'int', readonly: true },
    },
})
module.exports = { AnimatedImage }
