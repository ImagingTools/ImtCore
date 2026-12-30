// Run: node --test tests/unit
// A library in the UMD form (moment.js) declares no top-level names: it sets a property of `this`, the global object at the
// top level of a script. A document that imports its module reads that global.
const test = require('node:test')
const assert = require('node:assert/strict')
const fs = require('fs')
const os = require('os')
const path = require('path')
const vm = require('vm')
const { compile } = require('../../compiler/index')
const { runtimes } = require('./runtimes')

for(let [name, load] of runtimes){
    const { jq } = load()

    for(let library of [true, false]){
        test(name + ': `this` of a ' + (library ? 'library' : 'document') + ' script is the global object', () => {
            let key = 'jqmlScriptGlobal' + library
            let ref = jq.script('lib.js', library, function(){
                this[key] = 'set'
                return {}
            }, () => [])
            try {
                jq.si(ref, library ? null : [{}])
                assert.equal(jq.sctxValue(null, key), 'set')
                assert.equal(key in ref, false)
            } finally {
                delete globalThis[key]
            }
        })
    }
}

test('a singleton gives the global that a UMD library of its module sets', () => {
    let root = fs.mkdtempSync(path.join(os.tmpdir(), 'jqml-umd-'))
    try {
        let files = {
            'lib/qmldir': 'module iotjs\nLib 1.0 lib.js\nsingleton Provider 1.0 Provider.qml\n',
            'lib/lib.js': ';(function (global, factory) {\n'
                + '    typeof exports === "object" && typeof module !== "undefined" ? module.exports = factory() :\n'
                + '    typeof define === "function" && define.amd ? define(factory) :\n'
                + '    global.umdValue = factory()\n'
                + '}(this, (function () { "use strict"; return function () { return "umd loaded" } })));\n',
            'lib/Provider.qml': 'pragma Singleton\nimport QtQuick 2.15\nQtObject {\n'
                + '    readonly property var instance: typeof umdValue !== "undefined" ? umdValue : globalThis.umdValue\n}\n',
            'app/Main.qml': 'import QtQuick 2.15\nimport iotjs 1.0\nItem {\n    property string text: Provider.instance()\n}\n',
            'app/app.json': '{ "dirs": ["../lib"] }',
        }
        for(let [file, text] of Object.entries(files)){
            fs.mkdirSync(path.dirname(path.join(root, file)), { recursive: true })
            fs.writeFileSync(path.join(root, file), text)
        }
        let output = path.join(root, 'out')
        compile({ mode: 'js', entry: path.join(root, 'app/Main.qml'), output, name: 'index', config: path.join(root, 'app/app.json') })
        // the page is not mounted: the root is made as the bootstrap makes it, without the content item
        let code = fs.readFileSync(path.join(output, 'index.js'), 'utf8')
        let made = code.replace(/\nwindow\.addEventListener\('load'[\s\S]*?const root = (JQ\.create\([^\n]*)\(content\)\)\n[\s\S]*?\n\}\)/, '\nwindow.__root = $1(null))')
        assert.notEqual(made, code)
        let context = { console: { log(){}, warn(){}, error(){} }, setTimeout, clearTimeout, queueMicrotask }
        context.window = context
        vm.createContext(context)
        vm.runInContext(made, context)
        assert.equal(context.__root.text, 'umd loaded')
    } finally {
        fs.rmSync(root, { recursive: true, force: true })
    }
})
