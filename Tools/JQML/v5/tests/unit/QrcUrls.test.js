// Run: node --test tests/unit
// A file of the bundle has the url Qt serves it at: qrc:/qml/ + the path its .qrc declares (the prefix of its
// qresource and its alias), or qrc:/<prefix>/ for a resource outside /qml/. Qt.createComponent resolves a url
// exactly (Qt 6.8), so a page path such as "qrc:/qml/ProLife/Page.qml" or "qrc:/IotPlatform/Page.qml" finds
// the file only under that key.
const test = require('node:test')
const assert = require('node:assert/strict')
const fs = require('fs')
const os = require('os')
const path = require('path')
const { compile } = require('../../compiler/index')
const { load, applicationPart } = require('../bench/lib')

function write(root, files){
    for(let [name, text] of Object.entries(files)){
        let fileName = path.join(root, name)
        fs.mkdirSync(path.dirname(fileName), { recursive: true })
        fs.writeFileSync(fileName, text)
    }
}

// The urls of the bundle: the keys the generated code registers its files under
function bundle(files, entry, config){
    let root = fs.mkdtempSync(path.join(os.tmpdir(), 'jqml-qrc-'))
    try {
        write(root, files)
        let output = path.join(root, 'out')
        compile({ mode: 'js', entry: path.join(root, entry), output, name: 'index', config: config ? path.join(root, config) : undefined })
        return fs.readFileSync(path.join(output, 'index.js'), 'utf8')
    } finally {
        fs.rmSync(root, { recursive: true, force: true })
    }
}

const item = 'import QtQuick 2.15\nItem {}\n'
const main = 'import QtQuick 2.15\nItem {\n    Component.onCompleted: Qt.createComponent("qrc:/qml/ProLife/Page.qml")\n}\n'

test('a file of the entry dir gets the url its .qrc alias declares', () => {
    let code = bundle({
        'prolifeqml/Main.qml': main,
        'prolifeqml/Page.qml': item,
        'prolifeqml/prolifeqml.qrc': '<RCC>\n    <qresource prefix="/qml">\n'
            + '        <file alias="ProLife/Main.qml">Main.qml</file>\n'
            + '        <file alias="ProLife/Page.qml">Page.qml</file>\n'
            + '    </qresource>\n</RCC>\n',
    }, 'prolifeqml/Main.qml')
    assert.ok(code.includes('"ProLife/Page.qml"'), 'Page.qml is in the bundle as ProLife/Page.qml')
    assert.ok(code.includes('"ProLife/Main.qml"'), 'Main.qml is in the bundle as ProLife/Main.qml')
    assert.ok(!code.includes('"Page.qml"'), 'no key relative to the entry dir')
})

test('without a .qrc the url stays relative to the entry dir', () => {
    let code = bundle({
        'app/Main.qml': item,
        'app/Page.qml': item,
    }, 'app/Main.qml')
    assert.ok(code.includes('"Page.qml"'))
})

test('a file without an alias gets its path under the prefix', () => {
    let code = bundle({
        'app/Main.qml': item,
        'app/Views/Page.qml': item,
        'app/Views/qmldir': 'Page 1.0 Page.qml\n',
        'app/app.qrc': '<RCC><qresource prefix="/qml/App"><file>Views/Page.qml</file></qresource></RCC>',
        'app/Main2.qml': 'import QtQuick 2.15\nimport "Views"\nItem { Page {} }\n',
    }, 'app/Main2.qml')
    assert.ok(code.includes('"App/Views/Page.qml"'))
})

test('a qrc prefix outside /qml/ is part of the url', () => {
    let code = bundle({
        'app/Main.qml': item,
        'app/Page.qml': item,
        'app/app.qrc': '<RCC>\n    <qresource prefix="/Icons"/>\n    <qresource prefix="/Icons">\n'
            + '        <file alias="Page.qml">Page.qml</file>\n    </qresource>\n</RCC>\n',
    }, 'app/Main.qml')
    assert.ok(code.includes('"qrc:/Icons/Page.qml"'), 'the prefix and the alias are both in the url')
    assert.ok(!code.includes('"Page.qml"'), 'the url is not relative to the entry dir')
})

test('Qt.createComponent finds a file by a qrc url outside /qml/', () => {
    let code = bundle({
        'iotqml/Main.qml': 'import QtQuick 2.15\nItem {\n    property int status: -1\n    property string marker: ""\n'
            + '    Component.onCompleted: {\n'
            + '        let component = Qt.createComponent("qrc:/IotPlatform/AdministrationPage.qml")\n'
            + '        status = component.status\n'
            + '        if (component.status === Component.Ready){\n'
            + '            marker = component.createObject(this).marker\n'
            + '        }\n'
            + '    }\n'
            + '}\n',
        'iotqml/AdministrationPage.qml': 'import QtQuick 2.15\nItem { property string marker: "admin page" }\n',
        'iotqml/iotqml.qrc': '<RCC>\n    <qresource prefix="/qml">\n'
            + '        <file alias="Main.qml">Main.qml</file>\n'
            + '    </qresource>\n    <qresource prefix="/IotPlatform">\n'
            + '        <file alias="AdministrationPage.qml">AdministrationPage.qml</file>\n'
            + '    </qresource>\n</RCC>\n',
    }, 'iotqml/Main.qml')
    let { root, dispose } = load(applicationPart(code))
    try {
        assert.equal(root.status, 1)
        assert.equal(root.marker, 'admin page')
    } finally {
        dispose()
    }
})

test('resource URLs with and without /qml/ load distinct components', () => {
    const code = bundle({
        'Main.qml': `import QtQuick
Item {
    function marker(url) {
        return Qt.createComponent(url).createObject(this).objectName
    }
}`,
        'SharedPage.qml': 'import QtQuick\nItem { objectName: "shared" }\n',
        'ProductPage.qml': 'import QtQuick\nItem { objectName: "product" }\n',
        'app.qrc': `<RCC>
    <qresource prefix="/qml/IotPlatform"><file alias="Page.qml">SharedPage.qml</file></qresource>
    <qresource prefix="/IotPlatform"><file alias="Page.qml">ProductPage.qml</file></qresource>
</RCC>`,
    }, 'Main.qml')
    const { root, dispose } = load(applicationPart(code))
    try {
        assert.equal(root.marker('qrc:/qml/IotPlatform/Page.qml'), 'shared')
        assert.equal(root.marker('qrc:/IotPlatform/Page.qml'), 'product')
    } finally {
        dispose()
    }
})

test('a file with several aliases loads from each of their urls', () => {
    const code = bundle({
        'Main.qml': `import QtQuick
Item {
    property alias page: loader.item
    function marker(url) {
        let component = Qt.createComponent(url)
        return component.status === Component.Ready ? component.createObject(this).objectName : ""
    }
    Loader { id: loader; source: "qrc:/qml/Edo/Page.qml" }
}`,
        'Page.qml': 'import QtQuick\nItem { objectName: "page" }\n',
        'Other.qml': 'import QtQuick\nItem { objectName: "other" }\n',
        'app.qrc': `<RCC>
    <qresource prefix="/qml">
        <file alias="Page.qml">Page.qml</file>
        <file alias="Edo/Page.qml">Page.qml</file>
        <file alias="Other.qml">Other.qml</file>
        <file alias="Edo/Page.qml">Other.qml</file>
    </qresource>
    <qresource prefix="/Edo"><file>Page.qml</file></qresource>
</RCC>`,
    }, 'Main.qml')
    const { root, dispose } = load(applicationPart(code))
    try {
        assert.equal(root.page?.objectName, 'page')
        for(const url of ['qrc:/qml/Page.qml', 'qrc:/qml/Edo/Page.qml', 'qrc:/Edo/Page.qml']) assert.equal(root.marker(url), 'page', url)
        assert.equal(root.marker('qrc:/qml/Other.qml'), 'other')
        assert.equal(root.marker('qrc:/qml/Missing/Page.qml'), '')
    } finally {
        dispose()
    }
})

test('relative URLs from a product page retain the resource prefix', () => {
    const code = bundle({
        'Main.qml': `import QtQuick
Item {
    property var page
    Component.onCompleted: page = Qt.createComponent("qrc:/IotPlatform/Pages/Page.qml").createObject(this)
}`,
        'Page.qml': `import QtQuick
Item {
    property url componentUrl
    property var sibling
    Component.onCompleted: {
        let component = Qt.createComponent("../Sibling.qml")
        componentUrl = component.url
        sibling = Qt.createComponent(component.url).createObject(this)
    }
}`,
        'Sibling.qml': `import QtQuick
Item {
    objectName: "sibling"
    property url iconUrl: Qt.resolvedUrl("Icons/Menu.svg?size=16#symbol")
}`,
        'app.qrc': `<RCC>
    <qresource prefix="/IotPlatform">
        <file alias="Pages/Page.qml">Page.qml</file>
        <file>Sibling.qml</file>
    </qresource>
</RCC>`,
    }, 'Main.qml')
    const { root, dispose } = load(applicationPart(code))
    try {
        assert.equal(root.page.componentUrl, 'qrc:/IotPlatform/Sibling.qml')
        assert.equal(root.page.sibling.objectName, 'sibling')
        assert.equal(root.page.sibling.iconUrl, 'qrc:/IotPlatform/Icons/Menu.svg?size=16#symbol')
    } finally {
        dispose()
    }
})

test('a component made by module and type name has the qrc url of its file', () => {
    for(const [prefix, url] of [['/qml/Shop', 'qrc:/qml/Shop/Page.qml'], ['/Shop', 'qrc:/Shop/Page.qml']]){
        const code = bundle({
            'app/Main.qml': `import QtQuick
import Shop 1.0
Item {
    property url componentUrl
    property var page
    Component.onCompleted: {
        let component = Qt.createComponent("Shop", "Page")
        componentUrl = component.url
        page = Qt.createComponent(component.url).createObject(this)
    }
}`,
            'Shop/qmldir': 'module Shop\nPage 1.0 Page.qml\n',
            'Shop/Page.qml': 'import QtQuick\nItem { objectName: "page" }\n',
            'Shop/Shop.qrc': `<RCC><qresource prefix="${prefix}"><file>Page.qml</file></qresource></RCC>`,
            'app/app.json': '{ "dirs": ["../Shop"] }',
        }, 'app/Main.qml', 'app/app.json')
        const { root, dispose } = load(applicationPart(code))
        try {
            assert.equal(root.componentUrl, url)
            assert.equal(root.page.objectName, 'page')
        } finally {
            dispose()
        }
    }
})

test('a module file keeps its module url when its .qrc declares the same path', () => {
    let code = bundle({
        'app/Main.qml': 'import QtQuick 2.15\nimport mymodule 1.0\nItem { Thing {} }\n',
        'mymodule/qmldir': 'module mymodule\nThing 1.0 Thing.qml\n',
        'mymodule/Thing.qml': item,
        'mymodule/mymodule.qrc': '<RCC><qresource prefix="/qml"><file alias="mymodule/Thing.qml">Thing.qml</file></qresource></RCC>',
        'app/app.json': '{ "dirs": ["../mymodule"] }',
    }, 'app/Main.qml', 'app/app.json')
    assert.ok(code.includes('"mymodule/Thing.qml"'))
})

test('a module file the .qrc puts at the root of qml/ gets that url, as Qt serves it', () => {
    let code = bundle({
        'app/Main.qml': 'import QtQuick 2.15\nimport controls 1.0\nItem { Window {} }\n',
        'controls/qmldir': 'module controls\nWindow 1.0 Base/Window.qml\n',
        'controls/Base/Window.qml': item,
        'controls/controls.qrc': '<RCC><qresource prefix="/qml"><file alias="Window.qml">Base/Window.qml</file></qresource></RCC>',
        'app/app.json': '{ "dirs": ["../controls"] }',
    }, 'app/Main.qml', 'app/app.json')
    assert.ok(code.includes('"Window.qml"'))
    assert.ok(!code.includes('"controls/Base/Window.qml"'))
})

// import "qrc:/x.js" as X: the script the .qrc of the project declares at that resource path (prefix "/" of a qml.qrc
// next to main.qml, as Tesla-Dashboard-UI-3 has it); a script that is found nowhere is reported (Qt does not load the
// document)
function compiled(files, entry){
    let root = fs.mkdtempSync(path.join(os.tmpdir(), 'jqml-qrc-'))
    try {
        write(root, files)
        let output = path.join(root, 'out')
        let result = compile({ mode: 'js', entry: path.join(root, entry), output, name: 'index' })
        return { code: fs.readFileSync(path.join(output, 'index.js'), 'utf8'), warnings: result.warnings }
    } finally {
        fs.rmSync(root, { recursive: true, force: true })
    }
}

test('a script imported by its qrc: url is the file the .qrc declares there', () => {
    let { code, warnings } = compiled({
        'app/main.qml': 'import QtQuick 2.15\nimport "qrc:/LayoutManager.js" as Responsive\nItem { property var m: new Responsive.Manager(2) }\n',
        'app/LayoutManager.js': 'function Manager(n) { this.n = n }\n',
        'app/qml.qrc': '<RCC><qresource prefix="/"><file>main.qml</file><file>LayoutManager.js</file></qresource></RCC>',
    }, 'app/main.qml')
    assert.deepEqual(warnings, [])
    assert.match(code, /JQ\.script\("qrc:\/LayoutManager\.js",false,\(function\(Qt,\$c\)\{function Manager/)
})

test('a script that is not found is reported', () => {
    let { warnings } = compiled({
        'app/main.qml': 'import QtQuick 2.15\nimport "qrc:/Missing.js" as M\nimport "missing.js" as N\nItem {}\n',
    }, 'app/main.qml')
    assert.equal(warnings.length, 2)
    assert.match(warnings[0], /main\.qml:2: warning: script qrc:\/Missing\.js is not found/)
    assert.match(warnings[1], /main\.qml:3: warning: script missing\.js is not found/)
})
