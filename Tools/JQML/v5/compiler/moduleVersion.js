// QML imports select the newest registered minor of their major, bounded by an explicitly requested minor.
// Omitting the version selects the newest major too. Equal versions retain the registration path precedence.
function selectVersion(candidates, requested, versionOf){
    let required = requested === undefined ? null : String(requested).split('.').map(Number)
    let selected = null, best = null
    for(let candidate of candidates){
        let declared = versionOf(candidate)
        if(declared === undefined) continue
        for(let registration of Array.isArray(declared) ? declared : [declared]){
            let version = String(registration).split('.').map(Number)
            let major = version[0], minor = version[1] || 0
            if(required && (major !== required[0] || required.length > 1 && minor > required[1])) continue
            if(best && (major < best[0] || major === best[0] && minor < best[1])) continue
            selected = candidate
            best = [major, minor]
        }
    }
    return selected
}

module.exports = { selectVersion }
