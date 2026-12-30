// Dense model arrays. Never pass a row per argument: the VM limits argument counts.
function insertRange(array, index, items){
    if(!items.length) return
    if(items.length <= 256){
        array.splice(index, 0, ...items)
        return
    }
    const length = array.length
    index = Math.trunc(index) || 0
    index = index < 0 ? Math.max(0, length + index) : Math.min(index, length)
    array.length = length + items.length
    for(let i = length - 1; i >= index; i--) array[i + items.length] = array[i]
    for(let i = 0; i < items.length; i++) array[index + i] = items[i]
}

// Destination is relative to the remaining rows. Buffer only the smaller side of the rotation.
function moveRange(array, from, to, count){
    if(!Number.isInteger(from) || !Number.isInteger(to) || !Number.isInteger(count)
        || Math.min(from, to, count) < 0 || Math.max(from, to) + count > array.length){
        const moved = array.splice(from, count)
        insertRange(array, to, moved)
        return moved.length
    }
    if(from === to || !count) return count
    const start = Math.min(from, to)
    const end = Math.max(from, to) + count
    const middle = from < to ? from + count : from
    const left = middle - start
    const right = end - middle
    if(left <= right){
        const buffer = array.slice(start, middle)
        for(let i = 0; i < right; i++) array[start + i] = array[middle + i]
        for(let i = 0; i < left; i++) array[start + right + i] = buffer[i]
    } else {
        const buffer = array.slice(middle, end)
        for(let i = left - 1; i >= 0; i--) array[start + right + i] = array[start + i]
        for(let i = 0; i < right; i++) array[start + i] = buffer[i]
    }
    return count
}

module.exports = { insertRange, moveRange }
