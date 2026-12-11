import QtQuick

Item {
    Text {
        id: text
        width: 60
        textFormat: Text.StyledText
        elide: Text.ElideRight
        text: "<b>one two three four</b>"
    }
    Component.onCompleted: {
        console.log("elide", text.truncated, text.contentWidth <= text.width)
        Qt.quit()
    }
}
