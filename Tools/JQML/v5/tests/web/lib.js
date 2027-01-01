// Browser tests: a QML document compiled with dist/core.js into a page (as the compiler makes it for an application) and
// opened in Chromium through Playwright. Playwright is found as the package "playwright" (npm install in v5) or in the
// directory JQML_PLAYWRIGHT names; without it the tests are skipped.
const fs = require('fs')
const os = require('os')
const path = require('path')

const V5 = path.resolve(__dirname, '../..')

function playwright(){
    let candidates = []
    if(process.env.JQML_PLAYWRIGHT) candidates.push(process.env.JQML_PLAYWRIGHT)
    candidates.push('playwright')
    for(let candidate of candidates){
        try {
            return require(candidate)
        } catch(e){
            // the next one
        }
    }
    if(process.env.JQML_REQUIRE_PLAYWRIGHT === '1') throw new Error('Playwright required: set JQML_PLAYWRIGHT or install playwright')
    return null
}

// the QML files { 'Main.qml': text } as a page: { dir, url, dispose() }
function compilePage(documents){
    const { compile } = require(path.join(V5, 'compiler/index'))
    let root = fs.mkdtempSync(path.join(os.tmpdir(), 'jqml-web-'))
    for(let [name, text] of Object.entries(documents)){
        let file = path.join(root, 'app', name)
        fs.mkdirSync(path.dirname(file), { recursive: true })
        fs.writeFileSync(file, text)
    }
    let output = path.join(root, 'out')
    let result = compile({ mode: 'js', entry: path.join(root, 'app', 'Main.qml'), output, name: 'index', config: documents['test.json'] ? path.join(root, 'app', 'test.json') : undefined })
    if(result.warnings.length) throw new Error(result.warnings.join('\n'))
    compile({ mode: 'html', output, name: 'index' })
    for(let [name, data] of Object.entries(documents)){
        if(!/\.(svg|png|jpe?g|gif|webp|ico|bmp|ttf|otf|woff2?)$/i.test(name)) continue
        let destination = path.join(output, name)
        fs.mkdirSync(path.dirname(destination), { recursive: true })
        fs.writeFileSync(destination, data)
    }
    return { dir: output, url: 'file://' + path.join(output, 'index.html'), dispose: () => fs.rmSync(root, { recursive: true, force: true }) }
}

// a browser for the tests of a file: open(qml) gives a page with the application mounted (window.__root)
async function browser(){
    let pw = playwright()
    if(!pw) return null
    let instance = await pw.chromium.launch()
    let pages = []
    return {
        async open(qml, options = {}){
            let compiled = compilePage({ ...options.files, 'Main.qml': qml })
            let context = await instance.newContext({ viewport: options.viewport || { width: 800, height: 600 }, deviceScaleFactor: 1, ...(options.mobile ? { isMobile: true, hasTouch: true } : {}), ...(options.locale ? { locale: options.locale } : {}), ...(options.userAgent ? { userAgent: options.userAgent } : {}) })
            if(options.clipboard) await context.grantPermissions(['clipboard-read', 'clipboard-write'])
            let page = await context.newPage()
            let errors = []
            page.on('pageerror', (e) => errors.push(String(e)))
            page.on('console', (m) => { if(m.type() === 'error') errors.push(m.text()) })
            // Chromium checks the origin of password fields. Serve the fixture on a secure
            // origin intercepted in memory, without a network listener.
            if(options.secureOrigin){
                const origin = 'https://jqml.test/'
                for(const name of ['index.html', 'index.js']){
                    await page.route(origin + name, route => route.fulfill({ path: path.join(compiled.dir, name) }))
                }
                await page.goto(origin + 'index.html')
            } else await page.goto(compiled.url)
            await page.waitForFunction(() => window.__root)
            pages.push({ context, compiled })
            page.errors = errors
            return page
        },
        async close(){
            for(let p of pages){
                await p.context.close()
                p.compiled.dispose()
            }
            await instance.close()
        },
    }
}

module.exports = { browser, playwright, compilePage }
