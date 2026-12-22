// The translations of a bundle: the .ts files of the translation_dir of the config (compiler/config.js
// loadTranslationDirs) read with parseTs of the runtime, as the page read them before (contexts, disambiguation, numerus
// forms, ids; untranslated, obsolete and vanished messages left out, as lrelease does). A catalog is kept by the name of its
// file without .ts ("ImtCore_ru_RU"), the name WebContext looks for (<application>_<language>); files of the same name in
// several folders are merged in the order of the folders, a later message wins.
const fs = require('fs')
const path = require('path')
const Translations = require('../Runtime/Core/Translations')

// { catalogs: { name: data of the catalog }, files }; a folder that is not there is a warning, not an error
function loadTranslations(dirs, warn){
    let catalogs = new Map()
    let files = 0
    for(let dir of dirs){
        if(!dir || dir.indexOf('${') >= 0){
            warn('translation_dir is not resolved: ' + dir)
            continue
        }
        if(!fs.existsSync(dir) || !fs.statSync(dir).isDirectory()){
            warn('translation_dir is not found: ' + dir)
            continue
        }
        for(let name of fs.readdirSync(dir).filter((n) => n.length > 3 && n.endsWith('.ts')).sort()){
            let file = path.join(dir, name)
            if(!fs.statSync(file).isFile()) continue
            let key = name.slice(0, -3)
            if(!catalogs.has(key)) catalogs.set(key, Translations.emptyCatalog())
            Translations.parseTs(fs.readFileSync(file, 'utf8'), catalogs.get(key))
            files++
        }
    }
    let data = {}
    for(let [key, catalog] of catalogs) data[key] = Translations.toData(catalog)
    return { catalogs: data, files }
}

// the statement of the bundle that gives the catalogs to the runtime, '' without any
function translationsCode(catalogs){
    return Object.keys(catalogs).length ? 'JQ.addTranslations(' + JSON.stringify(catalogs) + ');' : ''
}

module.exports = { loadTranslations, translationsCode }
