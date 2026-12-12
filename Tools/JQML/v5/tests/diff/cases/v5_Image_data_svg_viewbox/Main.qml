import QtQuick

Item {
    Image {
        id: image
        source: "data:image/svg+xml;base64,PHN2ZyB4bWxucz0iaHR0cDovL3d3dy53My5vcmcvMjAwMC9zdmciIHZpZXdCb3g9IjAgMCAyNCAyNCI+PHJlY3Qgd2lkdGg9IjI0IiBoZWlnaHQ9IjI0IiBmaWxsPSJyZWQiLz48L3N2Zz4="
        property bool reported: false

        onStatusChanged: {
            if ((status === Image.Ready || status === Image.Error) && !reported) {
                Qt.callLater(function() {
                    if (!image.reported && (image.status === Image.Ready || image.status === Image.Error)) {
                        image.reported = true
                        console.log("data-svg-viewbox", image.status, image.progress, image.source,
                                    image.sourceSize.width, image.sourceSize.height,
                                    image.implicitWidth, image.implicitHeight, image.width, image.height)
                        Qt.quit()
                    }
                })
            }
        }
    }
}
