import QtQuick
Item {
    width:400; height:400
    Text { id:rich; font.family:"Arial"; font.pixelSize:20; textFormat:Text.RichText; text:"<h1>abc</h1>" }
    Text { id:styled; font.family:"Arial"; font.pixelSize:20; textFormat:Text.StyledText; text:"<h1>abc</h1>" }
    Text { id:plain; font.family:"Arial"; font.pixelSize:20; text:"abc" }
    Timer {
        interval:50; running:true
        onTriggered: {
            console.log("large first line",rich.baselineOffset > plain.baselineOffset + 10, styled.baselineOffset > plain.baselineOffset + 10)
            console.log("same first font",Math.abs(rich.baselineOffset-styled.baselineOffset)<1)
            var before=rich.baselineOffset
            rich.topPadding=7; rich.forceLayout()
            console.log("padding",rich.baselineOffset-before)
            rich.text="abc"; rich.forceLayout()
            console.log("new first font",Math.abs(rich.baselineOffset-7-plain.baselineOffset)<1)
            Qt.quit()
        }
    }
}
