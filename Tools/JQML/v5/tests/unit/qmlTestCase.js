// Runs a TestCase file (a tst_*.qml of ImtCore/Tests/QmlTest, a QML test of this folder) on dist/core.js without a page:
// { passed: [names], failed: [messages], errors: [console.error lines] }
const fs = require('fs')
const os = require('os')
const path = require('path')
const { compile } = require('../../compiler/index')
const { applicationPart, load } = require('../bench/lib')

const IMTCORE = path.resolve(__dirname, '../../../../..')

// options: dirs, typeDirs, contextProperties of the config; globals of the page; onLoad(JQ, context)
async function runTestCase(file, options = {}){
    let root = fs.mkdtempSync(path.join(os.tmpdir(), 'jqml-testcase-'))
    let application
    let log = console.log
    try {
        let config = path.join(root, 'test.json')
        fs.writeFileSync(config, JSON.stringify({ dirs: options.dirs || [], typeDirs: options.typeDirs || [], contextProperties: options.contextProperties || {} }))
        if(options.quiet) console.log = () => {}
        let { warnings } = compile({ mode: 'js', entry: path.resolve(file), output: root, name: 'index', config })
        if(warnings.length && !options.quiet) throw new Error(warnings.join('\n'))
        application = applicationPart(fs.readFileSync(path.join(root, 'index.js'), 'utf8'))
    } finally {
        console.log = log
        fs.rmSync(root, { recursive: true, force: true })
    }

    let result = { passed: [], failed: [], errors: [] }
    let write = (...args) => {
        let line = args.map(String).join(' ')
        let pass = /^PASS   : (\S+)/.exec(line)
        if(pass) result.passed.push(pass[1])
        else if(/^FAIL!/.test(line)) result.failed.push(line)
        else result.other && result.other.push(line)
    }
    let page = { log: write, info: write, debug(){}, warn(){}, error: (...args) => { write(...args); result.errors.push(args.map(String).join(' ')) } }
    let { JQ, root: item, dispose } = load(application, { console: page, globals: options.globals, beforeMount: options.beforeMount })
    let top = item.$parent && item.$parent.$isItem ? item.$parent : item
    JQ.mouse.scene.roots = [top]
    let tests = []
    let visit = (object) => {
        if(object instanceof JQ.types.TestCase) tests.push(object)
        for(let child of object.$children || []) visit(child)
    }
    visit(item)
    let start = Date.now()
    while(!tests.every(test => test.completed) && Date.now() - start < 20000) await new Promise(resolve => setTimeout(resolve, 5))
    if(!tests.length || !tests.every(test => test.completed)) result.failed.push('the TestCase did not finish')
    result.names = tests.flatMap(test => test.$testNames())
    JQ.mouse.scene.roots = []
    dispose()
    return result
}

module.exports = { runTestCase, IMTCORE }
