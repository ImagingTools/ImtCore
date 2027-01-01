// QML -> JS compiler. Output <name>.js = dist/core.js (the runtime) + generated code + bootstrap.
const fs = require('fs')
const path = require('path')
const { sharedName, fullRuntime, compactRuntime } = require('./runtimeOutput')
const parser = require('./parser')
const { FileModel } = require('./model')
const { Codegen } = require('./codegen')
const { loadConfig, loadIconTheme, loadTranslationDirs, loadContextProperties } = require('./config')
const { loadTranslations, translationsCode } = require('./translations')

// the icons of a theme: index.theme lists its directories (Size, Scale); a file <dir>/<name>.png|svg of one of them
// (the url of a file is its resource path, as under ":/" in Qt: from the folder above the search path, "icons/...")
function themeIcons(theme){
    let icons = {}
    for(let base of theme.paths){
        let root = path.join(base, theme.name)
        let index = path.join(root, 'index.theme')
        if(!fs.existsSync(index)) continue
        let text = fs.readFileSync(index, 'utf8')
        let dirs = ((/^Directories=(.*)$/m.exec(text) || [])[1] || '').split(',').map(d => d.trim()).filter(Boolean)
        for(let dir of dirs){
            let section = new RegExp('^\\[' + dir.replace(/[.*+?^${}()|[\]\\@]/g, '\\$&') + '\\]([^\\[]*)', 'm').exec(text)
            let scale = section && /^Scale=(\d+)/m.exec(section[1]) ? Number(/^Scale=(\d+)/m.exec(section[1])[1]) : 1
            let full = path.join(root, dir)
            if(!fs.existsSync(full)) continue
            for(let file of fs.readdirSync(full)){
                let m = /^(.*)\.(png|svg)$/.exec(file)
                if(!m) continue
                let url = path.relative(path.dirname(base), path.join(full, file)).split(path.sep).join('/')
                ;(icons[m[1]] || (icons[m[1]] = {}))[scale] = url
            }
        }
    }
    return icons
}

function readFileModel(fileName, cache){
    let source = fs.readFileSync(fileName, 'utf8')
    parser.parse.nowParsingFile = fileName
    let ast = cache ? cache.parse(fileName, source, () => parser.parse(source)) : parser.parse(source)
    let name = path.basename(fileName, '.qml')
    let model = new FileModel(name, fileName).build(ast)
    model.usesScopedQt = /createComponent|createQmlObject|resolvedUrl/.test(source)
    model.createsQmlObjects = source.includes('createQmlObject')
    // `import "dir"` and `import "x.js"` in the strings of a file that builds documents with Qt.createQmlObject: the bundle
    // takes them, as Qt would read them from the disk
    model.documentImports = model.createsQmlObjects
        ? [...source.matchAll(/import\s+\\?["']([^"'\\\n]+)\\?["']/g)].map(m => m[1])
        : []
    return model
}

// qmldir lines: "module Name", "Type 1.0 File.qml", "singleton Type 1.0 File.qml"
function readQmldir(dir){
    let qmldir = path.resolve(dir, 'qmldir')
    let entries = []
    entries.module = ''
    if(!fs.existsSync(qmldir)) return entries
    for(let line of fs.readFileSync(qmldir, 'utf8').split(/\r?\n/)){
        let parts = line.trim().split(/\s+/)
        if(parts[0] === 'module') entries.module = parts[1] || ''
        if(!parts[0] || parts[0] === 'module' || parts[0].startsWith('#')) continue
        let singleton = parts[0] === 'singleton'
        if(singleton) parts.shift()
        if(parts.length >= 3 && parts[2].endsWith('.qml')) entries.push({ type: parts[0], version: parts[1], file: path.resolve(dir, parts[2]), singleton })
        else if(parts.length >= 3 && parts[2].endsWith('.js')) entries.push({ type: parts[0], file: path.resolve(dir, parts[2]), script: true })
    }
    return entries
}

const pathKey = (fileName) => {
    let key = path.normalize(path.resolve(fileName))
    return process.platform === 'win32' ? key.toLowerCase() : key
}

function normalizeResource(resource){
    let parts = []
    for(let part of resource.split('/')){
        if(part === '..') parts.pop()
        else if(part && part !== '.') parts.push(part)
    }
    return parts.join('/')
}

// The .qrc files of a dir: file -> its bundle key. Keep URLs under qrc:/qml/ relative to that directory and
// use full resource URLs for files outside it.
const qrcDirs = new Map()
function readQrcDir(dir){
    let dirKey = pathKey(dir)
    if(qrcDirs.has(dirKey)) return qrcDirs.get(dirKey)
    let urls = new Map()
    // every resource the .qrc files of the dir declare: its path (without qrc:/) -> the file
    urls.$resources = new Map()
    // every key of a file: one listed under several aliases is served at each of them
    urls.$all = new Map()
    qrcDirs.set(dirKey, urls)
    let names = []
    try {
        names = fs.readdirSync(dir).filter(name => name.endsWith('.qrc'))
    } catch(e) {
        return urls
    }
    for(let name of names){
        let prefix = ''
        let text = fs.readFileSync(path.resolve(dir, name), 'utf8')
        for(let m of text.matchAll(/<qresource\b([^>]*?)\/?>|<file\b([^>]*)>([^<]*)<\/file>/g)){
            if(m[0].startsWith('<qresource')){
                prefix = normalizeResource((m[1].match(/\bprefix\s*=\s*"([^"]*)"/) || [])[1] || '')
                continue
            }
            let file = m[3].trim()
            let alias = (m[2].match(/\balias\s*=\s*"([^"]*)"/) || [])[1]
            let resource = normalizeResource((prefix ? prefix + '/' : '') + (alias || file))
            let fileKey = pathKey(path.resolve(dir, file))
            let previous = urls.get(fileKey)
            let underQml = resource.startsWith('qml/')
            let url = underQml ? resource.slice(4) : 'qrc:/' + resource
            if(!urls.$resources.has(resource)){
                urls.$resources.set(resource, path.resolve(dir, file))
                if(!urls.$all.has(fileKey)) urls.$all.set(fileKey, [])
                urls.$all.get(fileKey).push(url)
            }
            if(!previous || (underQml && previous.startsWith('qrc:/'))) urls.set(fileKey, url)
        }
    }
    return urls
}

// The .qrc files of the dir of a file, or of the nearest dir above, that declare it, or null
function qrcOf(fileName){
    let key = pathKey(fileName)
    let dir = path.dirname(path.resolve(fileName))
    while(true){
        let urls = readQrcDir(dir)
        if(urls.has(key)) return urls
        let parent = path.dirname(dir)
        if(parent === dir) return null
        dir = parent
    }
}

// The url of a file as a .qrc of its dir or of a dir above declares it, or null
function qrcUrl(fileName){
    let urls = qrcOf(fileName)
    return urls && urls.get(pathKey(fileName))
}

// The other urls the same .qrc files declare for it
function qrcAliases(fileName){
    let urls = qrcOf(fileName)
    if(!urls) return []
    let key = pathKey(fileName)
    return (urls.$all.get(key) || []).filter(url => url !== urls.get(key))
}

// The file of a resource url (qrc:/LayoutManager.js) as a .qrc of the dir of fileName, or of a dir above, declares it
// (the resources of the application Qt serves at qrc:/), or null
function qrcFile(url, fileName){
    let resource = normalizeResource(String(url).replace(/^qrc:/, ''))
    let dir = path.dirname(path.resolve(fileName))
    while(true){
        let file = readQrcDir(dir).$resources.get(resource)
        if(file) return file
        let parent = path.dirname(dir)
        if(parent === dir) return null
        dir = parent
    }
}

// module: { name, root } of a module dir, or null for a plain dir (the entry's, an imported one). The files
// are the qmldir ones, or every .qml with all or when the dir has no qmldir. A file's url is its qrc path: the
// one a .qrc declares for it (Qt serves the file there; the /qml/ root is left out), else relative to the root of
// the module that holds it, or to the entry's dir.
function addDir(files, dir, module, modules, entryDir, all = false){
    let entries = readQmldir(dir)
    let byFile = new Map()
    let versions = new Map()
    for(let entry of entries){
        let key = path.normalize(entry.file)
        let versionKey = key + '\0' + entry.type
        if(!versions.has(versionKey)) versions.set(versionKey, [])
        versions.get(versionKey).push(entry.version)
        entry.versions = versions.get(versionKey)
        byFile.set(key, entry)
    }
    for(let e of entries){
        if(!e.script || !fs.existsSync(e.file)) continue
        files.$scripts.set(e.type, e.file)
        // the scripts of a module, or of a directory with a qmldir: every document importing it gets them
        for(let key of module ? [module.name, 'dir:' + pathKey(dir)] : ['dir:' + pathKey(dir)]){
            if(!files.$moduleScripts.has(key)) files.$moduleScripts.set(key, [])
            if(!files.$moduleScripts.get(key).includes(e.file)) files.$moduleScripts.get(key).push(e.file)
        }
    }
    entries = entries.filter(e => !e.script)
    let names = !all && (module || fs.existsSync(path.resolve(dir, 'qmldir'))) ? entries.map(e => e.file) : fs.readdirSync(dir).filter(n => n.endsWith('.qml')).map(n => path.resolve(dir, n))
    let holder = module || modules.find(m => !path.relative(m.root, dir).startsWith('..') && !path.isAbsolute(path.relative(m.root, dir)))
    for(let fileName of names){
        let key = pathKey(fileName)
        if(!fs.existsSync(fileName) || files.$paths.has(key)) continue
        files.$paths.add(key)
        let entry = byFile.get(path.normalize(fileName))
        let model = readFileModel(fileName, files.$cache)
        if(entry){
            model.name = entry.type
            model.qmlVersion = entry.versions.length > 1 ? entry.versions : entry.version
            if(entry.singleton) model.singleton = true
        }
        model.dir = pathKey(dir)
        model.module = module ? module.name : ''
        let relative = path.relative(holder ? holder.root : entryDir, fileName).split(path.sep).join('/')
        model.url = qrcUrl(fileName) || (holder ? holder.name + '/' + relative : relative)
        model.urlAliases = qrcAliases(fileName)
        model.fromModule = !!module
        // stands for a type of C++, whose methods have the names they have there (compiler/checks.js)
        model.ofTypes = !!module && !!module.ofTypes
        files.set(model.url, model)
        if(module){
            if(!files.$modules.has(module.name)) files.$modules.set(module.name, new Map())
            files.$modules.get(module.name).set(model.name, model)
        }
    }
}

// Types visible to the entry: module dirs of the config (qmldir), every .qml next to the entry and the dirs
// files import by path. files: url -> FileModel; $modules: module name -> (type -> FileModel);
// $scripts: qmldir qualifier -> .js file. A dir import gets dirKey, the key of FileModel.dir.
function collectFiles(entry, configPath, cache){
    let files = new Map()
    files.$cache = cache
    files.$scripts = new Map()
    files.$moduleScripts = new Map()
    files.$modules = new Map()
    files.$paths = new Set()
    files.$qrcUrl = qrcUrl
    files.$qrcFile = qrcFile
    let configured = configPath && fs.existsSync(configPath) ? loadConfig(configPath) : []
    let dirs = configured.filter(dir => fs.existsSync(dir))
    // a module may span several dirs with their own qmldir; urls are relative to the topmost one
    let modules = dirs.map(dir => ({ name: readQmldir(dir).module || path.basename(dir), root: path.resolve(dir), ofTypes: !!configured.types && configured.types.has(dir) }))
    for(let module of modules){
        for(let other of modules){
            if(other.name === module.name && other.root.length < module.root.length) module.root = other.root
        }
    }
    let entryDir = path.dirname(entry)
    let added = new Set(dirs.map(pathKey))
    dirs.forEach((dir, i) => addDir(files, dir, modules[i], modules, entryDir))
    addDir(files, entryDir, null, modules, entryDir, true)
    added.add(pathKey(entryDir))
    for(let file of files.values()){
        for(let imp of file.imports){
            let target = String(imp.path || '').replace(/^["']|["']$/g, '')
            if(imp.isModule || target.endsWith('.js') || /^[a-z]+:/i.test(target)) continue
            let dir = path.resolve(path.dirname(file.fileName), target)
            imp.dirKey = pathKey(dir)
            if(added.has(imp.dirKey) || !fs.existsSync(dir)) continue
            added.add(imp.dirKey)
            addDir(files, dir, null, modules, entryDir, true)
        }
        let addDocumentDir = (dir) => {
            if(added.has(pathKey(dir)) || !fs.existsSync(dir) || !fs.statSync(dir).isDirectory()) return
            added.add(pathKey(dir))
            addDir(files, dir, null, modules, entryDir, true)
        }
        for(let target of file.documentImports || []){
            if(target.endsWith('.js') || /^[a-z]+:/i.test(target)) continue
            addDocumentDir(path.resolve(path.dirname(file.fileName), target))
        }
        // a script that calls Qt.createQmlObject resolves the types of its documents against its own directory
        for(let imp of file.imports){
            let target = String(imp.path || '').replace(/^["']|["']$/g, '')
            if(!target.endsWith('.js') || (/^[a-z]+:/i.test(target) && !target.startsWith('qrc:'))) continue
            let script = target.startsWith('qrc:') ? qrcFile(target, file.fileName) : path.resolve(path.dirname(file.fileName), target)
            if(!script) continue
            if(!fs.existsSync(script)) continue
            let source = fs.readFileSync(script, 'utf8')
            if(!source.includes('createQmlObject')) continue
            addDocumentDir(path.dirname(script))
            for(let m of source.matchAll(/import\s+\\?["']([^"'\\\n]+)\\?["']/g)){
                if(!m[1].endsWith('.js') && !/^[a-z]+:/i.test(m[1])) addDocumentDir(path.resolve(path.dirname(script), m[1]))
            }
        }
    }
    return files
}

// The .qml files compile() reads (--list-qml, the build's dependencies): those declared by the qmldir of every
// module dir of the config, and the ones next to the entry when its dir is not one of them
function listQmlFiles(configPath, entry = ''){
    let files = []
    let seen = new Set()
    let remember = (fileName) => {
        let absolute = path.resolve(fileName).replace(/\\+/g, '/')
        let key = process.platform === 'win32' ? absolute.toLowerCase() : absolute
        if(seen.has(key)) return
        seen.add(key)
        files.push(absolute)
    }
    let entryDir = entry ? path.dirname(path.resolve(path.dirname(path.resolve(configPath)), entry)) : ''
    let entryIsModule = false
    for(let dir of loadConfig(configPath)){
        if(entryDir && path.resolve(dir) === entryDir) entryIsModule = true
        if(!fs.existsSync(path.resolve(dir, 'qmldir'))) throw new Error('no qmldir in ' + dir)
        for(let e of readQmldir(dir)) if(!e.script) remember(e.file)
    }
    if(entryDir && !entryIsModule){
        for(let name of fs.readdirSync(entryDir)){
            if(name.endsWith('.qml') && fs.statSync(path.resolve(entryDir, name)).isFile()) remember(path.resolve(entryDir, name))
        }
    }
    return files
}

// The QML styles and the runtime name Windows fonts ("Segoe UI", "Consolas"). Without these faces a browser
// on another system falls back to its serif default; here each name resolves to the closest local font.
const FONT_FACES = [
    ['Segoe UI', 400, ['Segoe UI', 'SegoeUI', 'Helvetica Neue', 'HelveticaNeue', 'Noto Sans', 'NotoSans-Regular', 'DejaVu Sans', 'Liberation Sans', 'Arial', 'ArialMT']],
    ['Segoe UI', 700, ['Segoe UI Bold', 'SegoeUI-Bold', 'Helvetica Neue Bold', 'HelveticaNeue-Bold', 'Noto Sans Bold', 'NotoSans-Bold', 'DejaVu Sans Bold', 'Liberation Sans Bold', 'Arial Bold', 'Arial-BoldMT']],
    ['Consolas', 400, ['Consolas', 'Menlo', 'Menlo-Regular', 'Monaco', 'DejaVu Sans Mono', 'Liberation Mono', 'Courier New', 'CourierNewPSMT']],
    ['Consolas', 700, ['Consolas Bold', 'Consolas-Bold', 'Menlo Bold', 'Menlo-Bold', 'DejaVu Sans Mono Bold', 'Liberation Mono Bold', 'Courier New Bold', 'CourierNewPS-BoldMT']]
]

function fontFaces(){
    return FONT_FACES.map(([family, weight, locals]) =>
        `@font-face { font-family: '${family}'; font-weight: ${weight}; src: ${locals.map(name => `local('${name}')`).join(', ')}; }`).join('\n')
}

function escapeHtml(text){
    return String(text).replace(/[&<>"']/g, c => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;' })[c])
}

// Shown until the application takes the page: on a slow connection its script needs a minute and more. Without a text, the
// language of the user is not known yet; only a script that did not arrive is told, with a link that loads the page again
const START_STYLE = `#jqml-start { position: fixed; inset: 0; display: flex; align-items: center; justify-content: center; font: 14px 'Segoe UI', sans-serif; color: #616161; }
#jqml-start i { width: 32px; height: 32px; box-sizing: border-box; border: 3px solid #c8c8c8; border-top-color: #0066cc; border-radius: 50%; animation: jqml-start 1s linear infinite; }
#jqml-start p, #jqml-start.failed i { display: none; }
#jqml-start.failed p { display: block; }
@keyframes jqml-start { to { transform: rotate(360deg); } }`
const START_ITEM = '<div id="jqml-start" role="progressbar"><i></i><p role="alert">The application could not be loaded. <a href="">Try again</a></p></div>'
const START_FAILED = `onerror="document.getElementById('jqml-start').className = 'failed'"`

function html(options){
    const shared = options.sharedRuntime ? '<script src="' + sharedName(fullRuntime()) + '" defer ' + START_FAILED + '></script>\n' : ''
    let icon = options.icon ? `<link rel="icon" href="${options.icon}">` : ''
    return `<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width, initial-scale=1.0">
<title>${escapeHtml(options.title || options.name)}</title>
${icon}
<style>
${fontFaces()}
${START_STYLE}
</style>
${shared}<script src="${options.name}.js" defer ${START_FAILED}></script>
</head>
<body>${START_ITEM}</body>
</html>
`
}

// Escapes chars above Latin-1 so the browser keeps the script one byte per char
function escapeNonLatin1(code){
    return code.replace(/[Ā-￿]/g, ch => '\\u' + ch.charCodeAt(0).toString(16).padStart(4, '0'))
}

function compile(options){
    if(options.sharedRuntime && options.compact) throw new Error('Choose either --shared-runtime or --compact')
    if(options.output) fs.mkdirSync(path.resolve(options.output), { recursive: true })
    if(options.mode === 'html'){
        fs.writeFileSync(path.resolve(options.output, options.name + '.html'), html(options))
        return
    }

    qrcDirs.clear()
    let entry = path.resolve(options.entry)
    let cache = options.cache && new (require('./buildCache').BuildCache)(options.cache, entry)
    let files = collectFiles(entry, options.config, cache)
    if(cache) cache.save()
    let entryFile = [...files.values()].find(file => path.normalize(file.fileName).toLowerCase() === path.normalize(entry).toLowerCase())
    let contextProperties = options.config && fs.existsSync(options.config) ? loadContextProperties(options.config) : {}
    files.$contextNames = new Set(Object.keys(contextProperties))
    for(let [name, [module, type]] of Object.entries(contextProperties)){
        if(!files.$modules.has(module) || !files.$modules.get(module).has(type)) throw new Error('contextProperties of ' + options.config + ': ' + name + ': ' + module + ' has no type ' + type)
    }
    let codegen = new Codegen(files, entryFile)
    let code = codegen.generate()
    code += require('./shaders').shaders(files)
    // Ship literal sibling worker scripts with the QML bundle. Dynamic URLs
    // and modules importing other files are resolved by the browser.
    const workers = new Map()
    for(let file of files.values()){
        for(let element of file.elements){
            if(element.type !== 'WorkerScript') continue
            const source = element.assigns.find(a => a.name === 'source')
            if(!source || !source.raw) continue
            const match = /^\s*['"]([\w./-]+\.m?js)['"]\s*;?\s*$/.exec(source.raw)
            if(!match || match[1].startsWith('/') || match[1].split('/').includes('..')) continue
            const script = path.resolve(path.dirname(file.fileName), match[1])
            if(!fs.existsSync(script)) continue
            const body = fs.readFileSync(script, 'utf8')
            if(/\bimport\s*(?:\(|['"{*]|[\w$])|\bimportScripts\s*\(/.test(body)) continue
            const key = path.posix.join(path.posix.dirname(file.url || ''), match[1])
            workers.set(key, body)
        }
    }
    for(let [key, body] of workers){
        code += '\nJQ.types.WorkerScript.$scripts.set(' + JSON.stringify(key) + ',' + JSON.stringify(body) + ');'
    }
    // the translations of the translation_dir of the config and its includes, in the bundle (compiler/translations.js)
    let translations = options.config && fs.existsSync(options.config)
        ? loadTranslations([...new Set([...loadTranslationDirs(options.config), ...(options.translations || []).map(dir => path.resolve(dir))])], (message) => codegen.warnings.push(options.config + ': warning: ' + message))
        : { catalogs: {} }
    for(let warning of codegen.warnings) console.log(warning)

    // the icons of the icon theme: name -> { scale: url relative to the page } (QIconLoader: the directories of index.theme)
    let iconTheme = null
    if(options.config && fs.existsSync(options.config)){
        let theme = loadIconTheme(options.config)
        if(theme) iconTheme = { name: theme.name, icons: themeIcons(theme) }
    }
    let bootstrap = `
window.addEventListener('load', () => {
    // resource root (-r): the page path up to and including it, as the current runtime sets rootPath
    const base = ${JSON.stringify(options.root || '/')}
    JQ.rootPath = location.pathname.indexOf(base) >= 0 ? location.origin + location.pathname.slice(0, location.pathname.indexOf(base) + base.length) : base
    // the window's contentItem, sized to the viewport; the root object is its child (QQuickView)
    const content = new JQ.types.Item(null)
    const fit = () => JQ.batch(() => {
        content.width = window.innerWidth
        content.height = window.innerHeight
    })
    fit()
    window.addEventListener('resize', fit)
    window.document?.getElementById('jqml-start')?.remove()
    content.$mount(document.body)
    ${iconTheme ? 'JQ.iconTheme = ' + JSON.stringify(iconTheme) : ''}
    ${Object.entries(contextProperties).map(([name, [module, type]]) => 'JQ.setContextProperty(' + [name, module, type].map(text => JSON.stringify(text)).join(',') + ')').join('\n    ')}
    // a top-level Window made later (createObject(null)) is shown in it too
    JQ.types.Window.$pageContent = content
    const test = JQ.publishTestApi(content)
    const root = JQ.create(() => new (${entryFile.typeRef.ref}$())(content))
    window.__root = root
    test.markStarted()
})`
    // Qt.createQmlObject compiles QML in the browser: the compiler joins the bundle only when an application uses it
    let usesQmlCompiler = [...files.values()].some(file => file.createsQmlObjects)
        || [...codegen.scripts.keys()].some(fileName => fs.existsSync(fileName) && fs.readFileSync(fileName, 'utf8').includes('createQmlObject'))
    let qmlCompiler = usesQmlCompiler ? fs.readFileSync(path.resolve(__dirname, '../dist/qmlcompiler.js'), 'utf8') + '\n' : ''
    let application = ';(function(){\n' + translationsCode(translations.catalogs) + '\n' + code + '\n' + bootstrap + '\n})();\n'
    // --minify: the names of the code are shortened and the spaces dropped; the names of functions and classes stay, the
    // runtime reads them (Qt.createComponent of a lazy type, the messages of errors)
    if(options.minify){
        let uglify = require('uglify-js')
        let options = { compress: false, mangle: { keep_fnames: true }, output: { ascii_only: true } }
        let build = () => {
            let result = process.env.JQML_UGLIFY_ORIGINAL ? uglify.minify(application, options) : require('./uglifyScope').minify(uglify, application, options)
            if(result.error) throw result.error
            return result.code + '\n'
        }
        application = cache ? cache.minify(application, options, build) : build()
    }
    let runtime = options.compact && !usesQmlCompiler ? compactRuntime(files, code, cache) : fullRuntime()
    if(options.sharedRuntime){
        fs.writeFileSync(path.resolve(options.output, sharedName(runtime)), escapeNonLatin1(runtime))
        runtime = ''
    }
    let output = runtime + '\n' + qmlCompiler + application
    fs.writeFileSync(path.resolve(options.output, options.name + '.js'), escapeNonLatin1(output))
    return { warnings: codegen.warnings }
}

module.exports = { compile, listQmlFiles }
