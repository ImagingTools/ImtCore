// Differential tests: the same QML document in Qt 6 (qml -platform offscreen) and in JQML v5, their console.log lines
// compared. A case logs what it checks (values, the order of signals) and ends with Qt.quit().
//   node tests/diff/run.js [case.qml ...]          QML: the qml tool of Qt (QML env, or ~/Qt/<version>/<platform>/bin/qml)
// A case that imports QtTest is a TestCase run by qmltestrunner in Qt (its pointer and key events are real): its
// console.log lines (QDEBUG) and its failures ("FAIL <test>") are compared; v5 runs it with the root in the pointer scene.
// QtQuick.Controls is the Basic style in v5: Qt runs with QT_QUICK_CONTROLS_STYLE=Basic (not the style of the platform).
// test.json may declare dirs (QML module import roots) and browser:true (Canvas/images/font metrics require
// Playwright, selected by JQML_PLAYWRIGHT). Browser cases are explicitly skipped when Playwright is unavailable.
// DIFF_DIAGNOSTICS=stderr compares console traces while leaving intentional runtime diagnostics on stderr.
// Exit code 1 when a case differs.
const fs = require('fs')
const os = require('os')
const path = require('path')
const vm = require('vm')
const { spawnSync } = require('child_process')
const { compileQml, load } = require('../bench/lib')

// Opt in for CI suites that require a nonempty trace and a clean exit from
// both engines. Some legacy tests intentionally exercise failed components.
const strict = process.env.DIFF_STRICT === '1'
const QT_ENV = Object.assign({}, process.env, { QT_QUICK_CONTROLS_STYLE: 'Basic', QT_FORCE_STDERR_LOGGING: '1' })

function qtOutput(tool, args, env, timeout){
    const result = spawnSync(tool, args, { encoding: 'utf8', timeout, env, windowsHide: true })
    if(result.error) throw result.error
    if(strict && result.status !== 0) throw new Error('Qt failed for ' + args.at(-1) + '\n' + result.stdout + result.stderr)
    return (result.stdout || '') + (result.stderr || '')
}

function qmlTool(){
    if(process.env.QML) return process.env.QML
    let root = path.join(os.homedir(), 'Qt')
    for(let version of fs.existsSync(root) ? fs.readdirSync(root).sort().reverse() : []){
        for(let platform of ['macos', 'gcc_64', 'msvc2022_64', 'msvc2019_64']){
            let tool = path.join(root, version, platform, 'bin', process.platform === 'win32' ? 'qml.exe' : 'qml')
            if(fs.existsSync(tool)) return tool
        }
    }
    return null
}

const isTestCase = (file) => /^import QtTest/m.test(fs.readFileSync(file, 'utf8'))

// qmltestrunner of the same Qt: "QDEBUG : <name>::<test>() text" and "FAIL!  : <name>::<test>() message"
function qtTestLines(file, env = QT_ENV){
    let runner = path.join(path.dirname(qmlTool()), process.platform === 'win32' ? 'qmltestrunner.exe' : 'qmltestrunner')
    let out = qtOutput(runner, ['-platform', 'offscreen', '-input', file], env, 60000)
    let lines = []
    for(let line of out.split(/\r?\n/)){
        let debug = /^QDEBUG : \S+?\(\) (?:qml: )?(.*)$/.exec(line)
        if(debug){ lines.push(debug[1]); continue }
        let fail = /^FAIL!  : \S+::(\w+)\(\)/.exec(line)
        if(fail) lines.push('FAIL ' + fail[1])
    }
    return lines
}

// the documents of a case: its file, or every file of the directory of a case that is a directory (Main.qml with the
// singletons and the types its qmldir declares)
function caseDocuments(file){
    if(path.basename(file) !== 'Main.qml' || path.basename(path.dirname(file)) === 'cases') return { 'Main.qml': fs.readFileSync(file, 'utf8') }
    let documents = {}
    // the files of the directory and of its subdirectories (modules of the case imported as "Dir")
    let add = (dir, prefix) => {
        for(let name of fs.readdirSync(dir)){
            let full = path.join(dir, name)
            if(fs.statSync(full).isDirectory()) add(full, prefix + name + '/')
            else documents[prefix + name] = fs.readFileSync(full, /\.(png|jpe?g|gif|webp|ico|bmp|ttf|otf|woff2?)$/i.test(name) ? undefined : 'utf8')
        }
    }
    add(path.dirname(file), '')
    return documents
}

function compilerDocuments(file){
    let documents = caseDocuments(file)
    if(documents['test.json']){
        let config = JSON.parse(documents['test.json'])
        config.dirs = (config.dirs || []).flatMap(dir => {
            let prefix = dir === '.' ? '' : dir.replace(/^\.\//, '').replace(/\/$/, '') + '/'
            return [dir].concat(Object.keys(documents).filter(name => name.startsWith(prefix) && name.endsWith('/qmldir')).map(name => name.slice(0, -7)))
        })
        documents['test.json'] = JSON.stringify(config)
    }
    return documents
}

// a case: a .qml file of cases, or the Main.qml of a directory of cases
function caseFile(file){
    return fs.statSync(file).isDirectory() ? path.join(file, 'Main.qml') : file
}

// Qt prints console.log as "qml: text" on stderr; the lines of v5 are collected from its console
async function v5Lines(file){
    let lines = []
    // console.log of Qt (writeToConsole): the arguments as strings, an array as [a,b] (serializeArray, nested ones too)
    let serialize = (array, seen) => {
        seen.add(array)
        let out = '[' + array.map(v => Array.isArray(v) ? (seen.has(v) ? '[Circular]' : serialize(v, seen)) : String(v)).join(',') + ']'
        seen.delete(array)
        return out
    }
    let text = (args) => args.map(a => Array.isArray(a) ? serialize(a, new Set()) : String(a)).join(' ')
    let testCase = isTestCase(file)
    // a failure of a TestCase: "FAIL!  : <test> message"
    let error = (...a) => {
        if(process.env.DIFF_DIAGNOSTICS === 'stderr' && text(a).startsWith('JQML:')){
            process.stderr.write(text(a) + '\n')
            return
        }
        let fail = testCase && /^FAIL!  : (\w+)/.exec(text(a))
        lines.push(fail ? 'FAIL ' + fail[1] : 'ERROR ' + text(a))
        // DIFF_VERBOSE=1: the message of a failure too
        if(fail && process.env.DIFF_VERBOSE) lines.push('  ' + text(a))
    }
    let consoleOf = { log: (...a) => lines.push(text(a)), info(){}, debug(){}, warn(){}, error }
    let documents = compilerDocuments(file)
    let app = compileQml(documents, { allowWarnings: true, config: documents['test.json'] ? 'test.json' : undefined })
    // the platform Qt runs on (offscreen): its navigator for the focus policies of macOS, no hover effects (no mouse)
    let globals = { navigator: { platform: process.platform === 'darwin' ? 'MacIntel' : process.platform === 'win32' ? 'Win32' : 'Linux x86_64', language: 'en-US' } }
    let beforeMount = (JQ, context) => {
        JQ.Qt.styleHints.useHoverEffects = false
        if(Object.values(documents).some(source => source.includes('createQmlObject'))){
            let compiler = path.resolve(__dirname, '../../dist/qmlcompiler.js')
            vm.runInContext(fs.readFileSync(compiler, 'utf8'), context, { filename: compiler })
        }
    }
    let { context, JQ, root, dispose } = load(app, { console: consoleOf, globals, beforeMount })
    let tests = []
    // QQuickView::ResizeViewToRootObject (qml, qmltestrunner): the window is the size of the root; its content item (the
    // parent of the root, where the Overlay of popups is) is in the pointer scene
    let top = root && root.$parent && root.$parent.$isItem ? root.$parent : root
    if(top !== root) JQ.batch(() => {
        top.width = root.width
        top.height = root.height
    })
    // the qml tool shows the root in a window and activates it (a TestCase does it itself, as qmltestrunner)
    if(!testCase && !context.__jqmlQuit && JQ.keys && !JQ.keys.agent.root){
        JQ.keys.agent.root = top
        top.$isFocusScope = true
        JQ.batch(() => JQ.keys.activateWindow())
    }
    JQ.mouse.scene.roots = [top]
    if(testCase){
        let visit = (obj) => {
            if(obj instanceof JQ.types.TestCase) tests.push(obj)
            for(let child of obj.$children || []) visit(child)
        }
        visit(root)
    }
    let done = () => context.__jqmlQuit || (testCase && tests.every(t => t.completed))
    let start = Date.now()
    while(!done() && Date.now() - start < 30000) await new Promise((resolve) => setTimeout(resolve, 5))
    const completed = done()
    JQ.mouse.scene.roots = []
    dispose()
    if(strict && !completed) throw new Error('JQML did not finish ' + file)
    return lines
}

function importArguments(file){
    let config = path.join(path.dirname(file), 'test.json')
    if(!fs.existsSync(config)) return []
    let dirs = JSON.parse(fs.readFileSync(config, 'utf8')).dirs || []
    return dirs.flatMap(dir => ['-I', path.resolve(path.dirname(file), dir)])
}

async function main(){
    if(!qmlTool()){
        if(strict) throw new Error('Set QML to a Qt 6 qml executable')
        console.log('no qml tool of Qt 6: set QML=<path to qml>')
        process.exit(0)
    }
    let files = process.argv.slice(2)
    let cases = path.join(__dirname, 'cases')
    if(!files.length) files = fs.readdirSync(cases).filter(f => f.endsWith('.qml') || fs.existsSync(path.join(cases, f, 'Main.qml'))).map(f => path.join(cases, f))
    files = files.map(caseFile)
    let failed = 0
    for(let file of files){
        let configFile = path.join(path.dirname(file), 'test.json')
        let config = fs.existsSync(configFile) ? JSON.parse(fs.readFileSync(configFile, 'utf8')) : {}
        let browserCase = config.browser
        let qtEnv = config.qtFontDpi ? { ...QT_ENV, QT_FONT_DPI: String(config.qtFontDpi) } : QT_ENV
        if(browserCase && !require('../web/lib').playwright()){
            if(strict) throw new Error('Playwright required for ' + file)
            console.log('SKIP    ' + path.basename(path.dirname(file)) + ' (Playwright required)')
            continue
        }
        let qtOut = isTestCase(file) ? qtTestLines(file, qtEnv)
            : qtOutput(qmlTool(), ['-platform', 'offscreen', ...importArguments(file), file], qtEnv, 30000)
                .split(/\r?\n/).filter(l => l.startsWith('qml: ')).map(l => l.slice(5))
        let v5 = (process.env.DIFF_BROWSER || browserCase) ? await require('./browser')(compilerDocuments(file)) : await v5Lines(file)
        // DIFF_DUMP=<dir>: the lines of both, <case>.qt.txt and <case>.v5.txt, for a diff tool
        if(process.env.DIFF_DUMP){
            let base = path.join(process.env.DIFF_DUMP, path.basename(file, '.qml'))
            fs.mkdirSync(process.env.DIFF_DUMP, { recursive: true })
            fs.writeFileSync(base + '.qt.txt', qtOut.join('\n') + '\n')
            fs.writeFileSync(base + '.v5.txt', v5.join('\n') + '\n')
        }
        // Only explicitly named physical font metrics may vary by the configured pixel tolerance.
        // Labels, logical counts and every other part of the trace remain exact.
        let equalLine = (a, b) => {
            if(a === b) return true
            if(typeof a !== 'string' || typeof b !== 'string' || !config.metricsTolerance) return false
            let numbers = []
            let normalize = (line, reference) => line.replace(/\b(cw|ch|iw|ih) (-?\d+(?:\.\d+)?)/g, (all, key, value) => {
                if(config.metricsTolerance[key] === undefined) return all
                if(reference) numbers.push([key, Number(value)])
                else {
                    let expected = numbers.shift()
                    if(!expected || expected[0] !== key || Math.abs(expected[1] - Number(value)) > config.metricsTolerance[key]) return all
                }
                return key + ' <metric>'
            })
            let left = normalize(a, true), right = normalize(b, false)
            return left === right && numbers.length === 0
        }
        if(strict && (!qtOut.length || !v5.length)) throw new Error('Empty trace for ' + file)
        let same = qtOut.length === v5.length && qtOut.every((l, i) => equalLine(l, v5[i]))
        let name = path.basename(file) === 'Main.qml' && path.basename(path.dirname(file)) !== 'cases' ? path.basename(path.dirname(file)) + '/' : path.basename(file)
        console.log((same ? 'same    ' : 'DIFFERS ') + name + ' (' + qtOut.length + ' lines)' + (config.metricsTolerance ? ' [font metrics tolerance: ' + JSON.stringify(config.metricsTolerance) + 'px]' : ''))
        if(!same){
            failed++
            for(let i = 0; i < Math.max(qtOut.length, v5.length); i++){
                if(!equalLine(qtOut[i], v5[i])) console.log('  ' + i + '\n    Qt: ' + qtOut[i] + '\n    v5: ' + v5[i])
            }
        }
    }
    process.exit(failed ? 1 : 0)
}

main()
