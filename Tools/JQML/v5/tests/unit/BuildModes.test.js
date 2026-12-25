const test = require('node:test')
const assert = require('node:assert/strict')
const fs = require('fs')
const os = require('os')
const path = require('path')
const zlib = require('zlib')
const { compile } = require('../../compiler')
const { load, CORE } = require('../bench/lib')

function fixture(t){
    const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'jqml-modes-'))
    t.after(() => fs.rmSync(dir, { recursive: true, force: true }))
    const entry = path.join(dir, 'Main.qml')
    fs.writeFileSync(entry, 'import QtQuick\nItem { width: 42 }')
    const cache = path.join(dir, 'cache')
    const build = (options = {}) => {
        compile({ entry, name: 'main', output: dir, mode: 'js', ...options })
        return fs.readFileSync(path.join(dir, options.mode === 'html' ? 'main.html' : 'main.js'), 'utf8')
    }
    return { dir, entry, cache, build }
}

test('cache preserves output across edits, dependency changes and truncated entries', t => {
    const { entry, dir, cache, build } = fixture(t)
    const child = path.join(dir, 'Child.qml')
    fs.writeFileSync(entry, 'import QtQuick\nChild { width: height + 1 }')
    for(let height of [10, 20]){
        fs.writeFileSync(child, 'import QtQuick\nItem { height: ' + height + ' }')
        const expected = build({ minify: true })
        assert.equal(build({ cache, minify: true }) === expected, true)
        assert.equal(build({ cache, minify: true }) === expected, true)
        for(let file of fs.readdirSync(cache)) fs.writeFileSync(path.join(cache, file), 'bad')
        assert.equal(build({ cache, minify: true }) === expected, true)
    }
})

test('shared runtime loads before the application and is reusable', t => {
    const { build, dir } = fixture(t)
    const html = build({ sharedRuntime: true, mode: 'html' })
    const app = build({ sharedRuntime: true })
    const scripts = [...html.matchAll(/<script src="([^"]+)"/g)].map(m => m[1])
    assert.equal(scripts.length, 2)
    assert.equal(scripts[1], 'main.js')
    assert.ok(app.length < 10000)
    const env = load(app, { core: path.join(dir, scripts[0]) })
    assert.equal(env.root.width, 42)
    env.dispose()
})

test('runtime folds Item indices only for the imported binding', () => {
    const { buildCore } = require('../../compiler/buildcore')
    const { Item } = require('../../Runtime/QtQuick/Item')
    const source = `
        const { Item } = __req(1)
        result = [Item.WIDTH, Item.HEIGHT, Item.length, 'Item.WIDTH', (Item => Item.WIDTH)({ WIDTH: 42 })]
    `
    const context = { __req: () => ({ Item: { length: 19 } }) }
    require('node:vm').runInNewContext(buildCore(source), context)
    assert.deepEqual([...context.result], [Item.WIDTH, Item.HEIGHT, 19, 'Item.WIDTH', 42])
})

// the full runtime has the optional modules too (RemoteScreen, Map, TestCase...); an application that does not use
// them gets a runtime without them (compiler/runtimeOutput.js)
test('runtime stays within the raw and gzip budgets', () => {
    const core = fs.readFileSync(CORE)
    assert.ok(core.length < 1265000, String(core.length))
    const packed = zlib.gzipSync(core).length
    assert.ok(packed < 380000, String(packed))
})
