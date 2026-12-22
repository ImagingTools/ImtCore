import QtQuick 2.12

Item{
    id: container

    property int currentIndex: -1
    property alias count: container.pagesModel.count
    property ListModel pagesModel: ListModel{}
    property bool adaptSizeToCurrentPage: false
    property bool loadPagesOnDemand: false
	property int defaultCurrentIndex: 0;

    signal pageAdded(int index, var item)
    signal pageRemoved(int index, var item)
    signal currentPageChanged(var item)

    onCurrentIndexChanged: {
        if (!container.loadPagesOnDemand || !repeater){
            return
        }

        let loader = repeater.itemAt(container.currentIndex)
        if (loader){
            loader.loadRequested = true
        }
    }

    onCurrentPageChanged: {
        itemConnections.target = null

        if (item && adaptSizeToCurrentPage){
            width = item.width
            height = item.height
            itemConnections.target = item
        }
    }

    Connections {
        id: itemConnections
        function onHeightChanged(){
            if (container.adaptSizeToCurrentPage){
                container.height = target.height
            }
        }

        function onWidthChanged(){
            if (container.adaptSizeToCurrentPage){
                container.width = target.width
            }
        }
    }

    function addPage(comp){
        if (!comp)
            return

        pagesModel.append({ "component": comp })
        if (currentIndex === -1)
			setCurrentIndex(defaultCurrentIndex)
    }

    function removePage(index){
        if (index < 0 || index >= pagesModel.count)
            return

        pagesModel.remove(index)
        if (index < currentIndex){
            currentIndex = currentIndex - 1
        }
        else if (index === currentIndex){
            if (pagesModel.count === 0)
                setCurrentIndex(-1)
            else if (index === 0)
                showCurrentPage()
            else
                setCurrentIndex(index - 1)
        }
    }

    function showCurrentPage(){
        let loader = repeater.itemAt(currentIndex)
        if (!loader)
            return

        loader.loadRequested = true
        currentPageChanged(loader.item)
    }

    function clear(){
        pagesModel.clear()
        setCurrentIndex(-1)
    }

    function setCurrentIndex(index){
        if (index < 0 || index >= pagesModel.count)
            return

        if (currentIndex !== index){
            currentIndex = index
            let loader = repeater.itemAt(index)
            if (loader)
                currentPageChanged(loader.item)
        }
    }

    function currentPage(){
        let loader = repeater.itemAt(currentIndex)
        return loader ? loader.item : null
    }

    function next(){
        if (currentIndex < pagesModel.count - 1)
            setCurrentIndex(currentIndex + 1)
    }

    function previous(){
        if (currentIndex > 0)
            setCurrentIndex(currentIndex - 1)
    }

    function getComponent(index){
        if (index < 0 || index >= pagesModel.count)
            return null
    
        return pagesModel.get(index).component
    }

    Repeater{
        id: repeater
        anchors.fill: parent
        model: container.pagesModel

        onItemAdded: function(index, item){
            if (container.loadPagesOnDemand && index === container.currentIndex){
                item.loadRequested = true
            }
        }

        delegate: Loader {
            id: loader
            anchors.fill: container.adaptSizeToCurrentPage ? undefined : parent

            property bool loadRequested: false

            active: !container.loadPagesOnDemand || loader.loadRequested
            sourceComponent: model.component
            visible: model.index === container.currentIndex

            onLoaded:{
                // Keeps an eagerly loaded page alive when loadPagesOnDemand is turned on later.
                loader.loadRequested = true
                container.pageAdded(model.index, item)
            }

            onStatusChanged:{
                if (status === Loader.Error)
                    console.error("Failed to load stacked page")
            }

            Component.onDestruction:{
                if (loader.item)
                    container.pageRemoved(model.index, loader.item)
            }
        }
    }
}
