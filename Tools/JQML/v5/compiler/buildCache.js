// Local build cache. Store parse results before FileModel / Codegen mutate them.
// Resolution, checks and generation still run for all files, including changed imports.
const fs = require('fs')
const path = require('path')
const v8 = require('v8')
const { createHash, randomUUID } = require('crypto')

function digest(value){
    return createHash('sha256').update(value).digest('hex')
}

function read(file, key){
    try {
        const bytes = fs.readFileSync(file)
        if(bytes.toString('ascii', 0, 64) === key) return v8.deserialize(bytes.subarray(64))
    } catch(error){
        // A missing, obsolete or truncated entry is rebuilt.
    }
}

function write(file, key, result){
    const tmp = file + '.' + randomUUID()
    try {
        fs.writeFileSync(tmp, Buffer.concat([Buffer.from(key), v8.serialize(result)]))
        fs.renameSync(tmp, file)
    } finally {
        fs.rmSync(tmp, { force: true })
    }
}

function cached(file, key, build){
    const hit = read(file, key)
    if(hit !== undefined) return hit
    const result = build()
    write(file, key, result)
    return result
}

class BuildCache {
    constructor(dir, entry){
        this.dir = path.resolve(dir)
        fs.mkdirSync(this.dir, { recursive: true })
        this.prefix = digest(entry)
        // One file per entry instead of thousands of small reads on Windows.
        this.file = path.join(this.dir, this.prefix + '.ast')
        this.key = digest(digest(fs.readFileSync(require.resolve('./parser'))) + process.versions.v8)
        this.previous = read(this.file, this.key) || new Map()
        this.current = new Map()
        this.changed = false
    }

    parse(file, source, build){
        const hash = digest(source)
        const old = this.previous.get(file)
        if(old && old.hash === hash){
            this.current.set(file, old)
            return v8.deserialize(old.bytes)
        }
        const ast = build()
        this.changed = true
        this.current.set(file, { hash, bytes: v8.serialize(ast) })
        return ast
    }

    save(){
        if(this.changed || this.previous.size !== this.current.size) write(this.file, this.key, this.current)
        this.previous.clear()
        this.current.clear()
    }

    minify(source, options, build){
        const version = require('uglify-js/package.json').version
        const scope = digest(fs.readFileSync(require.resolve('./uglifyScope')))
        const key = digest(JSON.stringify([version, scope, !!process.env.JQML_UGLIFY_ORIGINAL, options]) + source)
        return cached(path.join(this.dir, this.prefix + '.min'), key, build)
    }
}

module.exports = { BuildCache, digest, cached }
