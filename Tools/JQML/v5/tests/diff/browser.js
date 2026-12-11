// Browser execution for differential cases that require Canvas, images, or real font metrics.
// JQML_PLAYWRIGHT selects an external Playwright installation.
const fs = require('fs')
const path = require('path')
const http = require('http')
const { compilePage, playwright } = require('../web/lib')

module.exports = async function browserLines(documents){
    const pw = playwright()
    if(!pw) throw new Error('DIFF_BROWSER requires Playwright (set JQML_PLAYWRIGHT)')
    const compiled = compilePage(documents)
    let browser
    const server = http.createServer((request, response) => {
        let pathname = decodeURIComponent(new URL(request.url, 'http://localhost').pathname)
        let file = path.resolve(compiled.dir, '.' + pathname)
        if(!file.startsWith(compiled.dir + path.sep)){
            response.writeHead(403).end()
            return
        }
        try {
            let types = { '.html': 'text/html', '.js': 'application/javascript', '.css': 'text/css', '.svg': 'image/svg+xml', '.png': 'image/png', '.jpg': 'image/jpeg' }
            response.setHeader('Content-Type', types[path.extname(file)] || 'application/octet-stream')
            response.end(fs.readFileSync(file))
        } catch(error) {
            response.writeHead(404).end()
        }
    })
    try {
        browser = await pw.chromium.launch()
        const page = await browser.newPage()
        const errors = []
        page.on('pageerror', error => errors.push(String(error)))
        page.on('console', message => { if(message.type() === 'error' && message.text().startsWith('JQML:')) errors.push(message.text()) })
        await page.addInitScript(() => {
            window.__diffLines = []
            console.log = (...args) => window.__diffLines.push(args.map(value => String(value)).join(' '))
        })
        await new Promise(resolve => server.listen(0, '127.0.0.1', resolve))
        await page.goto('http://127.0.0.1:' + server.address().port + '/index.html')
        await page.waitForFunction(() => window.__jqmlQuit, { timeout: 30000 })
        if(errors.length) throw new Error(errors.join('\n'))
        return await page.evaluate(() => window.__diffLines)
    } finally {
        if(browser) await browser.close()
        if(server.listening) await new Promise(resolve => server.close(resolve))
        compiled.dispose()
    }
}
