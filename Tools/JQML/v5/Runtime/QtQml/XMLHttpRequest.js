// XMLHttpRequest of QML documents (QQmlXMLHttpRequest) on that of the browser:
// - a file: url is a local file. A page has no file system: PUT gives the file to the user as a download, GET reads an
//   empty file. Such a request is answered at once, as a synchronous one of Qt;
// - the changes a reply makes are one update, as those of any event;
// - XMLHttpRequest.QMLAuthToken, set by the application, goes with every request that was not given a token of its own.
const engine = require('../Core/engine')

const TOKEN_HEADER = 'x-authentication-token'

// the characters of a string are bytes (a QByteArray in JavaScript)
function bytesOf(data){
    if(data === undefined || data === null) return new Uint8Array(0)
    return typeof data === 'string' ? Uint8Array.from(data, ch => ch.charCodeAt(0) & 0xff) : data
}

function download(url, data){
    let source = URL.createObjectURL(new Blob([bytesOf(data)]))
    let link = document.createElement('a')
    link.href = source
    link.download = String(url).split(/[\\/]/).pop()
    link.click()
    setTimeout(() => URL.revokeObjectURL(source), 0)
}

function install(Request){
    if(!Request || Request.prototype.$qml) return
    let { open, send, setRequestHeader } = Request.prototype
    Request.prototype.$qml = true

    Request.prototype.open = function(method, url, ...rest){
        this.$file = /^file:/i.test(String(url)) ? { method: String(method).toUpperCase(), url: String(url) } : null
        this.$hasToken = false
        if(!this.$file) return open.call(this, method, url, ...rest)
    }

    Request.prototype.setRequestHeader = function(name, value){
        if(String(name).toLowerCase() === TOKEN_HEADER) this.$hasToken = true
        if(!this.$file) return setRequestHeader.call(this, name, value)
    }

    Request.prototype.send = function(data){
        if(this.$file){
            if(this.$file.method === 'PUT') download(this.$file.url, data)
            for(let [name, value] of [['readyState', 4], ['status', 200], ['responseText', '']]) Object.defineProperty(this, name, { value, configurable: true })
            if(typeof this.onreadystatechange === 'function') this.onreadystatechange()
            return
        }
        if(Request.QMLAuthToken && !this.$hasToken) setRequestHeader.call(this, TOKEN_HEADER, Request.QMLAuthToken)
        let handler = this.onreadystatechange
        if(typeof handler === 'function'){
            this.onreadystatechange = function(...args){
                if(!engine.isStopped()) return engine.batch(() => handler.apply(this, args))
            }
        }
        return send.call(this, data)
    }
}

module.exports = { install }
