var loaded = false
Qt.include("helper.js", function(status){ loaded = status.status === status.OK })
function result(){ return twice(21) }
