// Builds dist/core.js, the runtime the compiler puts first in every bundle, from the sources of Runtime/:
//   node compiler/buildcore.js        (npm run build)
// The modules bundled (compiler/runtimeBundle.js), minified by uglify-js (compress, mangle). The same sources give the
// same file. Tools/JQML/v5 is where v5 is developed: change Runtime/, build, commit dist/core.js with it.
const fs = require('fs')
const path = require('path')
const uglify = require('uglify-js')
const { sourcesBundle } = require('./runtimeBundle')

// Fold reads of engine flags, Item property indices and Qt enum values in runtime modules only.
// Resolve the imported binding so local names and string literals are untouched.
// The public objects remain available to dynamic QML and the generated code.
function foldConstants(source){
    const imports = { engine: require('../Runtime/Core/engine'), QtEnums: require('../Runtime/Qt/enums') }
    const { Item } = require('../Runtime/QtQuick/Item')
    const tree = uglify.parse(source)
    tree.figure_out_scope()
    const constants = new Map()
    tree.walk(new uglify.TreeWalker(node => {
        if(!(node instanceof uglify.AST_VarDef) || !(node.value instanceof uglify.AST_Call) || node.value.expression.name !== '__req') return
        if(node.name instanceof uglify.AST_SymbolConst && Object.hasOwn(imports, node.name.name)){
            constants.set(node.name.definition(), imports[node.name.name])
        } else if(node.name instanceof uglify.AST_DestructuredObject){
            for(const prop of node.name.properties){
                if(prop.key === 'Item' && prop.value instanceof uglify.AST_SymbolConst) constants.set(prop.value.definition(), Item)
            }
        }
    }))
    return tree.transform(new uglify.TreeTransformer(node => {
        if(!(node instanceof uglify.AST_Dot) || !(node.expression instanceof uglify.AST_SymbolRef)) return
        const target = constants.get(node.expression.definition())
        if(target === Item && !/^[A-Z_]+$/.test(node.property)) return
        const value = target?.[node.property]
        if(Number.isSafeInteger(value) && value >= 0) return new uglify.AST_Number({ value })
    }))
}

function buildCore(source = sourcesBundle()){
    let result = uglify.minify(foldConstants(source), { compress: { passes: 2, inline: false }, mangle: true })
    if(result.error) throw result.error
    return result.code + '\n'
}

if(require.main === module){
    let file = path.resolve(__dirname, '../dist/core.js')
    let code = buildCore()
    fs.writeFileSync(file, code)
    console.log('dist/core.js: ' + code.length + ' bytes')
}

module.exports = { buildCore }
