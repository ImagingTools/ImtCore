import QtQuick

Item {
    width: 400
    height: 100

    Text {
        id: rich
        width: 300
        textFormat: Text.RichText
        text: "<span>abc</span>"
    }

    Component.onCompleted: {
        console.log("rich implicit width", rich.implicitWidth > 0, rich.implicitWidth < rich.width,
                    rich.contentWidth > 0, rich.contentWidth === rich.width)
        Qt.quit()
    }
}
