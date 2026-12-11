import QtQuick

Item {
    width: 400
    height: 150

    Text { id: size1; width: 300; font.pixelSize: 20; textFormat: Text.RichText; wrapMode: Text.WordWrap; text: "<font size='1'>abc</font>" }
    Text { id: size3; width: 300; font.pixelSize: 20; textFormat: Text.RichText; wrapMode: Text.WordWrap; text: "<font size='3'>abc</font>" }
    Text { id: size4; width: 300; font.pixelSize: 20; textFormat: Text.RichText; wrapMode: Text.WordWrap; text: "<font size='4'>abc</font>" }
    Text { id: relative1; width: 300; font.pixelSize: 20; textFormat: Text.RichText; wrapMode: Text.WordWrap; text: "<font size='+1'>abc</font>" }
    Text { id: size7; width: 300; font.pixelSize: 20; textFormat: Text.RichText; wrapMode: Text.WordWrap; text: "<font size='7'>abc</font>" }
    Text { id: styled1; width: 300; font.pixelSize: 20; textFormat: Text.StyledText; wrapMode: Text.WordWrap; text: "<font size='1'>abc</font>" }
    Text { id: styled3; width: 300; font.pixelSize: 20; textFormat: Text.StyledText; wrapMode: Text.WordWrap; text: "<font size='3'>abc</font>" }
    Text { id: cssOverridesSize; width: 300; font.pixelSize: 20; textFormat: Text.RichText; wrapMode: Text.WordWrap; text: "<font size='1' style='font-size:30px'>abc</font>" }

    Timer {
        interval: 50
        running: true
        onTriggered: {
            console.log("rich font levels", size1.implicitWidth < size3.implicitWidth,
                        size3.implicitWidth < size7.implicitWidth)
            console.log("rich relative level", Math.abs(relative1.implicitWidth - size4.implicitWidth) < 0.25)
            console.log("styled font levels", styled1.implicitWidth < styled3.implicitWidth)
            console.log("font size attribute precedence", Math.abs(cssOverridesSize.implicitWidth - size1.implicitWidth) < 0.25)
            Qt.quit()
        }
    }
}
