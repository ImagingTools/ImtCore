WorkerScript.onMessage = function(message){
    const rows = message.rows
    rows.append({label: "three"})
    rows.setProperty(1, "label", "edited")
    rows.insert(2, {label: "middle"})
    rows.remove(3)
    rows.sync()
    WorkerScript.sendMessage(rows.count)
}
