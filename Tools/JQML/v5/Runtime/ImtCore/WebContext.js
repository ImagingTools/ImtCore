// The web counterpart of CClientUserContextComp, the root context property "context" (core/JQApplication.js):
// appName, language, application, location; the translations are the catalogs <application>_<language> that the bundle
// embeds (the translation_dir of the config)
const engine = require('../Core/engine')
const { QtObject } = require('../Core/QtObject')
const { defineType } = require('../Core/type')
const Translations = require('../Core/Translations')

class WebContext extends QtObject {
    constructor(){
        super(null)
        this.$languages = {}
        this.$dict = null
        if(typeof window !== 'undefined') this.$v[WebContext.LOCATION] = window.location
    }

    // qsTr bindings are evaluated again when the translations change (QQmlEngine::retranslate)
    translate(sourceText){
        return this.translateIn(null, sourceText)
    }

    translateIn(context, sourceText, disambiguation, n){
        engine.track(this, WebContext.SIGNAL_translationsChanged)
        return Translations.translate(this.$dict, context, sourceText, disambiguation, n)
    }

    translateId(id, n){
        engine.track(this, WebContext.SIGNAL_translationsChanged)
        return Translations.translateId(this.$dict, id, n)
    }

    // The catalogs of the language for every prefix of application (<prefix>_<language>), merged in that order. They are
    // in the bundle (the translation_dir of the config, compiler/translations.js): the language is there at once. A prefix
    // that the bundle has no catalog of in any language (a product whose config has no translation_dir yet) is loaded
    // from ../Translations/ in the background, and its texts follow when it is there.
    $loadLanguage(){
        let language = this.$v[WebContext.LANGUAGE]
        if(!language) return
        if(this.$languages[language]){
            this.$useLanguage(language)
            return
        }
        let application = this.$v[WebContext.APPLICATION]
        let prefixes = typeof application === 'string' ? [application] : Array.isArray(application) ? application : []
        let fileName = (prefix) => prefix ? prefix + '_' + language : language
        let catalog = Translations.emptyCatalog()
        let missing = []
        for(let prefix of prefixes){
            if(!Translations.mergeEmbedded(catalog, fileName(prefix)) && !Translations.embedsPrefix(prefix)) missing.push(prefix)
        }
        if(!catalog.language) catalog.language = language
        this.$languages[language] = catalog
        this.$useLanguage(language)
        if(!missing.length || typeof fetch === 'undefined') return
        let load = (prefix) => fetch('../Translations/' + fileName(prefix) + '.ts')
            .then(response => response.ok ? response.text() : '')
            .catch(() => '')
        Promise.all(missing.map(load)).then(texts => {
            if(this.$languages[language] !== catalog) return
            let loaded = false
            for(let text of texts){
                if(!text) continue
                Translations.parseTs(text, catalog)
                loaded = true
            }
            if(loaded && this.$dict === catalog) engine.batch(() => engine.emit(this, WebContext.SIGNAL_translationsChanged))
        })
    }

    $useLanguage(language){
        if(this.$dict === this.$languages[language]) return
        this.$dict = this.$languages[language]
        engine.batch(() => engine.emit(this, WebContext.SIGNAL_translationsChanged))
    }

    $write(id, value){
        if(id === WebContext.LANGUAGE){
            let old = this.$v[id]
            if(old === value) return
            this.$v[id] = value
            this.$loadLanguage()
            engine.emit(this, WebContext.SIGNAL_languageChanged, old, value)
            return
        }
        super.$write(id, value)
        // other prefixes: the catalogs of the language are made again
        if(id === WebContext.APPLICATION){
            this.$languages = {}
            this.$loadLanguage()
        }
    }
}

defineType(WebContext, {
    props: {
        appName: 'string',
        language: 'string',
        application: { kind: 'var', initial: [] },
        location: 'var',
    },
    signals: ['translationsChanged'],
})

module.exports = { WebContext }
