// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcontrols 1.0

/**
 * SimpleCollectionPage
 *
 * Generic CRUD page for a flat list: checkbox multiselect, search filter,
 * Create/Edit/Remove header buttons and create/edit sub-pages driven by a
 * CollectionDocumentManager.
 *
 * A subclass supplies the entity-specific wiring and nothing else - see
 * TenantRolesPage / TenantGroupsPage for the minimal shape, TenantMembersPage
 * for one that also replaces the delegate and the header buttons.
 *
 * Rows come from exactly one of:
 *   - `dataProvider` - a FilterableSelectDataProvider; this page drives
 *     fetch/fetchMore/retry and reflects its loading and error state.
 *   - `listModel` - a model the subclass builds and refreshes itself. Note
 *     that `refresh()` does nothing in this mode; the subclass owns reloading.
 *     An array of rows is filtered by the text of the filter in its columns,
 *     unless the subclass filters it itself (`filtersListModel: false`).
 *
 * It also implements the `actionHandler` interface expected by
 * SimpleCollectionItemDelegateBase (canManage/canEdit/canDelete, openEdit,
 * confirmRemoveItems).
 */
ViewBase {
	id: root

	commandsPanelVisible: false
	contentColor: Style.baseColor
	property var stateManager: null
	// Not used by this page; declared here because the whole page family is
	// wired the same way by its host and every subclass reads it.
	property var apiClient: null

	// --- entity-specific configuration ---
	property string entityName: "Item"
	property string entityNamePlural: "Items"
	property string listHeaderTitle: ""
	property string descriptionText: ""
	property string createButtonText: ""
	property string emptyText: ""
	property string filterPlaceholder: ""
	property string deleteSingleTitle: ""
	property string deleteMultipleTitle: ""
	// What a deletion means for others, shown in the question before it
	property string deleteNote: ""

	// --- backend configuration ---
	property var documentManager: null
	property string objectTypeId: ""
	property var listModel: null
	property Component delegateComponent: null
	// Standard table instead of `delegateComponent` (see SimpleCollectionTable)
	property var columnIds: []
	property var columnNames: []
	// The share of the width of each column (see SimpleCollectionTable)
	property var columnWidthPercents: []
	property var columnDelegateIds: []
	property var columnDelegateComponents: []
	property Component headerButtonsComponent: null
	property Component listOptionsComponent: null
	property bool canOpenItems: canEdit
	property bool useOpenItemForButton: false
	property string openItemButtonText: qsTr("Edit")
	property bool listLoading: dataProvider ? dataProvider.isInitialLoading : false
	property string listError: dataProvider && dataProvider.error ? (dataProvider.error.message || qsTr("Error loading items")) : ""
	property Component customEditorComponent: null
	// A dialog creates and edits the items instead of an editor page; it is opened with {"itemId": id}, "" for a new item
	property Component editorDialogComponent: null
	// The dialog opens in place of the list, under the path of the header, instead of over the window (InPlaceDialogHost)
	property bool editorDialogInPlace: false
	// The parameters of the dialog opened in place, and its host while it is shown
	property var __inPlaceDialogParameters: ({})
	property var __inPlaceDialogHost: null
	property bool showCreateButton: true
	property var managePermissionIds: []
	property var createPermissionIds: []
	property var editPermissionIds: []
	property var deletePermissionIds: []

	// The editor that shows this page's headers in its own header (TenantEditor); null shows them here.
	// It is told by updateSubHeaders() when editorOpen or editorTitle change.
	property var headerHost: null
	// The editor that shows the create/edit editor of this page over its own sections (TenantEditor); null opens it in this page.
	// It provides openSectionEditor(editorComponent) returning the editor and closeSectionEditor(editor).
	property var editorHost: null
	readonly property bool editorOpen: !root.__onListPage || root.__hostedEditor !== null
	// Title of the open create/edit editor, empty on the list
	property string editorTitle: ""
	// The title of the editor of a new item; empty for "Create New <entityName>"
	property string createTitle: ""

	onEditorOpenChanged: {
		if (!root.editorOpen)
			root.editorTitle = ""
		if (root.headerHost)
			root.headerHost.updateSubHeaders()
	}
	onEditorTitleChanged: {
		if (root.headerHost)
			root.headerHost.updateSubHeaders()
	}

	// Closes the open editor asking about its unsaved changes: callback(true) once the list is shown,
	// callback(false) when the user keeps the editor
	function requestCloseEditor(callback) {
		if (!root.editorOpen) {
			callback(true)
			return
		}
		if (root.__activeShellView && root.__activeShellView.state === "content") {
			root.__activeShellView.requestClose(callback)
			return
		}
		// A dialog in place may keep unsaved changes: it is asked first
		if (root.__inPlaceDialogHost) {
			root.__inPlaceDialogHost.requestClose(function(isClosed) {
				if (isClosed && root.editorOpen)
					root.__resetStackToList()
				callback(isClosed)
			})
			return
		}
		root.__resetStackToList()
		callback(true)
	}

	// Width of the centered content column; the table matches it.
	readonly property int contentWidth: Math.min(root.width - Style.marginXL * 2, Style.contentWidthMax)
	readonly property int contentLeftMargin: Math.max((root.width - root.contentWidth) / 2, Style.marginXL)

	// Width of a commands Flow laid out in one line, for its width: Math.min(commandsLineWidth(flow), contentWidth)
	function commandsLineWidth(flow) {
		var width = 0
		var count = 0
		for (var i = 0; i < flow.children.length; i++) {
			var child = flow.children[i]
			if (child.visible && child.width > 0) {
				width += child.width
				count++
			}
		}

		return count > 0 ? width + (count - 1) * flow.spacing : 0
	}

	function removeItems(ids) {
		console.warn("SimpleCollectionPage.removeItems() is not implemented; override it in the consumer.")
	}

	// Name of the only selected item as the first column shows it; empty for several items
	function selectedItemTitle() {
		var item = root.__selectedCount === 1 ? root.__findItemById(root.selectionManager.selectedIds[0]) : null
		var title = item && root.columnIds.length > 0 ? item[root.columnIds[0]] : ""
		return title ? String(title) : ""
	}

	function confirmRemoveItems(ids, itemTitle) {
		var singleItem = ids.length === 1 && itemTitle && itemTitle !== ""
		var title = singleItem ? root.__deleteSingleTitle : root.__deleteMultipleTitle
		var message = singleItem
			? qsTr("Are you sure you want to delete \"%1\"? This action cannot be undone.").arg(itemTitle)
			: qsTr("Are you sure you want to delete %1 selected item(s)? This action cannot be undone.").arg(ids.length)
		if (root.deleteNote !== "")
			message += "\n\n" + root.deleteNote
		ModalDialogManager.showConfirmationDialog(title, message, function(result) {
			if (result === Enums.yes) {
				root.removeItems(ids)
				if (root.selectionManager)
					root.selectionManager.clear()
			}
		}, true)
	}

	// Row of the standard table for a list item; null takes the item's own fields of the columns
	function createRow(item) {
		return null
	}

	// Text of a TextParam carried in the parameters of a list item
	function parameterText(item, parameterId) {
		var parameters = item && item.parameters ? item.parameters : []
		var count = parameters.count !== undefined ? parameters.count : parameters.length
		for (var i = 0; i < count; i++) {
			var parameter = parameters.get ? parameters.get(i) : parameters[i]
			if (parameter && parameter.id === parameterId) {
				var raw = parameter.data || ""
				if (raw === "")
					return ""
				var parsed = JSON.parse(raw)
				return parsed && parsed.text !== undefined ? String(parsed.text) : ""
			}
		}
		return ""
	}

	function updateGui() {}
	function updateModel() {}

	// Reloads through `dataProvider`. A `listModel`-driven subclass reloads
	// itself and can leave this alone.
	function refresh() {
		root.__refreshScheduled = false
		if (!root.visible) {
			root.__refreshPending = true
			return
		}
		if (dataProvider)
			dataProvider.fetch(__lastFilterText)
	}

	// Override in subcomponents to provide entity-specific document name resolution
	property var documentNameFields: ["m_name"]

	function resolveDocumentName(documentId) {
		var view = root.documentManager.getDocumentViewInstance(documentId, "")
		if (view && view.model) {
			for (var i = 0; i < root.documentNameFields.length; i++) {
				var field = root.documentNameFields[i]
				if (view.model[field])
					return view.model[field]
			}
		}
		return ""
	}

	function popEditor() {
		__resetStackToList()
		root.__activeShellView = null
	}

	// --- internal state ---
	property string __editItemId: ""
	property bool __isCreating: false
	property var __activeShellView: null
	// The editor shown by editorHost
	property var __hostedEditor: null

	Component.onDestruction: {
		root.__closeHostedEditor()
	}

	// Public - read by actionHandler consumers such as SimpleCollectionItemDelegateBase.
	readonly property bool canManage: stateManager
		? (managePermissionIds.length > 0
			? stateManager.hasAnyPermission(managePermissionIds)
			: stateManager.canManageMembers)
		: false

	function __resolveCommandPermission(permissionIds, fallbackValue) {
		if (!stateManager)
			return false
		if (permissionIds && permissionIds.length > 0)
			return stateManager.hasAnyPermission(permissionIds)
		return fallbackValue
	}

	readonly property bool canCreate: __resolveCommandPermission(createPermissionIds, canManage)
	readonly property bool canEdit: __resolveCommandPermission(editPermissionIds, canManage)
	readonly property bool canDelete: __resolveCommandPermission(deletePermissionIds, canManage)

	readonly property int __selectedCount: selectionManager ? selectionManager.selectedIds.length : 0
	readonly property bool __onListPage: collectionStackView.currentIndex === 0
	readonly property bool __useDefaultButtons: !headerButtonsComponent

	property var selectionManager: null
	property string __lastFilterText: ""
	property var __listItems: []
	property bool __refreshPending: false

	// Exactly one of listModel/dataProvider should be set; listModel wins if both are (see __warnIfMisconfigured).
	readonly property var effectiveModel: root.listModel ? root.__filteredList(root.listModel, root.__lastFilterText) : root.__listItems

	// False when the subclass applies the filter to its listModel itself
	property bool filtersListModel: true

	// The rows of an array whose shown columns contain the text; a ListModel is left as it is
	function __filteredList(model, text) {
		var lowerText = text ? text.trim().toLowerCase() : ""
		if (!root.filtersListModel || lowerText === "" || model.count !== undefined || model.length === undefined)
			return model
		var result = []
		for (var i = 0; i < model.length; i++) {
			var row = model[i]
			for (var c = 0; c < root.columnIds.length; c++) {
				var value = row ? row[root.columnIds[c]] : undefined
				if (value !== undefined && value !== null && String(value).toLowerCase().indexOf(lowerText) >= 0) {
					result.push(row)
					break
				}
			}
		}
		return result
	}

	function __findItemById(id) {
		var items = root.effectiveModel
		if (!items)
			return null
		var count = items.count !== undefined ? items.count : items.length
		for (var i = 0; i < count; i++) {
			var item = items.get ? items.get(i) : items[i]
			if (item && item.id === id)
				return item
		}
		return null
	}

	function __warnIfMisconfigured() {
		if (root.listModel && root.dataProvider)
			console.warn("SimpleCollectionPage: both listModel and dataProvider are set - listModel wins and dataProvider results are ignored.")
	}

	// A read from the start asked and not done yet: the changes of one moment (a new provider, organization, filter)
	// read the list once. A subclass checks it, so a reload of the kept rows does not go along with this read
	property bool __refreshScheduled: false

	function scheduleRefresh() {
		if (root.__refreshScheduled)
			return
		root.__refreshScheduled = true
		Qt.callLater(root.__runScheduledRefresh)
	}

	// Done already when refresh() was called meanwhile
	function __runScheduledRefresh() {
		if (root.__refreshScheduled)
			root.refresh()
	}

	property var dataProvider: null
	onListModelChanged: __warnIfMisconfigured()
	// The rows of the new provider are taken at once, so none of its answers is missed; it reads after the bindings settled
	onDataProviderChanged: {
		__warnIfMisconfigured()
		root.__listItems = root.dataProvider ? root.dataProvider.items : []
		if (root.dataProvider)
			root.scheduleRefresh()
	}
	// Deferred like the reloads of the subclasses, so a page shown and changed in one step reads its list once
	onVisibleChanged: {
		if (root.visible && root.__refreshPending) {
			root.__refreshPending = false
			Qt.callLater(root.refresh)
		}
	}
	readonly property string filterText: __lastFilterText

	// The rows are taken whether the page is shown or not: they are what the provider holds, reading them costs nothing
	Connections {
		target: root.dataProvider
		function onDataChanged() {
			root.__listItems = root.dataProvider.items
		}
	}

	// --- derived display strings ---
	readonly property string __listTitle: listHeaderTitle.length > 0 ? listHeaderTitle : entityNamePlural
	readonly property string __createBtnText: createButtonText.length > 0 ? createButtonText : qsTr("Create %1").arg(entityName)
	readonly property string __emptyText: emptyText.length > 0 ? emptyText : qsTr("No %1 found.").arg(entityNamePlural.toLowerCase())
	readonly property string __filterPlaceholder: filterPlaceholder.length > 0 ? filterPlaceholder : qsTr("Filter %1...").arg(entityNamePlural.toLowerCase())
	readonly property string __deleteSingleTitle: deleteSingleTitle.length > 0 ? deleteSingleTitle : qsTr("Delete %1").arg(entityName)
	readonly property string __deleteMultipleTitle: deleteMultipleTitle.length > 0 ? deleteMultipleTitle : qsTr("Delete %1").arg(entityNamePlural)

	// --- stack navigation helpers ---
	function __resetStackToList() {
		root.__closeHostedEditor()
		stackViewHeader.popHeader()
		collectionStackView.previous()
		while (collectionStackView.count > 1)
			collectionStackView.removePage(collectionStackView.count - 1)
	}

	function __clearExtraPages() {
		root.__closeHostedEditor()
		while (collectionStackView.count > 1)
			collectionStackView.removePage(collectionStackView.count - 1)
	}

	function __closeHostedEditor() {
		if (!root.__hostedEditor)
			return
		var editor = root.__hostedEditor
		root.__hostedEditor = null
		if (root.editorHost)
			root.editorHost.closeSectionEditor(editor)
	}

	function __pushEditorPage() {
		var editorComponent = root.documentManager ? editorViewComponent : (root.customEditorComponent ? customEditorWrapperComponent : null)
		if (!editorComponent)
			return
		if (root.editorHost) {
			root.__hostedEditor = root.editorHost.openSectionEditor(editorComponent)
			return
		}
		collectionStackView.addPage(editorComponent)
		collectionStackView.next()
	}

	// Opens editorDialogComponent with its parameters: in a window, or in place of the list under the path of the header
	function openEditorDialog(parameters, title) {
		if (!root.editorDialogInPlace) {
			ModalDialogManager.openDialog(root.editorDialogComponent, parameters)
			return
		}
		__clearExtraPages()
		root.__isCreating = !parameters.itemId
		root.__inPlaceDialogParameters = parameters
		root.editorTitle = title
		stackViewHeader.addHeader(root.__isCreating ? "create" : "edit", title)
		var editorComponent = inPlaceDialogComponent
		if (root.editorHost) {
			root.__hostedEditor = root.editorHost.openSectionEditor(editorComponent)
			return
		}
		collectionStackView.addPage(editorComponent)
		collectionStackView.next()
	}

	function openCreate() {
		if (root.editorDialogComponent) {
			root.openEditorDialog({"itemId": ""}, root.createTitle !== "" ? root.createTitle : qsTr("Create New %1").arg(root.entityName))
			return
		}
		__clearExtraPages()
		root.__isCreating = true
		root.editorTitle = root.createTitle !== "" ? root.createTitle : qsTr("Create New %1").arg(root.entityName)
		stackViewHeader.addHeader("create", root.editorTitle)
		__pushEditorPage()
	}

	// A double-clicked row of the table; pages with rows that are not documents override it
	function openItem(itemId) {
		var item = root.__findItemById(itemId)
		if (item && root.canEdit && (root.documentManager || root.customEditorComponent || root.editorDialogComponent))
			root.__openEdit(itemId, item.title || item.id || "", item.description || "")
	}

	function openEdit(itemId, itemName, itemDescription) {
		__openEdit(itemId, itemName, itemDescription)
	}

	function __openEdit(itemId, itemName, itemDescription) {
		if (root.editorDialogComponent) {
			root.openEditorDialog({"itemId": itemId}, itemName || qsTr("Edit %1").arg(root.entityName))
			return
		}
		root.__editItemId = itemId
		root.__isCreating = false
		__clearExtraPages()
		root.editorTitle = itemName || qsTr("Edit %1").arg(root.entityName)
		stackViewHeader.addHeader("edit", root.editorTitle)
		__pushEditorPage()
	}

	Connections {
		target: root.documentManager
		function onDocumentSaved(documentId) {
			if (!root.dataProvider || !root.dataProvider.followsCollectionChanges)
				root.refresh()
		}
		function onDocumentNameChanged(documentId, oldName, newName) {
			// A new document has no name yet; keep the "Create New ..." title
			if (!newName || newName === "")
				return
			stackViewHeader.setHeaderName("edit", newName)
			stackViewHeader.setHeaderName("create", newName)
			if (root.editorOpen)
				root.editorTitle = newName
		}
	}

	// --- UI ---
	// A document editor takes the whole width, so its header starts at the left above it; over the list the title lines
	// up with the centered column (a header pads its name by marginXS)
	readonly property bool __wideHeader: !root.__onListPage && !!root.documentManager

	StackViewHeader {
		id: stackViewHeader
		anchors.top: parent.top
		anchors.left: parent.left
		anchors.leftMargin: root.__wideHeader ? Style.marginM : root.contentLeftMargin - (root.__onListPage ? Style.marginXS : 0)
		width: root.__wideHeader ? root.width - Style.marginM - Style.marginL : root.contentWidth + (root.__onListPage ? Style.marginXS : 0)
		height: visible ? Style.controlHeightL : 0
		visible: !root.headerHost
		initialItemTitleVisible: true

		onCloseClicked: {
			if (root.__activeShellView
					&& root.__activeShellView.state === "content") {
				root.__activeShellView.closeDocument()
			} else {
				collectionStackView.previous()
				stackViewHeader.popHeader()
			}
		}

		onHeaderItemClicked: {
			if (collectionStackView.currentIndex <= index)
				return
			if (root.__activeShellView
					&& root.__activeShellView.state === "content") {
				root.__activeShellView.closeDocument()
				return
			}
			while (collectionStackView.currentIndex > index) {
				collectionStackView.previous()
				stackViewHeader.popHeader()
			}
		}

		Component.onCompleted: {
			stackViewHeader.addHeader("list", root.__listTitle)
		}
	}

	// The commands share the line of the header while both fit, and go under it otherwise
	readonly property real __commandsWidth: !root.__onListPage ? 0
		: root.__useDefaultButtons ? defaultCommands.width : customHeaderButtonsLoader.width
	readonly property real __commandsHeight: root.__useDefaultButtons ? defaultCommands.height : customHeaderButtonsLoader.height
	// With the headers shown by headerHost the commands share the line of the search box instead
	readonly property bool __commandsInFilterRow: !!root.headerHost && root.__commandsWidth > 0
		&& root.__commandsWidth + Style.marginL + Style.sizeHintXXS <= root.contentWidth
	readonly property bool __commandsBelow: root.__commandsWidth > 0
		&& (root.headerHost ? !root.__commandsInFilterRow : stackViewHeader.implicitContentWidth + Style.marginL + root.__commandsWidth > root.contentWidth)

	// The line the commands are centered on: the header, or the search box of the table when headerHost shows the headers
	Item {
		id: commandsRow
		anchors.top: root.headerHost ? collectionStackView.top : stackViewHeader.top
		anchors.topMargin: root.headerHost ? Style.marginM : 0
		anchors.left: stackViewHeader.left
		anchors.right: stackViewHeader.right
		height: root.headerHost ? Style.controlHeightM : Style.controlHeightL
	}

	Item {
		id: commandsLine
		anchors.top: stackViewHeader.bottom
		anchors.left: stackViewHeader.left
		anchors.right: stackViewHeader.right
		height: root.__commandsBelow ? root.__commandsHeight + Style.marginS : 0
	}

	Flow {
		id: defaultCommands
		anchors.right: stackViewHeader.right
		width: Math.min(root.commandsLineWidth(defaultCommands), root.contentWidth)
		// One top anchor: switching between top and verticalCenter set both for a moment and stretched the height
		anchors.top: root.__commandsBelow ? commandsLine.top : commandsRow.top
		anchors.topMargin: root.__commandsBelow ? 0 : (commandsRow.height - defaultCommands.height) / 2
		spacing: Style.marginS
		visible: root.__onListPage && root.__useDefaultButtons

		// The texts stand in the middle of the options beside them
		readonly property real textHeight: Math.max(editBtn.implicitHeight, listOptionsLoader.item ? listOptionsLoader.height : 0)

		Loader {
			id: listOptionsLoader
			sourceComponent: root.listOptionsComponent
			visible: item !== null
		}

		// The commands are buttons: Remove and Edit act on the selected rows, Create is the main action of the list
		Button {
			id: removeBtn
			objectName: "CollectionRemoveButton"
			visible: root.canDelete
			text: qsTr("Remove")
			enabled: root.__selectedCount > 0 && root.canDelete
			onClicked: {
				if (!root.canDelete || root.__selectedCount === 0)
					return

				root.confirmRemoveItems(root.selectionManager.selectedIds.slice(), root.selectedItemTitle())
			}
		}

		Button {
			id: editBtn
			objectName: "CollectionEditButton"
			visible: root.canOpenItems
			text: root.openItemButtonText
			enabled: root.__selectedCount === 1 && root.canOpenItems
			onClicked: {
				var selId = root.selectionManager.selectedIds[0]
				if (root.useOpenItemForButton) {
					root.openItem(selId)
					return
				}
				var item = root.__findItemById(selId)
				if (item)
					root.__openEdit(selId, item.title || item.id || "", item.description || "")
			}
		}

		Button {
			id: createBtn
			objectName: "CollectionCreateButton"
			visible: root.showCreateButton && root.canCreate
			variant: "primary"
			text: root.__createBtnText
			onClicked: {
				if (root.canCreate)
					root.openCreate()
			}
		}
	}

	Loader {
		id: customHeaderButtonsLoader
		visible: !!root.headerButtonsComponent && root.__onListPage
		anchors.right: stackViewHeader.right
		anchors.top: root.__commandsBelow ? commandsLine.top : commandsRow.top
		anchors.topMargin: root.__commandsBelow ? 0 : (commandsRow.height - customHeaderButtonsLoader.height) / 2
		sourceComponent: root.headerButtonsComponent
		property var page: root
	}

	BaseText {
		id: descriptionLabel
		objectName: "CollectionPageDescription"
		anchors.top: commandsLine.bottom
		anchors.topMargin: Style.marginS
		anchors.horizontalCenter: parent.horizontalCenter
		width: root.contentWidth
		visible: root.__onListPage && root.descriptionText.length > 0
		text: root.descriptionText
		font.pixelSize: Style.fontSizeM
		color: Style.subtitleColor
		wrapMode: Text.WordWrap
	}

	StackView {
		id: collectionStackView
		anchors.top: descriptionLabel.visible ? descriptionLabel.bottom : commandsLine.bottom
		anchors.topMargin: Style.marginS
		anchors.left: parent.left
		anchors.right: parent.right
		anchors.bottom: parent.bottom

		Component.onCompleted: {
			collectionStackView.addPage(listView)
		}
	}

	Component {
		id: listView

		SimpleCollectionTable {
			id: collectionTable
			canMoveColumns: true
			model: root.effectiveModel
			delegateComponent: root.delegateComponent
			columnIds: root.columnIds
			columnNames: root.columnNames
			columnWidthPercents: root.columnWidthPercents
			columnDelegateIds: root.columnDelegateIds
			columnDelegateComponents: root.columnDelegateComponents
			actionHandler: root
			emptyText: root.__emptyText
			filterPlaceholder: root.__filterPlaceholder
			filterRightInset: root.__commandsInFilterRow ? root.__commandsWidth + Style.marginL : 0
			initialLoading: root.listLoading
			loadingMore: root.dataProvider ? root.dataProvider.isPageLoading : false
			errorMessage: root.listError

			onFilterChanged: root.__lastFilterText = text
			onItemDoubleClicked: root.openItem(id)
			onFilterRequested: {
				if (root.dataProvider)
					root.dataProvider.fetch(text)
			}
			onLoadMoreRequested: {
				if (root.dataProvider)
					root.dataProvider.fetchMore()
			}
			onRetryRequested: {
				if (root.dataProvider)
					root.dataProvider.retry()
				else
					root.refresh()
			}

			Component.onCompleted: {
				root.selectionManager = collectionTable.selectionManager
			}
			Component.onDestruction: {
				if (root)
					root.selectionManager = null
			}
		}
	}

	// Same centered column as the document editors (SimpleDocumentEditorShell)
	Component {
		id: customEditorWrapperComponent

		// Centered in its own width: editorHost shows it wider than this page
		Item {
			id: customEditorWrapper

			Loader {
				anchors.top: parent.top
				anchors.bottom: parent.bottom
				anchors.horizontalCenter: parent.horizontalCenter
				width: Math.min(customEditorWrapper.width - Style.marginXL * 2, Style.contentWidthMax)

				sourceComponent: root.customEditorComponent
			}
		}
	}

	// The dialog of the items in place of the list: it goes back to the list once it is closed
	Component {
		id: inPlaceDialogComponent

		InPlaceDialogHost {
			id: inPlaceDialogHost

			objectName: "InPlaceDialogHost"

			Component.onCompleted: {
				root.__inPlaceDialogHost = inPlaceDialogHost
				inPlaceDialogHost.open(root.editorDialogComponent, root.__inPlaceDialogParameters)
			}

			Component.onDestruction: {
				if (root.__inPlaceDialogHost === inPlaceDialogHost)
					root.__inPlaceDialogHost = null
			}

			onClosed: root.popEditor()
		}
	}

	Component {
		id: editorViewComponent

		SimpleDocumentEditorShell {
			documentManager: root.documentManager
			objectTypeId: root.objectTypeId
			objectId: root.__isCreating ? "" : root.__editItemId
			createNew: root.__isCreating
			generateNewId: root.__isCreating
			activeShellTarget: root
			documentNameResolver: root.resolveDocumentName

			onClosed: root.__resetStackToList()
		}
	}
}
