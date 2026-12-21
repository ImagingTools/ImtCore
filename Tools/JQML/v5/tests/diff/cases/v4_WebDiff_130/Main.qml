import QtQuick

Item {
    width: 220
    height: 160

    Image {
        id: image
        width: 120
        height: 80
        source: "icon-viewbox.svg"
        fillMode: Image.PreserveAspectFit
        property bool reported: false

        onStatusChanged: {
            if ((status === Image.Ready || status === Image.Error) && !reported) {
                Qt.callLater(function() {
                    if (!image.reported && (image.status === Image.Ready || image.status === Image.Error)) {
                        image.reported = true
                        console.log("wd130", image.status, image.progress, image.source,
                                    image.sourceSize.width, image.sourceSize.height,
                                    image.implicitWidth, image.implicitHeight, image.width, image.height)
                        Qt.quit()
                    }
                })
            }
        }
    }
}
