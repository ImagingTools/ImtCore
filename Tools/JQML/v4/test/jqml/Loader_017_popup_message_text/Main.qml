import QtQuick

// As PopupContainer of imtgui: a message inserted into a ListModel gets a delegate that loads the card and gives it the text and
// the type of the message in onLoaded, after hasOwnProperty. The card shows them.
Item {
    id: popupContainer
    width: 300
    height: 300

    Component {
        id: card
        Rectangle {
            id: cardRoot
            property string messageId: ""
            property string messageType: ""
            property string messageText: ""
            property var popupContainer: null
            readonly property string iconSource: messageType === "error" ? "Icons/Error" : ""
            width: parent ? parent.width : 100
            height: Math.max(40, messageTextItem.height + 10)
            Text {
                id: messageTextItem
                width: parent.width
                text: cardRoot.messageText
                wrapMode: Text.WordWrap
            }
        }
    }

    ListView {
        id: messageListView
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: contentHeight
        interactive: false
        model: popupModel
        delegate: Item {
            width: messageListView.width
            height: contentLoader.item ? contentLoader.item.height : 10
            property alias loader: contentLoader
            Loader {
                id: contentLoader
                anchors.left: parent.left
                anchors.right: parent.right
                sourceComponent: card
                onLoaded: {
                    if (item.hasOwnProperty("messageId"))
                        item.messageId = model.id
                    if (item.hasOwnProperty("messageType"))
                        item.messageType = model.type
                    if (item.hasOwnProperty("messageText"))
                        item.messageText = model.text
                    if (item.hasOwnProperty("popupContainer"))
                        item.popupContainer = popupContainer
                }
            }
        }
    }

    ListModel { id: popupModel }

    Component.onCompleted: {
        popupModel.insert(0, { "type": "error", "text": "Wrong password", "closable": false, "id": "__auto_0" })
        later.start()
    }

    Timer {
        id: later
        interval: 50
        onTriggered: {
            var shown = messageListView.itemAtIndex(0).loader.item
            console.log("card", shown.messageId, shown.messageType, shown.messageText, shown.iconSource, shown.popupContainer === popupContainer)
            Qt.quit()
        }
    }
}
