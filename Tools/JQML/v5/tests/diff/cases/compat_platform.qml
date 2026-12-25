import QtQuick
import QtQuick.Dialogs

Item {
    id: root
    Accessible.role: Accessible.CheckBox
    Accessible.name: "Receive"
    Accessible.description: "Notifications"
    Accessible.checkable: true
    Accessible.checked: true
    FileDialog {
        id: save
        fileMode: FileDialog.SaveFile
        defaultSuffix: "txt"
        nameFilters: ["Text files (*.txt)"]
    }
    Component.onCompleted: {
        console.log("save", save.fileMode, save.defaultSuffix, save.nameFilters[0], save.visible)
        console.log("checkbox", root.Accessible.role, root.Accessible.name, root.Accessible.description, root.Accessible.checked)
        root.Accessible.checked = false
        root.Accessible.ignored = true
        console.log("ignored", root.Accessible.ignored, root.Accessible.checked)
        Qt.quit()
    }
}
