const fs = require('fs')
const path = require('path')
const zlib = require('zlib')

// QShader::serialized() uses qCompress and a version-dependent reflection
// section. Locate a length-prefixed GLSL ES 100 entry with the standard
// QShaderKey (source, version, flags, variant), independent of that section.
function extractShader(buffer){
    const bytes = zlib.inflateSync(buffer.subarray(4), { maxOutputLength: 16 * 1024 * 1024 })
    if(bytes.length !== buffer.readUInt32BE(0)) throw new Error('Invalid QSB length')
    const key = Buffer.from('00000001000000640000000100000000', 'hex')
    for(let i = bytes.indexOf(key); i >= 0; i = bytes.indexOf(key, i + 1)){
        if(i + 20 > bytes.length) continue
        const end = i + 20 + bytes.readUInt32BE(i + 16)
        if(end > bytes.length) continue
        const shader = bytes.toString('utf8', i + 20, end)
        if(shader.startsWith('#version 100')) return shader
    }
    throw new Error('QSB needs a GLSL ES 100 variant for WebGL')
}

function shaders(files){
    const entries = new Map()
    for(let file of files.values()){
        for(let element of file.elements){
            if(element.type !== 'ShaderEffect') continue
            for(let assignment of element.assigns){
                if(!['vertexShader', 'fragmentShader'].includes(assignment.name)) continue
                const match = /^\s*['"]([\w./-]+\.(?:qsb|vert|frag))['"]\s*;?\s*$/.exec(assignment.raw)
                if(!match || match[1].startsWith('/') || match[1].split('/').includes('..')) continue
                const local = path.resolve(path.dirname(file.fileName), match[1])
                if(!fs.existsSync(local)) continue
                const key = path.posix.join(path.posix.dirname(file.url || ''), match[1])
                if(entries.has(key)) continue
                entries.set(key, local.endsWith('.qsb') ? extractShader(fs.readFileSync(local)) : fs.readFileSync(local, 'utf8'))
            }
        }
    }
    let code = ''
    for(let [key, value] of entries) code += '\nJQ.types.ShaderEffect.$sources.set(' + JSON.stringify(key) + ',' + JSON.stringify(value) + ');'
    return code
}
module.exports = { extractShader, shaders }
