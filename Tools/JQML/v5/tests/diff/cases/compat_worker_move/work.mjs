WorkerScript.onMessage = function(message){
    const rows = message.rows
    rows.move(2, 0, 1)
    rows.sync()
    WorkerScript.sendMessage(rows.get(0).label)
    rows.clear()
    rows.append({label: "new"})
    rows.set(0, {label: "edited"})
    rows.sync()
    WorkerScript.sendMessage(rows.count)
}
