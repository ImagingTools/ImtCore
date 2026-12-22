// Value kinds of QML properties: default value and coercion on write.
// Coercion rules are the ones of the current runtime (QtQml/Int.js, Real.js, Bool.js, String.js).

const { QPointF, QSizeF, QRectF } = require('./ValueTypes')

function geometryKind(Class, fields){
    return {
        initial: undefined,
        create: () => new Class(),
        coerce(value){
            if(value === null) return new Class()
            if(typeof value === 'string'){
                let parts = value.split(/[x,]/)
                if(parts.length === fields.length && parts.every(part => part.trim() && Number.isFinite(Number(part)))) return new Class(...parts.map(Number))
            } else if(value && typeof value === 'object'){
                return new Class(...fields.map(field => value[field] === undefined ? undefined : Number(value[field])))
            }
            throw 'Cannot assign value to ' + Class.name
        },
    }
}

const kinds = {
    point: geometryKind(QPointF, ['x', 'y']),
    size: geometryKind(QSizeF, ['width', 'height']),
    rect: geometryKind(QRectF, ['x', 'y', 'width', 'height']),
    // list<T> of a QML document (QQmlListProperty of QQmlVMEMetaObject): an empty list until set; an array is copied,
    // one object is a list of it
    list: {
        initial: null,
        coerce(value){
            if(value === undefined || value === null) return []
            if(Array.isArray(value)) return value.slice()
            if(typeof value === 'object' && typeof value.length === 'number' && typeof value !== 'string') return Array.from(value)
            return [value]
        },
    },
    // QQmlScriptString: { fn, scope } made by the compiler, run on demand
    script: {
        initial: null,
        coerce: (value) => value,
    },
    int: {
        initial: 0,
        coerce(value){
            if(value === undefined) throw 'Cannot assign [undefined] to int'
            if(value === null) throw 'Cannot assign std::nullptr_t to int'
            if(typeof value === 'number'){
                // The common case is already an int. Return the original number
                // to preserve -0 and leave larger values to the existing conversion.
                if((value | 0) === value) return value
                if(value !== value || value === Infinity || value === -Infinity) return -2147483648
                return Math.trunc(value)
            }
            if(value === true) return 1
            if(value === false) return 0
            if(typeof value === 'string'){
                let number = Number.parseInt(value)
                if(number !== number) throw 'Cannot assign QString to int'
                return number
            }
            throw 'Cannot assign QJSValue to int'
        },
    },
    real: {
        initial: 0,
        coerce(value){
            if(typeof value === 'number') return value
            if(value === undefined) throw 'Cannot assign [undefined] to double'
            if(value === null || value === false || value === '') return 0
            if(value === true) return 1
            if(typeof value === 'string'){
                let number = Number.parseFloat(value)
                if(number === Infinity || number === -Infinity) throw 'Cannot assign QString to double'
                return number
            }
            throw 'Cannot assign QJSValue to double'
        },
    },
    bool: {
        initial: false,
        coerce(value){
            if(value === undefined) throw 'Cannot assign [undefined] to Bool'
            return !!value
        },
    },
    string: {
        initial: '',
        coerce(value){
            if(typeof value === 'string') return value
            if(value === undefined) throw 'Cannot assign [undefined] to String'
            if(value === null) return ''
            if(typeof value === 'number'){
                if(value !== value) return 'nan'
                if(value === Infinity) return 'inf'
                if(value === -Infinity) return '-inf'
                return String(value)
            }
            if(typeof value === 'boolean') return String(value)
            throw 'Cannot assign JSValue to String'
        },
    },
    color: {
        initial: '#000000',
        coerce: require('./color').coerceColor,
    },
    var: {
        initial: undefined,
        coerce: null,
    },
    // holds a Component; the compiler wraps an element assigned to it instead of creating it
    component: {
        initial: null,
        coerce: null,
    },
}

module.exports = kinds
