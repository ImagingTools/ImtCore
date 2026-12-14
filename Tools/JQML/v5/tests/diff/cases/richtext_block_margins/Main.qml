import QtQuick
Item {
    Text { id: plain; font.pixelSize: 20; textFormat: Text.RichText; text: "<p>abc</p>" }
    Text { id: paragraphs; font.pixelSize: 20; textFormat: Text.RichText; text: "<p>abc</p><p>abc</p>" }
    Text { id: heading; font.pixelSize: 20; textFormat: Text.RichText; text: "<h1>abc</h1>" }
    Text { id: mixed; font.pixelSize: 20; textFormat: Text.RichText; text: "<p>abc</p><h1>abc</h1><p>abc</p>" }
    Text { id: list; font.pixelSize: 20; textFormat: Text.RichText; text: "<ul><li>abc</li><li>abc</li></ul>" }
    Text { id: nested; font.pixelSize: 20; textFormat: Text.RichText; text: "<ul><li>abc<ul><li>abc</li></ul></li></ul>" }
    Text { id: auto; width:300; font.pixelSize:20; textFormat:Text.AutoText; text:"<p>abc</p><p>abc</p>" }
    Text { id: styled; width:300; font.pixelSize:20; textFormat:Text.StyledText; wrapMode:Text.WordWrap; text:"abc<br>abc" }
    Text { id: div; font.pixelSize:20; textFormat:Text.RichText; text:"abc<div>def</div>ghi" }
    Text { id: nestedDiv; font.pixelSize:20; textFormat:Text.RichText; text:"abc<div>def<div>ghi</div>jkl</div>mno" }
    Component.onCompleted: {
        console.log("paragraph gap", Math.round(paragraphs.contentHeight - 2 * plain.contentHeight))
        console.log("heading gaps", Math.round(mixed.contentHeight - 2 * plain.contentHeight - heading.contentHeight))
        console.log("list outer margins", Math.round(list.contentHeight - 2 * plain.contentHeight))
        console.log("nested list gap", Math.round(nested.contentHeight - 2 * plain.contentHeight))
        console.log("auto paragraphs", Math.round(auto.contentHeight - 2 * plain.contentHeight), auto.contentWidth < auto.width, auto.lineCount)
        console.log("styled width", styled.contentWidth < styled.width, styled.lineCount)
        console.log("div closing", Math.round(div.contentHeight - 2 * plain.contentHeight))
        console.log("nested div closing", Math.round(nestedDiv.contentHeight - 4 * plain.contentHeight))
        Qt.quit()
    }
}
