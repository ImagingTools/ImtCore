import QtQuick

Item {
    id: root
    property int completions: 0
    Component {
        id: factory
        Item {
            id: obj
            required property int rank
            required property bool flag
            property alias value: obj.rank
            Component.onCompleted: root.completions++
        }
    }
    Component.onCompleted: {
        const failed = factory.createObject(root, {rank: 7})
        console.log("incomplete", failed === null, root.completions)
        const zero = factory.createObject(root, {value: 0, flag: false})
        console.log("alias", zero.rank, zero.flag, root.completions)
        const job = factory.incubateObject(root, {rank: 12, flag: true}, Qt.Asynchronous)
        job.forceCompletion()
        job.forceCompletion()
        console.log("ready", job.status === Component.Ready, job.object.rank, root.completions)
        const bad = factory.incubateObject(root, {}, Qt.Synchronous)
        bad.forceCompletion()
        console.log("failed", bad.status === Component.Error, bad.object === null, root.completions)
        console.log("markers", QT_TR_NOOP("text"), QT_TRID_NOOP("id"), QT_TRANSLATE_NOOP("context", "label"))
        Qt.quit()
    }
}
