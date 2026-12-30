const engine = require('../Core/engine')
const { defineType } = require('../Core/type')
const { resolveExact } = require('../QtQml/files')
const { Item, bits } = require('./Item')

const vertex = `
attribute vec4 qt_Vertex;
attribute vec2 qt_MultiTexCoord0;
uniform mat4 qt_Matrix;
varying highp vec2 qt_TexCoord0;
void main(){
    gl_Position = qt_Matrix * qt_Vertex;
    qt_TexCoord0 = qt_MultiTexCoord0;
}`
const fragment = `
precision highp float;
varying highp vec2 qt_TexCoord0;
uniform sampler2D source;
void main(){ gl_FragColor = texture2D(source, qt_TexCoord0); }`

function source(item, text, fallback){
    if(!text) return fallback
    if(text.includes('void main')) return text
    const key = resolveExact(text, item.$qmlUrl || '').key
    const glsl = ShaderEffect.$sources.get(key)
    if(!glsl) throw new Error('Shader resource is missing from this bundle: ' + text)
    return glsl
}

function compile(gl, program, type, text){
    const shader = gl.createShader(type)
    gl.shaderSource(shader, text)
    gl.compileShader(shader)
    const ok = gl.getShaderParameter(shader, gl.COMPILE_STATUS)
    const log = gl.getShaderInfoLog(shader)
    if(ok) gl.attachShader(program, shader)
    gl.deleteShader(shader)
    if(!ok) throw new Error(log)
}

class ShaderEffect extends Item {
    constructor(parent = null){
        super(parent)
        this.$owners = new Set()
        this.$textures = new Map()
        if(!this.$dom) return
        const canvas = this.$canvas = document.createElement('canvas')
        canvas.style.cssText = 'width:100%;height:100%;display:block'
        this.$dom.prepend(canvas)
        this.$gl = canvas.getContext('webgl', { preserveDrawingBuffer: true })
    }

    $write(id, value){
        const old = this.$v[id]
        super.$write(id, value)
        if(old === this.$v[id]) return
        if(id === ShaderEffect.VERTEXSHADER || id === ShaderEffect.FRAGMENTSHADER) this.$reset()
        if(id >= ShaderEffect.VERTEXSHADER && id !== ShaderEffect.LOG && id !== ShaderEffect.STATUS) engine.markDirty(this, bits.STYLE)
    }

    $reset(){
        if(this.$program) this.$gl.deleteProgram(this.$program)
        this.$program = null
        if(this.$textures){
            for(let entry of this.$textures.values()) this.$gl.deleteTexture(entry.texture)
            this.$textures.clear()
        }
        this.$write(ShaderEffect.STATUS, ShaderEffect.Uncompiled)
    }

    $link(gl){
        const program = this.$program = gl.createProgram()
        compile(gl, program, gl.VERTEX_SHADER, source(this, this.vertexShader, vertex))
        compile(gl, program, gl.FRAGMENT_SHADER, source(this, this.fragmentShader, fragment))
        gl.bindAttribLocation(program, 0, 'qt_Vertex')
        gl.bindAttribLocation(program, 1, 'qt_MultiTexCoord0')
        gl.linkProgram(program)
        if(!gl.getProgramParameter(program, gl.LINK_STATUS)) throw new Error(gl.getProgramInfoLog(program))
        this.$uniforms = []
        for(let i = 0; i < gl.getProgramParameter(program, gl.ACTIVE_UNIFORMS); i++){
            const info = gl.getActiveUniform(program, i)
            this.$uniforms.push({ name: info.name.split('.').pop(), type: info.type, loc: gl.getUniformLocation(program, info.name) })
        }
        this.$write(ShaderEffect.LOG, '')
        this.$write(ShaderEffect.STATUS, ShaderEffect.Compiled)
    }

    $texture(gl, unit, value){
        const item = value && (value.sourceItem || value)
        const url = item && item.$paintUrl
        let entry = this.$textures.get(unit)
        gl.activeTexture(gl.TEXTURE0 + unit)
        if(!entry || entry.item !== item || entry.url !== url){
            if(entry) gl.deleteTexture(entry.texture)
            entry = { item, url, texture: gl.createTexture() }
            this.$textures.set(unit, entry)
            gl.bindTexture(gl.TEXTURE_2D, entry.texture)
            for(let key of [gl.TEXTURE_WRAP_S, gl.TEXTURE_WRAP_T]) gl.texParameteri(gl.TEXTURE_2D, key, gl.CLAMP_TO_EDGE)
            gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.LINEAR)
            gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, 1, 1, 0, gl.RGBA, gl.UNSIGNED_BYTE, new Uint8Array(4))
            const upload = image => {
                if(this.$textures.get(unit) !== entry || !image) return
                gl.activeTexture(gl.TEXTURE0 + unit)
                gl.bindTexture(gl.TEXTURE_2D, entry.texture)
                gl.pixelStorei(gl.UNPACK_PREMULTIPLY_ALPHA_WEBGL, true)
                gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, gl.RGBA, gl.UNSIGNED_BYTE, image)
                engine.markDirty(this, bits.STYLE)
            }
            if(url){
                const image = new Image()
                image.crossOrigin = 'anonymous'
                image.onload = () => upload(image)
                image.src = url
            } else if(item && item !== this && item.grabToImage) item.grabToImage(result => upload(result && result.image))
        }
        gl.bindTexture(gl.TEXTURE_2D, entry.texture)
    }

    $draw(gl){
        const w = this.width, h = this.height
        if(!this.$program) this.$link(gl)
        gl.useProgram(this.$program)
        const canvas = this.$canvas
        canvas.width = Math.ceil(w)
        canvas.height = Math.ceil(h)
        gl.viewport(0, 0, canvas.width, canvas.height)
        if(!this.$buffer) this.$buffer = gl.createBuffer()
        gl.bindBuffer(gl.ARRAY_BUFFER, this.$buffer)
        gl.bufferData(gl.ARRAY_BUFFER, new Float32Array([0,0,0,0, w,0,1,0, 0,h,0,1, w,h,1,1]), gl.STATIC_DRAW)
        for(let index of [0, 1]){
            gl.enableVertexAttribArray(index)
            gl.vertexAttribPointer(index, 2, gl.FLOAT, false, 16, index * 8)
        }
        let unit = 0
        for(let { name, type, loc } of this.$uniforms){
            const value = this[name]
            if(name === 'qt_Matrix') gl.uniformMatrix4fv(loc, false, [2/w,0,0,0, 0,-2/h,0,0, 0,0,1,0, -1,1,0,1])
            // The DOM already applies the item's effective opacity.
            else if(name === 'qt_Opacity') gl.uniform1f(loc, 1)
            else if(type === gl.SAMPLER_2D){
                this.$texture(gl, unit, value)
                gl.uniform1i(loc, unit++)
            } else if(type === gl.FLOAT) gl.uniform1f(loc, Number(value) || 0)
            else if(type === gl.INT || type === gl.BOOL) gl.uniform1i(loc, Number(value) || 0)
            else if(value && type === gl.FLOAT_VEC2) gl.uniform2f(loc, value.x ?? value.width, value.y ?? value.height)
            else if(value && type === gl.FLOAT_VEC3) gl.uniform3f(loc, value.x, value.y, value.z)
            else if(value && type === gl.FLOAT_VEC4){
                if(typeof value === 'string'){
                    const hex = require('../Core/color').coerceColor(value)
                    const a = hex.length === 9 ? parseInt(hex.slice(1, 3), 16) / 255 : 1
                    const rgb = hex.slice(-6).match(/../g).map(part => parseInt(part, 16) / 255 * a)
                    gl.uniform4f(loc, ...rgb, a)
                } else gl.uniform4f(loc, value.x, value.y, value.z, value.w)
            }
        }
        gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4)
    }

    $paint(dirty){
        super.$paint(dirty)
        if(!this.$canvas || !(dirty & (bits.STYLE | bits.GEOMETRY)) || this.width <= 0 || this.height <= 0) return
        if(this.status === ShaderEffect.Error) return
        try {
            if(!this.$gl) throw new Error('WebGL unavailable')
            this.$draw(this.$gl)
        } catch(error){
            this.$write(ShaderEffect.LOG, error.message)
            this.$write(ShaderEffect.STATUS, ShaderEffect.Error)
        }
    }

    $disposeNative(){
        this.$reset()
        if(this.$buffer) this.$gl.deleteBuffer(this.$buffer)
        super.$disposeNative()
    }
}
defineType(ShaderEffect, {
    props: { vertexShader: 'string', fragmentShader: 'string', log: { kind: 'string', readonly: true },
        status: { kind: 'int', initial: 1, readonly: true } },
})
Object.assign(ShaderEffect, { Compiled: 0, Uncompiled: 1, Error: 2, $sources: new Map() })
module.exports = { ShaderEffect }
