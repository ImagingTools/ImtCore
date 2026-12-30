const path = require('node:path')
const source = path.resolve(__dirname, '..')
module.exports = {
    mode: 'production',
    entry: path.join(source, 'compiler/runtime.js'),
    output: { path: path.join(source, 'dist'), filename: 'qmlcompiler.js' },
    externals: { '../Runtime': 'JQ' },
    resolve: { alias: { 'uglify-js$': path.join(source, 'compiler/uglify-browser.js') }, fallback: { fs: false, path: false } },
    module: { rules: [{ test: /uglify-js[\\/]lib[\\/].*\.js$/, type: 'asset/source' }] },
    performance: { hints: false },
}
