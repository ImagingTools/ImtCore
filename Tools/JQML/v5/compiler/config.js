// Compiler config: { dirs: [...], includes: [...], translation_dir: "..." }, ${ENV} substitution, includes merged recursively.
// typeDirs: module dirs too, of the types that the C++ of the application registers on the desktop (qmlRegisterType);
// contextProperties: { name: "module/Type" }, the objects it sets in the root context (setContextProperty).
// Same rules as loadCompilerConfig of compiler/compiler.js.
const fs = require('fs')
const path = require('path')

function envFill(source, env){
    if(source.indexOf('${') < 0) return source
    let result = source
    for(let key of Object.keys(env).sort((a, b) => b.length - a.length)){
        let token = '${' + key + '}'
        if(result.indexOf(token) >= 0) result = result.split(token).join(String(env[key]).replace(/\\/g, '\\\\').trim())
    }
    return result
}

function envFillPath(filePath, env){
    let result = String(filePath || '')
    if(result.indexOf('${') < 0) return result
    for(let key of Object.keys(env).sort((a, b) => b.length - a.length)){
        if(env[key] == null) continue
        let token = '${' + key + '}'
        if(result.indexOf(token) >= 0) result = result.split(token).join(String(env[key]).trim())
    }
    return result
}

function isAbsolutePath(filePath){
    return !!filePath && (path.isAbsolute(filePath) || /^[A-Za-z]:[\\/]/.test(filePath) || filePath.slice(0, 2) === '\\\\')
}

function resolveRef(baseDir, filePath, env){
    let filled = envFillPath(filePath, env)
    if(isAbsolutePath(filled) || filled.indexOf('${') >= 0) return path.normalize(filled)
    return path.resolve(baseDir, filled)
}

// Returns absolute module dirs: those of included configs first, like the old compiler; dirs.types: the typeDirs of them
function loadConfig(configPath, env = process.env){
    let read = (file) => JSON.parse(envFill(fs.readFileSync(file, 'utf8'), env))
    let types = new Set()
    let collect = (config, baseDir) => {
        let dirs = []
        for(let include of config.includes || []){
            let includePath = resolveRef(baseDir, include, env)
            dirs.unshift(...collect(read(includePath), path.dirname(includePath)))
        }
        for(let dir of config.dirs || []) dirs.push(resolveRef(baseDir, dir, env))
        for(let dir of config.typeDirs || []){
            dirs.push(resolveRef(baseDir, dir, env))
            types.add(dirs[dirs.length - 1])
        }
        return dirs
    }
    return Object.assign(collect(read(configPath), path.dirname(path.resolve(configPath))), { types })
}

// The folders of the translations (.ts) of a config and of its includes, as loadCompilerConfig of v4 gives them:
// "translation_dir" with ${ENV}, a relative one from the folder of its own config, the folders of the includes first
// (an include after its own includes), the config's own last
function loadTranslationDirs(configPath, env = process.env){
    let read = (file) => JSON.parse(envFill(fs.readFileSync(file, 'utf8'), env))
    let dirs = []
    let add = (config, baseDir) => {
        if(typeof config.translation_dir === 'string' && config.translation_dir.trim()) dirs.push(resolveRef(baseDir, config.translation_dir, env))
    }
    let collect = (config, baseDir) => {
        for(let include of config.includes || []){
            let includePath = resolveRef(baseDir, include, env)
            let included = read(includePath)
            collect(included, path.dirname(includePath))
            add(included, path.dirname(includePath))
        }
    }
    let configDir = path.dirname(path.resolve(configPath))
    let config = read(configPath)
    collect(config, configDir)
    add(config, configDir)
    return dirs
}

// The icon theme of the application (QIcon::setThemeName of a main.cpp): { name, paths } from "iconTheme" and
// "iconThemePaths" (the folders with <name>/index.theme, like QIcon::themeSearchPaths); null without one
function loadIconTheme(configPath, env = process.env){
    let config = JSON.parse(envFill(fs.readFileSync(configPath, 'utf8'), env))
    if(!config.iconTheme) return null
    let baseDir = path.dirname(path.resolve(configPath))
    return { name: config.iconTheme, paths: (config.iconThemePaths || ['icons']).map(dir => resolveRef(baseDir, dir, env)) }
}

// { name: [module, type] } of a config and of its includes, its own names last
function loadContextProperties(configPath, env = process.env){
    let config = JSON.parse(envFill(fs.readFileSync(configPath, 'utf8'), env))
    let properties = {}
    for(let include of config.includes || []) Object.assign(properties, loadContextProperties(resolveRef(path.dirname(path.resolve(configPath)), include, env), env))
    for(let [name, type] of Object.entries(config.contextProperties || {})) properties[name] = String(type).split('/')
    return properties
}

module.exports = { loadConfig, loadIconTheme, loadTranslationDirs, loadContextProperties }
