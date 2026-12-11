import QtQuick
Item {
    width:400; height:400
    Text { id:t; font.family:"Arial"; font.pixelSize:20; textFormat:Text.RichText }
    Component.onCompleted: {
        var samples = ["<h1><span style='font-size:10px'>abc</span></h1>", "<font size='7'><span style='font-size:10px'>abc</span></font>", "<span style='font-size:30px'><font size='1'>abc</font></span>", "<h1><small>abc</small></h1>"]
        for(var i=0;i<samples.length;i++) {
            t.text=samples[i]; t.forceLayout()
            console.log("sample",i,"iw",t.implicitWidth.toFixed(2),"ch",t.contentHeight.toFixed(2),"lines",t.lineCount)
        }
        Qt.quit()
    }
}
