

// ---- Loader -------------------------------------------------------------------------------

const files = {}        // bundle key (relative to qrc:/qml/ or a full qrc URL) -> class

function normalize(url){
    let parts = []
    for(let part of url.split('/')){
        if(part === '..') parts.pop()
        else if(part && part !== '.') parts.push(part)
    }
    return parts.join('/')
}

// a type compiled lazily is registered as a function that defines it on the first lookup
function load(T){
    return T && T.$lazy ? T() : T
}

// Qt.createComponent: the url resolved like QQmlContext::resolvedUrl against base, the file that asks for it, and
// looked up in the bundle only there. The bundle keeps the qrc:/qml/ resources at its root and the others under
// their resource prefix: { url, key, type } with the absolute url, the bundle path and the registered type (null
// when the bundle has no such file).
function resolveExact(url, base = ''){
    let text = String(url)
    let known = resolvedUrls.get(base)
    if(!known) resolvedUrls.set(base, known = new Map())
    let result = known.get(text)
    // a file missing so far may be registered later
    if(!result || result.key !== null && !result.type){
        result = resolveUrl(text, base)
        if(known.size >= RESOLVED_URLS) known.clear()
        known.set(text, result)
    }
    return result
}

// the urls resolved so far, by the file that asks (the objects of a model ask for the same few types each time)
const RESOLVED_URLS = 256
const resolvedUrls = new Map()

function resolveUrl(text, base){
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

module.exports = { files, load, resolveExact }
