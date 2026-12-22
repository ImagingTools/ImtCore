// Run: node --test tests/unit
// The translations are in the bundle: the compiler reads the .ts files of the translation_dir of the config and of its
// includes (${ENV}, relative to the folder of its own config, the includes first) with parseTs of the runtime and embeds
// the catalogs by the name of their file (ImtCore_ru_RU); context.language takes the catalogs <application>_<language>
// at once, without loading anything. A prefix of application that the bundle has no catalog of in any language (a product
// whose config has no translation_dir yet) is still loaded from ../Translations/.
const test = require('node:test')
const assert = require('node:assert/strict')
const fs = require('fs')
const os = require('os')
const path = require('path')
const vm = require('vm')
const { compile } = require('../../compiler/index')
const { loadTranslationDirs } = require('../../compiler/config')

const ts = (language, contexts) => `<?xml version="1.0" encoding="utf-8"?>
<!DOCTYPE TS>
<TS version="2.1" language="${language}">
${contexts}
</TS>
`

const IMTCORE_RU = ts('ru_RU', `<context>
    <name>Main</name>
    <message><source>Open</source><translation>Открыть</translation></message>
    <message><source>Open</source><comment>a door</comment><translation>Отворить</translation></message>
    <message numerus="yes"><source>%n file(s)</source><translation><numerusform>%n файл</numerusform><numerusform>%n файла</numerusform><numerusform>%n файлов</numerusform></translation></message>
    <message id="save.title"><source>Save</source><translation>Сохранить</translation></message>
    <message><source>Close</source><translation type="unfinished"></translation></message>
    <message><source>Old</source><translation type="vanished">Старое</translation></message>
</context>`)

const IMTCORE_DE = ts('de_DE', `<context>
    <name>Main</name>
    <message><source>Open</source><translation>Öffnen</translation></message>
</context>`)

const PRODUCT_RU = ts('ru_RU', `<context>
    <name>Other</name>
    <message><source>Print</source><translation>Печать</translation></message>
</context>
<context>
    <name>Main</name>
    <message><source>Open</source><translation>Открыть (продукт)</translation></message>
</context>`)

const MAIN = `import QtQuick 2.15
Item {
    property string open: qsTr("Open")
    property string door: qsTranslate("Main", "Open", "a door")
    property string files: qsTr("%n file(s)", "", 3)
    property string saved: qsTrId("save.title")
    property string print: qsTranslate("Other", "Print")
    property string close: qsTr("Close")
    property string old: qsTr("Old")
}
`

function write(file, text){
    fs.mkdirSync(path.dirname(file), { recursive: true })
    fs.writeFileSync(file, text)
}

// a product config (relative translation_dir) that includes a config of the library (translation_dir by ${ENV});
// product: false leaves the translation_dir of the product out
function project(options = {}){
    let root = fs.mkdtempSync(path.join(os.tmpdir(), 'jqml-translations-'))
    write(path.join(root, 'lib', 'Translations', 'ImtCore_ru_RU.ts'), IMTCORE_RU)
    write(path.join(root, 'lib', 'Translations', 'ImtCore_de_DE.ts'), IMTCORE_DE)
    write(path.join(root, 'lib', 'Translations', 'notes.txt'), 'not a catalog')
    write(path.join(root, 'product', 'Translations', 'Product_ru_RU.ts'), PRODUCT_RU)
    write(path.join(root, 'lib', 'web', 'lib.json'), JSON.stringify({ dirs: [], translation_dir: '${JQML_TEST_LIB}/Translations' }))
    let product = { includes: ['../lib/web/lib.json'], dirs: [] }
    if(options.product !== false) product.translation_dir = 'Translations'
    if(options.missing) product.translation_dir = 'NoSuchFolder'
    write(path.join(root, 'product', 'product.json'), JSON.stringify(product))
    write(path.join(root, 'product', 'app', 'Main.qml'), options.main || MAIN)
    process.env.JQML_TEST_LIB = path.join(root, 'lib')
    return root
}

function build(root, minify = false){
    let output = path.join(root, 'out')
    let result = compile({ mode: 'js', entry: path.join(root, 'product', 'app', 'Main.qml'), output, name: 'index', config: path.join(root, 'product', 'product.json'), minify })
    let code = fs.readFileSync(path.join(output, 'index.js'), 'utf8')
    return { warnings: result.warnings, code }
}

// the bundle in a context of its own; fetch is recorded and never answers with a catalog
function run(code){
    let loads = [], fetched = []
    let context = { console, setTimeout, clearTimeout, queueMicrotask }
    context.window = context
    context.fetch = (url) => {
        fetched.push(String(url))
        return Promise.resolve({ ok: false, text: () => Promise.resolve('') })
    }
    vm.createContext(context)
    context.addEventListener = (type, fn) => { if(type === 'load') loads.push(fn) }
    context.location = { pathname: '/', origin: '' }
    context.innerWidth = 100
    context.innerHeight = 100
    vm.runInContext(code.replace(/[\w$]+\.\$mount\(document\.body\)/, '0'), context)
    loads[0]()
    return { root: context.__root, JQ: context.JQ, fetched }
}

const texts = (root) => [root.open, root.door, root.files, root.saved, root.print, root.close, root.old]

test('translation_dir of the config and of its includes: ${ENV}, relative to its config, the includes first', () => {
    let root = project()
    try {
        assert.deepEqual(loadTranslationDirs(path.join(root, 'product', 'product.json')),
            [path.join(root, 'lib', 'Translations'), path.join(root, 'product', 'Translations')])
    } finally {
        fs.rmSync(root, { recursive: true, force: true })
    }
})

test('a translation_dir that is not there is a warning, the bundle is made', () => {
    let root = project({ missing: true })
    try {
        let { warnings, code } = build(root)
        assert.equal(warnings.filter((w) => /translation_dir is not found: .*NoSuchFolder/.test(w)).length, 1)
        assert.match(code, /JQ\.addTranslations\(/)
    } finally {
        fs.rmSync(root, { recursive: true, force: true })
    }
})

for(let minify of [false, true]){
    test('the compiled application translates at once when the language changes, with nothing loaded' + (minify ? ' (--minify)' : ''), () => {
        let root = project()
        try {
            let { warnings, code } = build(root, minify)
            assert.deepEqual(warnings, [])
            let { root: item, JQ, fetched } = run(code)
            let context = JQ.rootContext.context
            context.application = ['ImtCore', 'Product']
            assert.deepEqual(texts(item), ['Open', 'Open', '3 file(s)', 'save.title', 'Print', 'Close', 'Old'])
            context.language = 'ru_RU'
            // the catalogs of both prefixes, the product's after the library's (its message wins); qsTranslate,
            // disambiguation, numerus, qsTrId; untranslated and vanished messages are left out
            assert.deepEqual(texts(item), ['Открыть (продукт)', 'Отворить', '3 файла', 'Сохранить', 'Печать', 'Close', 'Old'])
            context.language = 'de_DE'
            assert.equal(item.open, 'Öffnen')
            assert.equal(item.print, 'Print')
            context.language = 'ru_RU'
            assert.equal(item.open, 'Открыть (продукт)')
            assert.deepEqual(fetched, [])
        } finally {
            fs.rmSync(root, { recursive: true, force: true })
        }
    })
}

test('the language set before the application takes the catalogs of the application when it is set', () => {
    let root = project()
    try {
        let { root: item, JQ, fetched } = run(build(root).code)
        let context = JQ.rootContext.context
        context.language = 'ru_RU'
        assert.equal(item.door, 'Open')
        context.application = ['ImtCore', 'Product']
        assert.equal(item.door, 'Отворить')
        assert.equal(item.print, 'Печать')
        assert.deepEqual(fetched, [])
    } finally {
        fs.rmSync(root, { recursive: true, force: true })
    }
})

test('a prefix the bundle has no catalog of is loaded from ../Translations/, the embedded ones are there at once', () => {
    let root = project({ product: false })
    try {
        let { root: item, JQ, fetched } = run(build(root).code)
        let context = JQ.rootContext.context
        context.application = ['ImtCore', 'Product']
        context.language = 'ru_RU'
        assert.equal(item.door, 'Отворить')
        assert.equal(item.open, 'Открыть')
        assert.deepEqual(fetched, ['../Translations/Product_ru_RU.ts'])
    } finally {
        fs.rmSync(root, { recursive: true, force: true })
    }
})

test('a bundle without a config embeds no translations', () => {
    let root = fs.mkdtempSync(path.join(os.tmpdir(), 'jqml-translations-'))
    try {
        write(path.join(root, 'app', 'Main.qml'), MAIN)
        let output = path.join(root, 'out')
        compile({ mode: 'js', entry: path.join(root, 'app', 'Main.qml'), output, name: 'index' })
        let code = fs.readFileSync(path.join(output, 'index.js'), 'utf8')
        assert.doesNotMatch(code.slice(code.lastIndexOf('\n;(function(){')), /addTranslations/)
    } finally {
        fs.rmSync(root, { recursive: true, force: true })
    }
})
