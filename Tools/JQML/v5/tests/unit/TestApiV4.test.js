// The contract of window.qmlTest (../testApiContract.js) on JQML v4; v5 runs it in ../web/TestApiWeb.test.js
const test = require('node:test')
const assert = require('node:assert/strict')
const path = require('node:path')
const { pathToFileURL } = require('node:url')
const { DOCUMENT, run } = require('../testApiContract')

const v4 = (file) => import(pathToFileURL(path.resolve(__dirname, '../../../v4/src', file)).href)

test('v4 keeps the contract of window.qmlTest', async () => {
    const [{ Engine }, { Flickable, ListView }, { Project }, { Renderer }, { Scene }, { createTestApi }, { Viewer }] =
        await Promise.all(['engine.js', 'items.js', 'project.js', 'renderer.js', 'scene.js', 'testapi.js', 'viewer.js'].map(v4))
    const engine = new Engine()
    engine.lenient = true
    const scene = new Scene(new Renderer(null), engine)
    const viewer = new Viewer(scene, engine, () => {})
    scene.resize(400, 400, 1)
    const project = new Project({ readText: async (name) => name === 'main.qml' ? DOCUMENT : null, readBytes: async () => null })
    await project.load('main.qml')
    viewer.load(project)
    let time = 0
    const settle = async () => {
        for(let i = 0; i < 4; i++){
            scene.root.$updateRequested = true
            scene.drawFrame(time += 0.016)
        }
    }
    await settle()
    const api = createTestApi({ engine, scene, nextFrame: settle, classes: { Flickable, ListView } })
    assert.deepEqual(await run(api, settle), [])
})
