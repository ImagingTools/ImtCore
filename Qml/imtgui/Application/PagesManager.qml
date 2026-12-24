import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtcontrols 1.0
import imtgui 1.0
import imtdocgui 1.0
import imtauthgui 1.0

Item {
    id: container;

    property TreeItemModel pageModel: TreeItemModel {};
    property Item activeItem: null;
    property int activePageIndex: -1;

    /**
        The page will be loaded only by click if it hasn't loaded yet
    */
    property bool loadByClick: true;

    // A property rather than a call inside a binding, which would never hear a sign-in.
    property bool userIsLoggedIn: false;

    Component.onCompleted: {
        container.userIsLoggedIn = AuthorizationController.getLoggedUserId() !== "";
    }

    Connections {
        target: AuthorizationController;

        function onLoggedIn(){
            container.userIsLoggedIn = true;
        }

        function onLoggedOut(){
            container.userIsLoggedIn = false;
        }

        // The next page list keeps the pages shown: an open editor stays open
        function onAccessChanged(){
            container.__keepPages = true;
        }

        // The content of the pages belongs to the previous organization: it is not read again with the session of the next one
        function onCurrentTenantIdChanged(){
            if (pagesData.count > 0){
                pagesData.model = 0;
                container.__pagesList.clear();
                container.__isTenantChanging = true;
            }
        }
    }

	LocalizationEvent {
		id: localizationEvent;

		onLocalizationChanged: {
			// The pages that are not received yet are requested by whoever shows the application, in this language
			let loggedUserId = AuthorizationController.getLoggedUserId();
			if (loggedUserId !== "" && pagesProvider.pagesReceived){

				container.updateModel();
			}
		}
	}

    // The permissions the pages were requested with
    property string pagesPermissions: "";

    function updateModel(){
        container.pagesPermissions = container.currentPermissions();
        pagesProvider.updateModel();
    }

    function currentPermissions(){
        return AuthorizationController.normalizePermissions(AuthorizationController.getPermissions()).join(";");
    }

    function clearModels(){
        pagesData.model = 0;
        container.__isTenantChanging = false;
        container.__pagesList.clear();
        pagesProvider.clearModel();
        container.pagesPermissions = "";
    }

    // The pages shown. Built again for another organization or language; after a change of the access only the pages
    // given or taken are added or removed.
    property TreeItemModel __pagesList: TreeItemModel {}
    property string __pagesTenantId: "";
    property bool __keepPages: false;
    // The pages of the previous organization are gone, the page list of the next one is not received yet
    property bool __isTenantChanging: false;

    property var __pageKeys: ["id", "name", "icon", "source", "startItem", "groupId", "groupName", "groupIcon", "alignment"];

    function __findPage(pagesModel, pageId){
        for (let i = 0; i < pagesModel.getItemsCount(); i++){
            if (pagesModel.getData("id", i) === pageId){
                return i;
            }
        }

        return -1;
    }

    function __rebuildPages(pagesModel){
        pagesData.model = 0;
        container.__pagesList.clear();
        for (let i = 0; i < pagesModel.getItemsCount(); i++){
            let index = container.__pagesList.insertNewItem();
            container.__pagesList.copyItemDataFromModel(index, pagesModel, i);
        }

        container.__pagesTenantId = AuthorizationController.getTenantId();
        container.__isTenantChanging = false;
        pagesData.model = container.__pagesList;
    }

    // False when the kept pages changed their order or their content: they are built again
    function __updatePages(pagesModel){
        let pagesList = container.__pagesList;
        for (let i = 0; i < pagesList.getItemsCount(); i++){
            let index = container.__findPage(pagesModel, pagesList.getData("id", i));
            if (index >= 0 && pagesList.getData("source", i) !== pagesModel.getData("source", index)){
                return false;
            }
        }

        for (let i = pagesList.getItemsCount() - 1; i >= 0; i--){
            if (container.__findPage(pagesModel, pagesList.getData("id", i)) < 0){
                pagesList.removeItem(i);
            }
        }

        for (let i = 0; i < pagesModel.getItemsCount(); i++){
            let pageId = pagesModel.getData("id", i);
            let index = container.__findPage(pagesList, pageId);
            if (index < 0){
                pagesList.insertNewItem(i);
                pagesList.copyItemDataFromModel(i, pagesModel, i);
            }
            else if (index !== i){
                return false;
            }
            else{
                for (let j = 0; j < container.__pageKeys.length; j++){
                    let key = container.__pageKeys[j];
                    if (pagesModel.containsKey(key, i)){
                        pagesList.setData(key, pagesModel.getData(key, i), i);
                    }
                }
            }
        }

        return true;
    }

    property alias modelState: pagesProvider.modelState;

    PagesProvider {
        id: pagesProvider;

        onPagesModelChanged: {
            // The page delegates (and their Loaders) follow the exact page list MenuPanel is using, in its order.
            // Another organization builds them again: their content belongs to the previous one.
            let keepPages = container.__keepPages && !container.__isTenantChanging && container.__pagesTenantId === AuthorizationController.getTenantId();
            container.__keepPages = false;
            if (keepPages){
                container.__watchUnsavedChanges();
            }
            if (!keepPages || !container.__updatePages(pagesProvider.pagesModel)){
                container.__rebuildPages(pagesProvider.pagesModel);
            }

            container.pageModel = pagesProvider.pagesModel;

            // Explicitly ensure the active page content is loaded from
            // the fresh model (in case visible/onCompleted timing is
            // affected by the model replacement).
            if (container.activePageIndex >= 0) {
                container.loadPageContent(container.activePageIndex);
            }
        }
    }

    // Tells the user when a page taken by a change of the access closes documents with unsaved changes
    function __watchUnsavedChanges(){
        lostChangesTimer.unsavedTypeIds = MainDocumentService.getUnsavedTypeIds();
        lostChangesTimer.restart();
    }

    Timer {
        id: lostChangesTimer;

        property var unsavedTypeIds: [];

        interval: 200;

        onTriggered: {
            let lostTypeIds = lostChangesTimer.unsavedTypeIds.filter(function(typeId){
                return !MainDocumentService.documentManagers[typeId];
            });
            if (lostTypeIds.length > 0){
                PopupManager.addWarningMessage(qsTr("A page with unsaved changes is no longer available to you and was closed. The changes are lost."), false);
            }
        }
    }

    function loadPageContent(index){
        let page = pagesData.itemAt(index)
        if (page){
            page.load();
        }
    }

    // Between signing in and the page list coming back there was nothing here at
    // all - the window sat on its own background colour, which reads as the
    // application having stopped rather than as it still working.
    // Only while somebody is signed in: an empty page list is also the normal
    // state before signing in, where this would spin invisibly behind the login screen.
    Loading {
        id: pagesLoading;

        anchors.fill: parent;

        visible: container.userIsLoggedIn && (container.__isTenantChanging || !pagesProvider.pagesReceived) && container.modelState !== "Error";
    }

    // A user whose permissions open no page would otherwise see an empty window
    BaseText {
        anchors.centerIn: parent;
        width: Math.min(parent.width - 2 * Style.marginXL, 480);

        visible: container.userIsLoggedIn && pagesProvider.pagesReceived && !container.__isTenantChanging && pagesData.count === 0;
        horizontalAlignment: Text.AlignHCenter;
        wrapMode: Text.WordWrap;
        color: Style.textColor;
        font.pixelSize: Style.fontSizeL;
        text: qsTr("No page of the application is available to you. Ask the administrator for access.");
    }

    SkeletonTableView {
        id: pageSkeleton;

        anchors.fill: parent;
        z: 1;
    }

    Repeater {
        id: pagesData;
        anchors.fill: parent;
        clip: true;
        delegate: Item {
            id: pagesDeleg;
            anchors.fill: container;
            visible: container.activePageIndex === model.index;

            // Created shown with the new page list: the skeleton may have been started by a page of the old list,
            // destroyed together with the timer that was to stop it
            Component.onCompleted: {
                if (visible){
                    load();
                    pageSkeleton.stop();
                }
            }

            // A page opened by a click is built on the next tick, so the menu and a skeleton paint first.
            onVisibleChanged: {
                if (!visible){
                    return;
                }

                if (loader.item){
                    pageSkeleton.stop();
                }
                else{
                    pageSkeleton.start();
                    deferredLoadTimer.restart();
                }
            }

            Timer {
                id: deferredLoadTimer;
                interval: 0;
                // A page shown only while the page list changed is not built
                onTriggered: {
                    if (pagesDeleg.visible){
                        pagesDeleg.load();
                        pageSkeleton.stop();
                    }
                }
            }

            PageLoader {
                id: loader;
                anchors.fill: parent;
                current: container.activePageIndex === model.index;
                onLoaded: {
                    if (item.pageId !== undefined){
                        item.pageId = model.id;
                    }

                    if (item.pageName !== undefined){
                        item.pageName = model.name;
                    }

                    if (item.pageIcon !== undefined){
                        item.pageIcon = model.icon;
                    }

                    if (item.startItemSource !== undefined){
                        item.startItemSource = model.startItem;
                    }
                }
                onStatusChanged: {
                    if (status == Loader.Error){
                        console.error("Unable to create page component. Please check the source path:", loader.source);
                    }
                }
            }

            // A page added by a change of access is created on its row before the row is filled: it has no source yet
            function load(){
                if (loader && !loader.item && model.source){
                    loader.source = model.source;
                }
            }
        }
    }
}

