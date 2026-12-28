import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtcontrols 1.0

Item {
    id: root;

    property ListModel pagesModel: ListModel {
        dynamicRoles: true;
    }

    property int currentIndex: -1

    property int mainMargin: Style.marginM;
    property int panelWidth: Style.sizeHintXXXS;

    // The pages as tabs over the page instead of a menu on its left: for an editor nested in a section.
    // A page with subpages is a tab that shows its subpages as a second row of tabs.
    property bool tabsOnTop: false;

    // The parent of the shown page, whose subpages are the second row of tabs; empty when it has none
    readonly property string __currentParentId: root.currentIndex >= 0 && root.currentIndex < root.pagesModel.count
        ? (root.pagesModel.get(root.currentIndex).parentId || "") : ""

    // A narrow view keeps only the page icons, so the page itself is not squeezed.
    readonly property bool compact: !root.tabsOnTop && root.width > 0 && root.width - root.panelWidth < Style.sizeHintM;

    function showNavTooltip(item, text){
        // The decorator places the tooltip next to the tooltip item, so put the item over the page button.
        let point = item.mapToItem(root, 0, 0);
        navTooltip.x = point.x;
        navTooltip.y = point.y;
        navTooltip.width = item.width;
        navTooltip.height = item.height;
        navTooltip.targetItem = item;
        navTooltip.text = text;
        navTooltip.show(item.width, item.height / 2);
    }

    signal pageLoaded(int index, var pageItem, string pageId);

    // Required fields of the pages (PageRequirement): a page with an empty one is marked in the navigation
    property var __requirements: []

    function registerRequirement(requirement){
        if (root.__requirements.indexOf(requirement) < 0)
            root.__requirements.push(requirement)
        root.updateRequirementMarks()
    }

    function unregisterRequirement(requirement){
        let index = root.__requirements.indexOf(requirement)
        if (index >= 0)
            root.__requirements.splice(index, 1)
        root.updateRequirementMarks()
    }

    // The names of the empty required fields of a page; a parent page also gets those of its subpages
    function updateRequirementMarks(){
        for (let i = 0; i < pagesModel.count; i++){
            let page = pagesModel.get(i)
            let names = []
            for (let j = 0; j < root.__requirements.length; j++){
                let requirement = root.__requirements[j]
                if (!requirement.isMissing)
                    continue
                let ownerIndex = root.getIndexById(requirement.pageId)
                if (ownerIndex < 0)
                    continue
                let owner = pagesModel.get(ownerIndex)
                if (owner.id === page.id || owner.parentId === page.id)
                    names.push(requirement.name)
            }
            let text = names.join(", ")
            if (page.missingFields !== text)
                pagesModel.setProperty(i, "missingFields", text)
        }
    }

    // A page with changes that are not saved is marked in the navigation; a parent is marked for its subpages
    function setPageUnsaved(pageId, value){
        let index = root.getIndexById(pageId)
        if (index < 0)
            return
        if (pagesModel.get(index).unsaved !== value)
            pagesModel.setProperty(index, "unsaved", value)

        let parentId = pagesModel.get(index).parentId
        let parentIndex = parentId !== "" ? root.getIndexById(parentId) : -1
        if (parentIndex < 0)
            return
        let parentUnsaved = false
        for (let i = 0; i < pagesModel.count; i++){
            let page = pagesModel.get(i)
            if (page.parentId === parentId && page.unsaved === true)
                parentUnsaved = true
        }
        if (pagesModel.get(parentIndex).unsaved !== parentUnsaved)
            pagesModel.setProperty(parentIndex, "unsaved", parentUnsaved)
    }

    function clear(){
        pagesModel.clear();
        root.currentIndex = -1;
    }

    function addPage(pageId, pageName, pageComp, icon){
        pagesModel.append({
            id: pageId,
            name: pageName,
            SourceComponent: pageComp,
            icon: icon,
            parentId: "",
            isSubpage: false,
            expanded: false,
            loaded: false,
            submenuVisited: false,
            lastSubpageId: "",
            badge: "",
            missingFields: "",
            unsaved: false
        })
        root.updateRequirementMarks()
    }

    function addSubPage(parentId, pageId, pageName, pageComp){
        var parentIndex = getIndexById(parentId)
        if (parentIndex < 0) {
            return
        }

        var insertAt = parentIndex + 1
        while (insertAt < pagesModel.count) {
            var item = pagesModel.get(insertAt)
            if (item.parentId !== parentId) {
                break
            }
            insertAt++
        }

        pagesModel.insert(insertAt, {
            id: pageId,
            name: pageName,
            SourceComponent: pageComp,
            icon: "",
            parentId: parentId,
            isSubpage: true,
            expanded: false,
            loaded: false,
            submenuVisited: false,
            lastSubpageId: "",
            badge: "",
            missingFields: "",
            unsaved: false
        })
        root.updateRequirementMarks()
    }

    function setPageBadge(pageId, badgeText){
        var idx = getIndexById(pageId)
        if (idx >= 0) {
            pagesModel.setProperty(idx, "badge", badgeText)
        }
    }

    // The current page stays the same; when it is the removed one, the first page is shown
    function removePage(pageId){
        let currentId = root.currentIndex >= 0 && root.currentIndex < pagesModel.count ? pagesModel.get(root.currentIndex).id : ""

        for (var i = pagesModel.count - 1; i >= 0; i--) {
            if (pagesModel.get(i).parentId === pageId) {
                pagesModel.remove(i)
            }
        }

        var index = getIndexById(pageId);
        if (index >= 0){
            pagesModel.remove(index);
        }

        if (currentId === ""){
            return
        }

        let currentIndex = getIndexById(currentId)
        if (currentIndex >= 0){
            root.currentIndex = currentIndex
        }
        else if (pagesModel.count > 0){
            activatePage(0)
        }
        else {
            root.currentIndex = -1
        }
    }

    // Shows or hides a page, e.g. for changed permissions; a page that is already there stays as it is
    function setPageAvailable(available, pageId, pageName, pageComp, icon){
        let exists = getIndexById(pageId) >= 0
        if (available && !exists){
            addPage(pageId, pageName, pageComp, icon)
        }
        else if (!available && exists){
            removePage(pageId)
        }
    }

    function getPageById(pageId){
        let index = getIndexById(pageId);
        if (index >= 0){
            return getPageByIndex(index);
        }

        return null;
    }

    function getPageByIndex(index){
        if (index < 0 || bodyRepeater.count <= index){
            return null;
        }

        let loaderItem = bodyRepeater.itemAt(index)
        if (!loaderItem) {
            return null
        }

        return loaderItem.item;
    }

    function getIndexById(pageId){
        for (let i = 0; i < pagesModel.count; i++){
            let id = pagesModel.get(i).id;
            if (id === pageId){
                return i;
            }
        }

        return -1;
    }

    function hasSubPages(pageId) {
        for (var i = 0; i < pagesModel.count; i++) {
            if (pagesModel.get(i).parentId === pageId) {
                return true
            }
        }
        return false
    }

    function toggleExpanded(pageId) {
        var idx = getIndexById(pageId)
        if (idx >= 0) {
            var current = pagesModel.get(idx).expanded
            pagesModel.setProperty(idx, "expanded", !current)
        }
    }

    function isExpanded(pageId) {
        var idx = getIndexById(pageId)
        if (idx >= 0) {
            return pagesModel.get(idx).expanded
        }
        return false
    }

    function getFirstSubPageIndex(parentId) {
        for (var i = 0; i < pagesModel.count; i++) {
            if (pagesModel.get(i).parentId === parentId) {
                return i
            }
        }
        return -1
    }

    function getLastSubPageIndex(parentId) {
        var parentIndex = getIndexById(parentId)
        if (parentIndex < 0) {
            return -1
        }

        var lastSubpageId = pagesModel.get(parentIndex).lastSubpageId
        if (lastSubpageId) {
            var lastIndex = getIndexById(lastSubpageId)
            if (lastIndex >= 0 && pagesModel.get(lastIndex).parentId === parentId) {
                return lastIndex
            }
        }

        return getFirstSubPageIndex(parentId)
    }

    function rememberSubPageSelection(index) {
        if (index < 0 || index >= pagesModel.count) {
            return
        }

        var selectedPage = pagesModel.get(index)
        if (!selectedPage.isSubpage) {
            return
        }

        var parentIndex = getIndexById(selectedPage.parentId)
        if (parentIndex < 0) {
            return
        }

        pagesModel.setProperty(parentIndex, "submenuVisited", true)
        pagesModel.setProperty(parentIndex, "lastSubpageId", selectedPage.id)
    }

    function ensurePageLoaded(index) {
        if (index < 0 || index >= pagesModel.count) {
            return
        }

        if (!pagesModel.get(index).loaded) {
            pagesModel.setProperty(index, "loaded", true)
        }
    }

    // A page that can refuse its inputs has inputsAcceptable() and revealValidationErrors(). True when every loaded page
    // accepts them; otherwise the first page that does not is shown with its fields marked, and false is returned.
    function revealInvalidPage() {
        for (let i = 0; i < pagesModel.count; i++) {
            let page = root.getPageByIndex(i)
            if (!page || typeof page.inputsAcceptable !== "function" || page.inputsAcceptable())
                continue
            root.activatePage(i)
            if (typeof page.revealValidationErrors === "function")
                page.revealValidationErrors()
            return false
        }
        return true
    }

    function __subPageCount(parentId) {
        if (parentId === "")
            return 0
        let count = 0
        for (let i = 0; i < pagesModel.count; i++) {
            if (pagesModel.get(i).parentId === parentId)
                count++
        }
        return count
    }

    function activatePage(index) {
        if (index < 0 || index >= pagesModel.count) {
            return
        }

        ensurePageLoaded(index)
        root.currentIndex = index
    }

    onCurrentIndexChanged: {
        if (root.currentIndex < 0 || root.currentIndex >= pagesModel.count) {
            return
        }

        var currentPage = pagesModel.get(root.currentIndex)
        // A tab with subpages has no content of its own: it shows one of them
        if (!currentPage.isSubpage && root.hasSubPages(currentPage.id) && (root.isExpanded(currentPage.id) || root.tabsOnTop)) {
            var subTarget = currentPage.submenuVisited
                ? root.getLastSubPageIndex(currentPage.id)
                : root.getFirstSubPageIndex(currentPage.id)
            if (subTarget >= 0 && subTarget !== root.currentIndex) {
                root.activatePage(subTarget)
                return
            }
        }

        ensurePageLoaded(root.currentIndex)
        if (currentPage.isSubpage) {
            rememberSubPageSelection(root.currentIndex)
        }
    }

    Item {
        id: sidebarPanel;

        anchors.top: parent.top;
        anchors.left: parent.left;
        anchors.bottom: parent.bottom;
        anchors.topMargin: root.mainMargin;
        anchors.leftMargin: root.mainMargin;

        visible: !root.tabsOnTop;
        width: root.compact ? Style.iconSizeS + 2 * Style.marginM : root.panelWidth;

        // Pages that do not fit the height scroll instead of being cut off.
        Flickable {
            id: sidebarFlickable;

            anchors.fill: parent;

            contentWidth: width;
            contentHeight: sidebarColumn.height + 2 * Style.marginS;
            boundsBehavior: Flickable.StopAtBounds;
            interactive: contentHeight > height;
            clip: true;

            Column {
                id: sidebarColumn;

                y: Style.marginS;
                width: sidebarFlickable.width - (sidebarScrollbar.visible ? sidebarScrollbar.width + Style.marginXS : 0);

                spacing: Style.spacingXS;

                Repeater {
                    model: root.pagesModel;

                    delegate: Item {
                        id: navDelegate
                        objectName: "Page_" + model.id;

                        readonly property bool __isParentWithSubs: root.hasSubPages(model.id)
                        readonly property bool __isSubpage: model.isSubpage
                        readonly property string __parentId: model.parentId || ""
                        readonly property bool __parentExpanded: __isSubpage ? root.isExpanded(__parentId) : true
                        // A collapsed parent shows the selection of its subpage
                        readonly property bool __isSelected: root.currentIndex === model.index
                            || (__isParentWithSubs && !root.isExpanded(model.id) && root.currentIndex >= 0 && root.currentIndex < root.pagesModel.count
                                && root.pagesModel.get(root.currentIndex).parentId === model.id)
                        readonly property bool __hasIcon: !__isSubpage && (model.icon ? true : false)
                        // An expanded parent leaves the marks to its subpages
                        readonly property bool __hasMissingFields: model.missingFields !== undefined && model.missingFields !== ""
                            && (!__isParentWithSubs || !model.expanded)
                        readonly property string __missingFieldsText: __hasMissingFields ? qsTr("Required fields are not filled in: %1").arg(model.missingFields) : ""
                        readonly property bool __hasUnsaved: model.unsaved === true && (!__isParentWithSubs || !model.expanded)
                        readonly property string __marksText: __hasMissingFields && __hasUnsaved
                            ? __missingFieldsText + ". " + qsTr("The changes are not saved")
                            : __hasUnsaved ? qsTr("The changes are not saved") : __missingFieldsText

                        // In the compact mode the tooltip also tells the name of the page
                        readonly property string __compactText: __marksText !== "" ? model.name + ". " + __marksText : model.name
                        readonly property string tooltipText: root.compact ? __compactText : __marksText

                        function updateTooltip() {
                            if (navMouseArea.containsMouse && navDelegate.tooltipText !== "")
                                root.showNavTooltip(navMouseArea, navDelegate.tooltipText)
                            else
                                navTooltip.hide()
                        }

                        // The mark may go or change under the pointer
                        onTooltipTextChanged: {
                            if (navMouseArea.containsMouse)
                                navDelegate.updateTooltip()
                        }

                        Component.onDestruction: {
                            if (navTooltip && navTooltip.targetItem === navMouseArea)
                                navTooltip.hide()
                        }

                        visible: !__isSubpage || __parentExpanded
                        width: sidebarColumn.width
                        height: visible ? Style.controlHeightM : 0

                        Rectangle {
                            id: navItem
                            anchors.fill: parent
                            radius: Style.marginS
                            color: navDelegate.__isSelected
                                ? Style.selectedColor
                                : navMouseArea.containsMouse ? Style.hover : "transparent"

                            Row {
                                anchors.fill: parent
                                anchors.leftMargin: navDelegate.__isSubpage && !root.compact
                                    ? Style.marginM + Style.iconSizeS + Style.marginS
                                    : Style.marginM
                                // The marks of a parent stay left of its arrow
                                anchors.rightMargin: navDelegate.__isParentWithSubs && !root.compact
                                    ? Style.marginS + Style.iconSizeXS + Style.marginS
                                    : Style.marginM
                                spacing: Style.marginS

                                Image {
                                    visible: !navDelegate.__isSubpage && model.icon
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: Style.iconSizeS
                                    height: Style.iconSizeS
                                    source: model.icon
                                        ? (navDelegate.__isSelected
                                            ? "qrc:/" + Style.getIconPath(model.icon, Icon.State.On, Icon.Mode.Selected)
                                            : "qrc:/" + Style.getIconPath(model.icon, Icon.State.On, Icon.Mode.Normal))
                                        : ""
                                    sourceSize.width: width
                                    sourceSize.height: height
                                }

                                // In the compact mode a page without an icon keeps the first letter of its name
                                Text {
                                    anchors.verticalCenter: parent.verticalCenter
                                    visible: !root.compact || !navDelegate.__hasIcon
                                    text: root.compact ? model.name.charAt(0) : model.name
                                    font.family: Style.fontFamily
                                    font.pixelSize: navDelegate.__isSubpage ? Style.fontSizeS : Style.fontSizeM
                                    color: Style.textColor
                                    elide: Text.ElideRight
                                    width: root.compact ? Style.iconSizeS
                                        : parent.width - (navDelegate.__hasIcon ? Style.iconSizeS + parent.spacing : 0)
                                            - (navBadge.visible ? navBadge.width + parent.spacing : 0)
                                            - (requiredMark.visible ? requiredMark.width + parent.spacing : 0)
                                            - (unsavedMark.visible ? unsavedMark.width + parent.spacing : 0)
                                }

                                Rectangle {
                                    id: unsavedMark
                                    objectName: "UnsavedMark"
                                    visible: !root.compact && navDelegate.__hasUnsaved
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: Style.marginS
                                    height: width
                                    radius: width / 2
                                    color: Style.attentionColor
                                }

                                Rectangle {
                                    id: requiredMark
                                    objectName: "RequiredMark"
                                    visible: !root.compact && navDelegate.__hasMissingFields
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: Style.marginS
                                    height: width
                                    radius: width / 2
                                    color: Style.errorTextColor
                                }

                                Text {
                                    id: navBadge
                                    visible: !root.compact && model.badge !== undefined && model.badge !== ""
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: model.badge !== undefined ? model.badge : ""
                                    font.family: Style.fontFamily
                                    font.pixelSize: Style.fontSizeS
                                    color: navDelegate.__isSelected ? Style.textSelectedColor : Style.subtitleColor
                                }
                            }

                            Image {
                                visible: navDelegate.__isParentWithSubs && !root.compact
                                anchors.right: navItem.right
                                anchors.rightMargin: Style.marginS
                                anchors.verticalCenter: navItem.verticalCenter
                                width: Style.iconSizeXS
                                height: Style.iconSizeXS
                                source: root.isExpanded(model.id)
                                    ? "qrc:/" + Style.getIconPath("Icons/Down", Icon.State.On, Icon.Mode.Normal)
                                    : "qrc:/" + Style.getIconPath("Icons/Right", Icon.State.On, Icon.Mode.Normal)
                                sourceSize.width: width
                                sourceSize.height: height
                            }

                            // In the compact mode the mark sits on the corner of the icon
                            Rectangle {
                                objectName: "RequiredMark"
                                visible: root.compact && (navDelegate.__hasMissingFields || navDelegate.__hasUnsaved)
                                anchors.top: navItem.top
                                anchors.topMargin: Style.marginXS
                                anchors.right: navItem.right
                                anchors.rightMargin: Style.marginXS
                                width: Style.marginS
                                height: width
                                radius: width / 2
                                color: navDelegate.__hasMissingFields ? Style.errorTextColor : Style.attentionColor
                            }

                            ClickArea {
                                id: navMouseArea

                                anchors.fill: parent

                                onContainsMouseChanged: navDelegate.updateTooltip()

                                onClicked: {
                                    if (navDelegate.__isParentWithSubs) {
                                        var wasExpanded = root.isExpanded(model.id)
                                        root.toggleExpanded(model.id)

                                        if (!wasExpanded) {
                                            var targetSubIndex = root.pagesModel.get(model.index).submenuVisited
                                                ? root.getLastSubPageIndex(model.id)
                                                : root.getFirstSubPageIndex(model.id)

                                            if (targetSubIndex >= 0) {
                                                root.activatePage(targetSubIndex)
                                                return
                                            }
                                        } else {
                                            // Collapsing keeps the shown page: a parent has no content of its own
                                            return
                                        }
                                    }

                                    root.activatePage(model.index)
                                }
                            }
                        }
                    }
                }
            }
        }

        CustomScrollbar {
            id: sidebarScrollbar;

            anchors.right: parent.right;
            anchors.top: sidebarFlickable.top;
            anchors.bottom: sidebarFlickable.bottom;

            secondSize: Style.marginS;
            targetItem: sidebarFlickable;
        }
    }

    Rectangle {
        id: separator;

        anchors.top: parent.top;
        anchors.bottom: parent.bottom;
        anchors.left: sidebarPanel.right;
        anchors.leftMargin: root.mainMargin;

        visible: !root.tabsOnTop;
        width: 1;
        color: Style.borderColor;
        opacity: 0.5
    }

    // The tabs: the name of a page, its badge and its marks; the current one is underlined
    Item {
        id: tabBar;

        objectName: "PageTabs";
        anchors.top: parent.top;
        anchors.left: parent.left;
        anchors.right: parent.right;
        anchors.leftMargin: root.mainMargin;
        anchors.rightMargin: root.mainMargin;

        visible: root.tabsOnTop;
        height: root.tabsOnTop ? Style.controlHeightM + Style.marginS : 0;
        clip: true;

        Row {
            id: tabRow;

            anchors.top: parent.top;
            anchors.bottom: parent.bottom;
            spacing: Style.marginXS;

            Repeater {
                model: root.tabsOnTop ? root.pagesModel : 0;

                delegate: Item {
                    id: tabDelegate;

                    objectName: "Tab_" + model.id;

                    readonly property bool __isSelected: root.currentIndex === model.index || root.__currentParentId === model.id;
                    readonly property bool __hasMissingFields: model.missingFields !== undefined && model.missingFields !== "";
                    readonly property bool __hasUnsaved: model.unsaved === true;

                    visible: !model.isSubpage;
                    width: visible ? tabContent.width + 2 * Style.marginM : 0;
                    height: tabRow.height;

                    Row {
                        id: tabContent;

                        anchors.centerIn: parent;
                        spacing: Style.marginXS;

                        Text {
                            anchors.verticalCenter: parent.verticalCenter;
                            text: model.name;
                            font.family: Style.fontFamily;
                            font.pixelSize: Style.fontSizeM;
                            font.bold: tabDelegate.__isSelected;
                            color: tabDelegate.__isSelected ? Style.textColor : Style.subtitleColor;
                        }

                        Text {
                            objectName: "TabBadge";
                            visible: model.badge !== undefined && model.badge !== "";
                            anchors.verticalCenter: parent.verticalCenter;
                            text: model.badge !== undefined ? model.badge : "";
                            font.family: Style.fontFamily;
                            font.pixelSize: Style.fontSizeS;
                            color: Style.subtitleColor;
                        }

                        Rectangle {
                            objectName: "UnsavedMark";
                            visible: tabDelegate.__hasUnsaved;
                            anchors.verticalCenter: parent.verticalCenter;
                            width: Style.marginS;
                            height: width;
                            radius: width / 2;
                            color: Style.attentionColor;
                        }

                        Rectangle {
                            objectName: "RequiredMark";
                            visible: tabDelegate.__hasMissingFields;
                            anchors.verticalCenter: parent.verticalCenter;
                            width: Style.marginS;
                            height: width;
                            radius: width / 2;
                            color: Style.errorTextColor;
                        }
                    }

                    Rectangle {
                        anchors.left: parent.left;
                        anchors.right: parent.right;
                        anchors.bottom: parent.bottom;
                        height: 2;
                        visible: tabDelegate.__isSelected;
                        color: Style.imagingToolsAccentColor;
                    }

                    MouseArea {
                        id: tabMouseArea;

                        objectName: "MouseArea";
                        anchors.fill: parent;
                        hoverEnabled: true;
                        cursorShape: Qt.PointingHandCursor;

                        onContainsMouseChanged: {
                            if (tabMouseArea.containsMouse && tabDelegate.__hasMissingFields) {
                                root.showNavTooltip(tabMouseArea, qsTr("Required fields are not filled in: %1").arg(model.missingFields));
                            }
                            else if (tabMouseArea.containsMouse && tabDelegate.__hasUnsaved) {
                                root.showNavTooltip(tabMouseArea, qsTr("The changes are not saved"));
                            }
                            else {
                                navTooltip.hide();
                            }
                        }

                        onClicked: {
                            root.activatePage(model.index);
                        }
                    }
                }
            }
        }

        Rectangle {
            anchors.left: parent.left;
            anchors.right: parent.right;
            anchors.bottom: parent.bottom;
            height: 1;
            color: Style.borderColor;
        }
    }

    // The subpages of the tab shown: a second, smaller row, shown when the tab has two subpages or more
    Item {
        id: subTabBar;

        objectName: "PageSubTabs";
        anchors.top: tabBar.bottom;
        anchors.left: parent.left;
        anchors.right: parent.right;
        anchors.leftMargin: root.mainMargin;
        anchors.rightMargin: root.mainMargin;

        readonly property bool shown: root.tabsOnTop && root.__subPageCount(root.__currentParentId) > 1;

        visible: subTabBar.shown;
        height: subTabBar.shown ? Style.controlHeightM : 0;
        clip: true;

        Row {
            id: subTabRow;

            anchors.top: parent.top;
            anchors.topMargin: Style.marginXS;
            anchors.bottom: parent.bottom;
            spacing: Style.marginXS;

            Repeater {
                model: root.tabsOnTop ? root.pagesModel : 0;

                delegate: Rectangle {
                    id: subTabDelegate;

                    objectName: "SubTab_" + model.id;

                    readonly property bool __isSelected: root.currentIndex === model.index;

                    visible: model.isSubpage && model.parentId === root.__currentParentId;
                    width: visible ? subTabText.implicitWidth + 2 * Style.marginM : 0;
                    height: subTabRow.height - Style.marginXS;
                    radius: Style.radiusM;
                    color: subTabDelegate.__isSelected ? Style.selectedColor
                        : subTabMouseArea.containsMouse ? Style.hover : "transparent";

                    Row {
                        anchors.centerIn: parent;
                        spacing: Style.marginXS;

                        Text {
                            id: subTabText;

                            anchors.verticalCenter: parent.verticalCenter;
                            text: model.name;
                            font.family: Style.fontFamily;
                            font.pixelSize: Style.fontSizeS;
                            color: Style.textColor;
                        }

                        Text {
                            visible: model.badge !== undefined && model.badge !== "";
                            anchors.verticalCenter: parent.verticalCenter;
                            text: model.badge !== undefined ? model.badge : "";
                            font.family: Style.fontFamily;
                            font.pixelSize: Style.fontSizeS;
                            color: Style.subtitleColor;
                        }

                        Rectangle {
                            objectName: "UnsavedMark";
                            visible: model.unsaved === true;
                            anchors.verticalCenter: parent.verticalCenter;
                            width: Style.marginS;
                            height: width;
                            radius: width / 2;
                            color: Style.attentionColor;
                        }
                    }

                    MouseArea {
                        id: subTabMouseArea;

                        anchors.fill: parent;
                        hoverEnabled: true;
                        cursorShape: Qt.PointingHandCursor;
                        onClicked: {
                            root.activatePage(model.index);
                        }
                    }
                }
            }
        }
    }

    // Names of the pages in the compact mode.
    CustomTooltip {
        id: navTooltip;

        z: 10;
        fitToTextWidth: true;
    }

    Item {
        anchors.left: root.tabsOnTop ? parent.left : separator.right;
        anchors.top: root.tabsOnTop ? subTabBar.bottom : parent.top;
        anchors.bottom: parent.bottom;
        anchors.right: parent.right;

        Repeater {
            id: bodyRepeater;

            anchors.fill: parent;

            model: root.pagesModel;

            delegate: PageLoader {
                id: bodyLoader;

                anchors.fill: parent;

                active: model.loaded === true;
                sourceComponent: model.SourceComponent;

                current: active && root.currentIndex === model.index;
                opacity: visible ? 1.0 : 0.0;

                onLoaded: {
                    root.pageLoaded(model.index, item, model.id);
                }

                onStatusChanged: {
                    if (status === Loader.Error){
                        console.error("Unable to load component: ", bodyLoader.source);
                    }
                }
            }
        }
    }
}
