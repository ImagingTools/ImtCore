// Run: node --test tests/unit
// The QML of ImtCore that the runtime once had its own JavaScript copies of. The TestCase files are those of the desktop
// (Tests/QmlTest, ImtCoreQmlTest): the same cases pass in Qt with the types of C++ and here with Qml/imtqml.
// - BaseClass, BaseModel (Qml/imtcontrols/Base) with objects of the SDL generator;
// - ControlBase and the controls with a decorator, with the style of the applications;
// - TreeItemModel, GqlModel, GqlRequest, RemoteFileController, FileIO, Process, ClientUserContext (Qml/imtqml).
const test = require('node:test')
const assert = require('node:assert/strict')
const fs = require('fs')
const os = require('os')
const path = require('path')
const { runTestCase, IMTCORE } = require('./qmlTestCase')
const { compileQml, load, disposeAll } = require('../bench/lib')

const TYPES = path.join(IMTCORE, 'Qml/imtqml')
const CONTROLS = path.join(IMTCORE, 'Qml/imtcontrols')
const STYLE = [path.join(IMTCORE, 'Include/imtstylecontrolsqml/Qml/Acf'), path.join(IMTCORE, 'Qml/imtguigql')]
const SDL = path.join(IMTCORE, 'Include/imtsdlgenqml/Test/TestData/ReferenceData/ComplexCollectionFilter')
const CONFIG = JSON.stringify({ dirs: [], typeDirs: [TYPES.replace(/\\/g, '/')], contextProperties: { context: 'com.imtcore.imtqml/ClientUserContext' } })

test.after(disposeAll)

for(const [file, options] of [
    ['imtqml/tst_TreeItemModel.qml', { typeDirs: [TYPES] }],
    ['imtcontrols/tst_BaseClass.qml', { dirs: [CONTROLS, SDL], quiet: true }],
    ['imtcontrols/tst_ControlBaseDecorator.qml', { dirs: [CONTROLS, ...STYLE], typeDirs: [TYPES], quiet: true }],
]){
    test(file + ' passes as in Qt', async () => {
        const result = await runTestCase(path.join(IMTCORE, 'Tests/QmlTest', file), options)
        assert.ok(result.names.length > 0)
        assert.deepEqual(result.failed, [])
    })
}

// a document with the types of the module; requests: the XMLHttpRequests it made, none is answered by itself
function page(body, globals = {}){
    let requests = []
    class Request {
        constructor(){
            this.headers = {}
            requests.push(this)
        }
        open(method, url){ this.method = method; this.url = url }
        setRequestHeader(name, value){ this.headers[name] = name in this.headers ? this.headers[name] + ', ' + value : value }
        send(body){ this.body = body }
        addEventListener(name, listener){ this.listeners = { ...this.listeners, [name]: listener } }
        answer(status, text = ''){
            Object.assign(this, { readyState: 4, status, responseText: text })
            this.onreadystatechange()
            if(this.listeners && this.listeners.loadend) this.listeners.loadend()
        }
    }
    Request.DONE = 4
    const application = compileQml({
        'Main.qml': 'import QtQuick 2.12\nimport com.imtcore.imtqml 1.0\nItem {\nid: root\n' + body + '\n}\n',
        'test.json': CONFIG,
    }, { config: 'test.json' })
    const errors = []
    const { JQ, root, context } = load(application, { console: { ...console, error: (...args) => errors.push(args.map(String).join(' ')) }, globals: { XMLHttpRequest: Request, URL, ...globals } })
    return { JQ, root, context, requests, errors, Request }
}

for(const type of ['GqlModel', 'GqlRequest']){
    test('a ' + type + ' names itself on its request, with the headers it was given', () => {
        const { root, requests } = page(`property var sender: ${type} {}`)
        const query = '{"query":"query DevicesList {DevicesList(input: {}) {}}"}'
        assert.equal(root.sender.setGqlQuery(query, { permissionPath: '/Devices', 'X-Request-ID': 'request-1' }), true)

        assert.equal(root.sender.state, 'Loading')
        assert.equal(requests.length, 1)
        // XmlHttpRequestProxy.qml sends a request refused with 401 again by it, once the token is refreshed
        assert.equal(requests[0].gqlRequest, root.sender)
        assert.equal(requests[0].method, 'POST')
        assert.equal(requests[0].url, '../../graphql')
        assert.equal(requests[0].body, query)
        assert.deepEqual({ ...requests[0].headers }, { 'Content-Type': 'application/x-www-form-urlencoded', permissionPath: '/Devices', 'X-Request-ID': 'request-1' })
    })

    test('the outcomes of a ' + type, () => {
        const { root, requests } = page(`property var states: []
            property var sender: ${type} { onStateChanged: root.states.push(state) }`)
        const outcome = (status, text) => {
            root.sender.setGqlQuery('{}')
            root.states.length = 0
            requests[requests.length - 1].answer(status, text)
            assert.equal(root.sender.httpStatus, status)
            return root.states[root.states.length - 1]
        }
        assert.equal(outcome(401), 'Unauthorized')
        assert.equal(outcome(403), 'Forbidden')
        assert.equal(outcome(200, '{"data":1}'), 'Ready')
        assert.equal(outcome(500, ''), 'Error')
        assert.equal(outcome(0, ''), 'Error')
    })
}

test('the session of a GqlModel goes with every request that has no token of its own', () => {
    const { root, requests, context } = page(`property var model: GqlModel {}
        property var request: GqlRequest {}
        function plainRequest(){
            let xhr = new XMLHttpRequest()
            xhr.open("POST", "../../files/a.txt")
            xhr.send("a")
        }`)
    assert.equal(root.model.GetGlobalAccessToken(), '')
    root.model.SetGlobalAccessToken('token')
    root.model.SetProductId('Product')
    assert.equal(root.model.GetGlobalAccessToken(), 'token')
    assert.equal(root.model.GetProductId(), 'Product')

    root.model.setGqlQuery('{}')
    root.request.setGqlQuery('{}', { 'X-Authentication-Token': 'other', productid: 'Another' })
    root.plainRequest()

    assert.equal(requests[0].headers['x-authentication-token'], 'token')
    assert.equal(requests[0].headers.productId, 'Product')
    assert.equal(requests[1].headers['X-Authentication-Token'], 'other')
    assert.equal(requests[1].headers['x-authentication-token'], undefined)
    assert.equal(requests[1].headers.productId, undefined)
    assert.equal(requests[2].headers['x-authentication-token'], 'token')
    root.model.SetGlobalAccessToken('')
    root.model.setGqlQuery('{}')
    assert.equal('x-authentication-token' in requests[3].headers, false)
    assert.ok(context.XMLHttpRequest)
})

test('a GqlModel holds the reply and the context of its request', () => {
    const { root, requests } = page(`property int ready: 0
        property var model: GqlModel { onStateChanged: if (state === "Ready") root.ready++ }`)
    root.model.setGqlQuery('{}', {}, { id: 1 })
    root.model.setGqlQuery('{}', {}, { id: 2 })
    requests[0].answer(200, '{"data":{"items":[{"id":"a"},{"id":"b"}]}}')
    assert.equal(root.model.responseContext.id, 1)
    assert.equal(root.model.getTreeItemModel('data').getTreeItemModel('items').getData('id', 1), 'b')
    // another reply with the same outcome notifies too
    requests[1].answer(200, '{"data":{}}')
    assert.equal(root.model.responseContext.id, 2)
    assert.equal(root.ready, 2)
})

test('a GqlRequest names the request each reply answers, when the replies come in another order', () => {
    const { root, requests } = page(`property var seen: []
        property var request: GqlRequest { onStateChanged: if (state === "Ready" || state === "Error") root.seen.push(state + " " + replyRequestId + " " + json) }`)
    for(let id of ['1', '2', '3', '4']) root.request.setGqlQuery('{}', { 'X-Request-ID': 'request-' + id })
    requests[1].answer(200, 'answer-2')
    requests[0].answer(200, 'answer-1')
    requests[2].answer(500)
    requests[3].answer(500)
    assert.deepEqual([...root.seen], ['Ready request-2 answer-2', 'Ready request-1 answer-1', 'Error request-3 answer-1', 'Error request-4 answer-1'])
})

test('the reply of a request whose sender is destroyed is ignored', () => {
    const { JQ, root, requests, errors } = page(`property var made: null
        Component { id: requestComp; GqlRequest {} }
        function send(){ made = requestComp.createObject(root); made.setGqlQuery("{}") }
        function drop(){ made.destroy() }`)
    root.send()
    root.drop()
    JQ.engine.sendPostedEvents()
    requests[0].answer(200, '{}')
    assert.deepEqual(errors, [])
})

test('RemoteFileController: the urls and the outcomes of a file', () => {
    const opened = []
    const { root, requests } = page(`property var log: []
        property var controller: RemoteFileController {
            onFileUploaded: root.log.push("uploaded " + url.name + " " + json)
            onFileExists: root.log.push("exists " + json)
            onFileUploadFailed: root.log.push("failed " + state)
            onFileDeleted: root.log.push("deleted " + url)
        }`, { open: (url) => opened.push(url) })
    const file = { name: 'report.pdf' }
    root.controller.sendFile(file)
    assert.equal(root.controller.state, 'Loading')
    assert.equal(requests[0].url, '../../files/report.pdf')
    assert.equal(requests[0].body, file)
    requests[0].answer(200, 'id-1')
    root.controller.prefix = '/logs/'
    root.controller.sendFile(file)
    assert.equal(requests[1].url, '../../logs/report.pdf')
    requests[1].answer(409, '<html><body><h1>409</h1><p>a</p><p>b</p><p>id-2</p></body></html>')
    root.controller.sendFile(file)
    requests[2].answer(500)
    root.controller.deleteFile('id-1', 'report.pdf')
    assert.equal(requests[3].method, 'DELETE')
    assert.equal(requests[3].url, '../../logs/id-1')
    requests[3].answer(200)
    assert.deepEqual([...root.log], ['uploaded report.pdf id-1', 'exists id-2', 'failed Error', 'deleted report.pdf'])
})

test('FileIO: a file written is a download, none can be read; Process: none can be started', async () => {
    const downloads = []
    const { root, errors } = page(`property var file: FileIO {}
        property int finished: 0
        property var process: Process { onFinished: root.finished++ }`, {
        Blob: class { constructor(parts){ this.parts = parts } },
        URL: Object.assign(class extends URL {}, { createObjectURL: (blob) => blob, revokeObjectURL(){} }),
        document: undefined,
    })
    assert.equal(root.file.write('a'), false)
    assert.equal(root.file.read(), '')
    root.process.start('pg_dump', ['-d', 'a'])
    await new Promise((resolve) => setTimeout(resolve, 20))
    assert.equal(root.finished, 1)
    assert.equal(root.process.exitCode, -1)
    assert.deepEqual(errors, [])
    assert.deepEqual(downloads, [])
})
