const path = require('path')
const fs = require('fs')
const { cached, digest } = require('./buildCache')

function fullRuntime(){
    return fs.readFileSync(path.resolve(__dirname, '../dist/core.js'), 'utf8')
}

function sharedName(runtime){
    return 'jqml-' + digest(runtime).slice(0, 16) + '.js'
}

// Only trim independent entry-point imports. Keep all modules for dynamically compiled QML.
function compactRuntime(files, code, cache){
    const imports = new Set()
    for(const file of files.values()){
        for(const imp of file.imports) if(imp.isModule) imports.add(String(imp.path))
    }
    const omit = new Set()
    if(!imports.has('QtLocation') && !/QtLocation|MapQuickItem|MapItemView|MapPolygon|MapCircle|MapRectangle|MapPolyline|Plugin|\bMap\b/.test(code)){
        omit.add('./QtLocation/Map')
        if(!imports.has('QtPositioning') && !/QtPositioning|Coordinate/.test(code)) omit.add('./QtPositioning/Coordinate')
    }
    if(!imports.has('QtTest') && !/TestCase|SignalSpy/.test(code)){
        omit.add('./QtTest/TestCase')
        omit.add('./QtTest/SignalSpy')
    }
    if(!imports.has('QtWebSockets') && !code.includes('WebSocket')) omit.add('./QtWebSockets/WebSocket')
    if(!code.includes('Canvas')) omit.add('./QtQuick/Canvas')
    if(!code.includes('RemoteScreen')) omit.add('./ImtCore/RemoteScreen')
    if(!omit.size) return fullRuntime()
    const source = require('./runtimeBundle').sourcesBundle(omit)
    const build = () => require('./buildcore').buildCore(source)
    if(!cache) return build()
    const key = digest(source + require('uglify-js/package.json').version + fs.readFileSync(require.resolve('./buildcore'), 'utf8'))
    return cached(path.join(cache.dir, 'runtime-' + digest([...omit].join(',')).slice(0, 16)), key, build)
}

module.exports = { sharedName, fullRuntime, compactRuntime }
