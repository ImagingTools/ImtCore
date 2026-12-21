// The sources of Runtime/ as one script that sets window.JQ: dist/core.js is this script minified (compiler/buildcore.js,
// npm run build); the tests and the benchmarks also run it unminified. Plain CommonJS: every module reachable from
// Runtime/index.js by a relative require, in the order first required.
const fs = require('fs')
const path = require('path')

const RUNTIME = path.resolve(__dirname, '../Runtime')
let cached = null
let cachedModules = null

// the modules: [{ file (relative to Runtime/), code: 'function(module, exports, __req){...}' }], index.js first
function sourcesModules(omit){
    if(!omit && cachedModules) return cachedModules
    let ids = new Map()
    let modules = []
    let visit = (file) => {
        if(ids.has(file)) return ids.get(file)
        let id = modules.length
        ids.set(file, id)
        modules.push(null)
        let source = fs.readFileSync(file, 'utf8')
        let body = source.replace(/require\((['"])(\.{1,2}\/[^'"]+)\1\)/g, (match, quote, request) => {
            // Optional entry-point imports only. Transitive dependencies are always followed.
            if(id === 0 && omit && omit.has(request)) return '({})'
            let target = path.resolve(path.dirname(file), request)
            if(!target.endsWith('.js')) target = fs.existsSync(target + '.js') ? target + '.js' : path.join(target, 'index.js')
            return '__req(' + visit(target) + ')'
        })
        modules[id] = { file: path.relative(RUNTIME, file), code: 'function(module, exports, __req){\n' + body + '\n}' }
        return id
    }
    visit(path.join(RUNTIME, 'index.js'))
    if(!omit) cachedModules = modules
    return modules
}

function sourcesBundle(omit){
    if(!omit && cached) return cached
    let modules = sourcesModules(omit).map(m => m.code)
    const bundle = '(function(){\nvar __defs = [' + modules.join(',\n') + '];\nvar __cache = [];\n' +
        'function __req(id){ if(__cache[id]) return __cache[id].exports; var m = __cache[id] = { exports: {} }; __defs[id](m, m.exports, __req); return m.exports }\n' +
        '__req(0)\n})();\n'
    if(!omit) cached = bundle
    return bundle
}

module.exports = { sourcesBundle, sourcesModules }
