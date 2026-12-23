

// ---- Loader -------------------------------------------------------------------------------

const files = {}        // bundle key (relative to qrc:/qml/ or a full qrc URL) -> class
let byName = null       // file name -> paths, built on the first lookup by name

function normalize(url){
    let parts = []
    for(let part of url.split('/')){
        if(part === '..') parts.pop()
        else if(part && part !== '.') parts.push(part)
    }
    return parts.join('/')
}

// "qrc:/qml/imtgui/X.qml", "imtgui/X.qml" or a url relative to base, the file that asks for it
// (Qt resolves against the caller's context); otherwise the file of that name whose path ends like
// the url, the last one registered
// a type compiled lazily is registered as a function that defines it on the first lookup
function load(T){
    return T && T.$lazy ? T() : T
}

function findFile(url, base = ''){
    return load(find(url, base))
}

function find(url, base){
    let text = String(url).replace(/[?#].*$/, '')
    if(/^qrc:/i.test(text)) return resolveExact(text).type
    let absolute = /^[a-z]+:/i.test(text) || text.startsWith('/')
    let key = normalize(text.replace(/^[a-z]+:/i, '').replace(/^\/*(qml\/)?/, ''))
    if(!absolute && base){
        let { type } = resolveExact(text, base)
        if(type) return type
    }
    if(files[key]) return files[key]
    if(!byName){
        byName = {}
        for(let path of Object.keys(files)){
            let name = path.slice(path.lastIndexOf('/') + 1)
            if(!byName[name]) byName[name] = []
            byName[name].push(path)
        }
    }
    let paths = byName[key.slice(key.lastIndexOf('/') + 1)]
    if(!paths) return null
    let matching = paths.filter(path => path.endsWith('/' + key))
    if(!matching.length) matching = paths
    return files[matching[matching.length - 1]]
}

// Qt.createComponent: the url resolved like QQmlContext::resolvedUrl against base, the file that asks for it, and
// looked up in the bundle only there. The bundle keeps the qrc:/qml/ resources at its root and the others under
// their resource prefix: { url, key, type } with the absolute url, the bundle path and the registered type (null
// when the bundle has no such file).
function resolveExact(url, base = ''){
    let text = String(url)
    let suffix = (text.match(/[?#].*$/) || [''])[0]
    let path = text.slice(0, text.length - suffix.length)
    let scheme = (path.match(/^([a-z][a-z0-9+.-]*):/i) || [])[1]
    let resource
    if(scheme){
        if(scheme.toLowerCase() !== 'qrc') return { url: text, key: null, type: null }
        resource = normalize(path.slice(scheme.length + 1))
    } else if(path.startsWith('/')){
        resource = normalize(path)
    } else {
        let directory = base.slice(0, base.lastIndexOf('/') + 1)
        let resourceDirectory = directory.startsWith('qrc:/') ? directory.slice(5) : 'qml/' + directory
        resource = normalize(resourceDirectory + path)
    }
    let resolved = 'qrc:/' + resource
    // Keep existing keys under /qml/ and reserve full URLs for the other resources.
    let key = resource.startsWith('qml/') ? resource.slice(4) : resource ? resolved : null
    return { url: resolved + suffix, key, type: key === null ? null : files[key] || null }
}

module.exports = { files, findFile, load, resolveExact }
