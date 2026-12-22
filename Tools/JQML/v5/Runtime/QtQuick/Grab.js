const engine = require('../Core/engine')

// Serialize a snapshot of the painted subtree with its computed styles. A
// foreignObject in a data URL can be rasterized by Chromium without DOM access
// from the image. External resources are subject to browser origin restrictions.
function snapshot(node){
    const copy = node.tagName === 'CANVAS' ? document.createElement('img') : node.cloneNode(false)
    if(node.tagName === 'CANVAS') copy.src = node.toDataURL()
    if(node.tagName === 'INPUT') copy.value = node.value
    const style = getComputedStyle(node)
    for(let property of style) copy.style.setProperty(property, style.getPropertyValue(property))
    for(let child of node.childNodes){
        if(child.nodeType === 1) copy.appendChild(snapshot(child))
        else if(child.nodeType === 3) copy.appendChild(child.cloneNode())
    }
    return copy
}

function grabToImage(item, callback, size){
    if(!item.$dom || typeof callback !== 'function' || !(item.width > 0 && item.height > 0)) return false
    const width = Math.round(size ? size.width : item.width)
    const height = Math.round(size ? size.height : item.height)
    if(!(width > 0 && height > 0) || !Number.isFinite(width * height)) return false
    requestAnimationFrame(() => {
        if(!item.$dom || item.$f & engine.DESTROYED) return
        const send = result => engine.batch(() => callback(result))
        const image = new Image()
        image.onerror = () => send(null)
        image.onload = () => {
            const canvas = document.createElement('canvas')
            canvas.width = width
            canvas.height = height
            let url
            try {
                canvas.getContext('2d').drawImage(image, 0, 0)
                url = canvas.toDataURL()
            } catch(error){
                console.warn('grabToImage: ' + error.message)
                send(null)
                return
            }
            send({ image: canvas, url, saveToFile(name){
                const link = document.createElement('a')
                link.href = url
                link.download = String(name).split('/').pop()
                link.click()
                return true
            } })
        }
        try {
            const copy = snapshot(item.$dom)
            copy.style.transform = 'none'
            copy.style.left = copy.style.top = '0'
            const html = new XMLSerializer().serializeToString(copy)
            const svg = '<svg xmlns="http://www.w3.org/2000/svg" width="' + width + '" height="' + height +
                '" viewBox="0 0 ' + item.width + ' ' + item.height + '" preserveAspectRatio="none">' +
                '<foreignObject width="100%" height="100%">' + html + '</foreignObject></svg>'
            image.src = 'data:image/svg+xml;charset=utf-8,' + encodeURIComponent(svg)
        } catch(error){
            console.warn('grabToImage: ' + error.message)
            send(null)
        }
    })
    return true
}

module.exports = { grabToImage }
