import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtcontrols 1.0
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
        pagesProvider.clearModel();
        container.pagesPermissions = "";
    }

    property alias modelState: pagesProvider.modelState;

    PagesProvider {
        id: pagesProvider;

        onPagesModelChanged: {
            container.pageModel = pagesProvider.pagesModel;
            // Always assign the current model to the Repeater so that
            // the page delegates (and their Loaders) are created from
            // the exact same page list that MenuPanel is using.
            // This prevents desync where menu shows page A but Loader
            // shows stale content from page B (e.g. after tenant switch
            // even when page count happens to be the same).
            pagesData.model = pagesProvider.pagesModel;

            // Explicitly ensure the active page content is loaded from
            // the fresh model (in case visible/onCompleted timing is
            // affected by the model replacement).
            if (container.activePageIndex >= 0) {
                container.loadPageContent(container.activePageIndex);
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

        visible: container.userIsLoggedIn && !pagesProvider.pagesReceived && container.modelState !== "Error";
    }

    // A user whose permissions open no page would otherwise see an empty window
    BaseText {
        anchors.centerIn: parent;
        width: Math.min(parent.width - 2 * Style.marginXL, 480);

        visible: container.userIsLoggedIn && pagesProvider.pagesReceived && pagesData.count === 0;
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
                onTriggered: {
                    pagesDeleg.load();
                    if (pagesDeleg.visible){
                        pageSkeleton.stop();
                    }
                }
            }

            Loader {
                id: loader;
                anchors.fill: parent;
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

            function load(){
                if (loader && !loader.item){
                    loader.source = model.source;
                }
            }
        }
    }
}

