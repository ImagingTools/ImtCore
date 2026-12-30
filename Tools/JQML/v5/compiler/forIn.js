// `for(let key in object)` of QML JavaScript: a QML object gives the names of its properties, signals and methods
// (JQ.forIn, Runtime/Core/type.js keysOfClass), any other value its own keys
const U = require('uglify-js')

const FOR_IN = U.parse('JQ.forIn').body[0].body

function forIn(ast){
    return ast.transform(new U.TreeTransformer(null, function(node){
        // the keys of an object literal or of an array are its own
        if(!(node instanceof U.AST_ForIn) || node.object instanceof U.AST_Object || node.object instanceof U.AST_Array) return undefined
        node.object = new U.AST_Call({ start: node.object.start, end: node.object.end, expression: FOR_IN.clone(true), args: [node.object] })
        return node
    }))
}

module.exports = { forIn }
