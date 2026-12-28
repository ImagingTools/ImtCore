import QtQuick 2.12
import Qt5Compat.GraphicalEffects 6.0
import QtGraphicalEffects 1.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtcontrols 1.0
import imtgui 1.0

/*!
	\qmltype FilterableSelectPopup
	\inqmlmodule imtcolgui
	\brief Reusable filterable select popup for large remote datasets.

	Pure UI component — all data fetching, pagination, normalization and selection
	are handled by the injected \c dataProvider (FilterableSelectDataProvider).
	The popup works only with normalized JS objects \c { id, title, ... }.
	Selection state lives entirely in the DataProvider.

	Supports:
	- Debounced server-side search (300ms default)
	- Infinite scroll via dataProvider.fetchMore()
	- Single and multi selection (delegated to dataProvider)
	- Preselected IDs resolved via dataProvider.setPreselectedIds()
	- Injectable delegate component with explicit roles (\c idRole, \c textRole)
	- Keyboard navigation (↑↓ Enter Space Escape Tab)
	- Error display with click-to-retry
	- Split loading states (initial vs page loading)
	- Optional CheckBox selection mode (\c showCheckBox)
	- Optional separator lines between delegates (\c showSeparator)
	- Alternating row background (\c enableAlternating), replacing the separators
	- Customizable filter placeholder text (\c filterPlaceholder)
	- Optional selected items group at top with "Clear all" button (\c showSelectedGroup)
	- Optional header component above filter (\c headerComponent) for custom controls like type selectors
	- Optional footer component below the list (\c footerComponent), e.g. an apply button

	\sa FilterableSelectDataProvider, FilterableSelectGqlDataProvider
*/
PopupView {
	id: root

	// Test instrumentation: PopupView has no objectName of its own. Only one of these is ever open at a
	// time (it's a modal picker), so a generic name is unambiguous. Inert - no runtime/visual effect.
	objectName: "FilterableSelectPopup"

	width: root.embedded ? (parent ? parent.width : itemWidth) : (itemWidth + 2 * Style.marginL)
	height: root.embedded ? contentColumn.height : Math.min(contentColumn.height + 2 * Style.marginM, root.__maxPopupHeight)

	// --- Data Controller (dependency injection) ---
	property QtObject dataProvider: null

	// --- Configuration ---
	property int debounceInterval: 500

	// --- Delegate roles ---
	property string idRole: "id"
	property string textRole: "title"

	// --- Visual ---
	property int itemWidth: Style.sizeHintXXS
	// Compact rows, as VS Code pickers.
	property int itemHeight: Style.controlHeightS + Style.spacingXS
	property int maxVisibleItems: 8
	property int textSize: Style.fontSizeM
	property string fontColor: Style.textColor

	// --- Selection ---
	property var preselectedIds: []
	property var knownItems: []

	// --- CheckBox mode ---
	property bool showCheckBox: false

	// --- Rows taken already, {id: true} ---
	// Shown ticked with lockedText in the CheckBox mode; neither a click nor a key changes them, and they are not in the selection.
	property var lockedIds: ({})
	property string lockedText: ""

	// --- Separator between delegates ---
	// Ignored while the zebra is on: alternating fills already separate the rows, and
	// drawing both makes the list look ruled.
	property bool showSeparator: false

	// --- Alternating row background, following the table views ---
	property bool enableAlternating: (Style.enableAlternating !== undefined && Style.enableAlternating !== null)
		? Style.enableAlternating
		: true
	property color alternatingColor: Style.backgroundColor2
	property color hoverColor: Style.hover
	property color selectedRowColor: Style.selectedColor

	readonly property bool separatorVisible: root.showSeparator && !root.enableAlternating

	/*!
		Background of a row, by the same priority the table rows use: selected, then
		hovered or keyboard-focused, then the zebra stripe. Call it from an overriding
		\c delegate that paints its own background.
		\param index The index in the displayed list.
		\param hovered Whether the pointer is over the row.
		\param selected Whether the row is the selected one.
	*/
	function rowBackgroundColor(index, hovered, selected){
		if (selected){
			return root.selectedRowColor
		}
		if (hovered || root.focusedIndex === index){
			return root.hoverColor
		}
		if (root.enableAlternating && (index % 2 === 1)){
			return root.alternatingColor
		}
		return "transparent"
	}

	// --- Filter field placeholder ---
	property string filterPlaceholder: qsTr("Filter...")
	property string emptyText: qsTr("No items found")
	// Shown instead while no filter is typed
	property string nothingToChooseText: ""

	// --- Corner radius of the filter field ---
	property int filterRadius: Style.radiusL

	// --- Optional header component (rendered above filter field) ---
	property Component headerComponent: null

	// --- Optional footer component (rendered below the list, e.g. an apply button) ---
	// A footer with a 'keyboardItem' (a Button) joins the Tab cycle after the list; Return and Space press it.
	property Component footerComponent: null

	// --- Selected items group at top ---
	property bool showSelectedGroup: false

	// Review the local selection in place of remote results, including items from other pages.
	property bool selectionOnly: false
	property string selectionCaption: ""
	readonly property var displayItems: !root.dataProvider ? [] : root.selectionOnly ? root.dataProvider.getSelectedItems() : root.dataProvider.items

	onSelectionOnlyChanged: {
		root.__clearAllFocusIndicators()
		if (!root.dataProvider){
			root.__setRowCount(0)
			return
		}
		if (root.selectionOnly){
			root.__internal.resultsY = popupListView.contentY
			loadingOverlay.stop()
		}
		else if (root.dataProvider.isInitialLoading){
			loadingOverlay.start()
		}
		root.__showFromTop()
		// JQML may update the displayItems binding after this handler.
		root.__setRowCount(root.selectionOnly ? root.dataProvider.getSelectedItems().length : root.dataProvider.items.length)
		if (root.selectionOnly){
			filterField.setFocus(false)
			root.forceActiveFocus()
			root.focusedIndex = popupListView.itemCount > 0 ? 0 : -1
		}
		else {
			root.__internal.restoredContentY = root.__internal.resultsY
			__restoreScrollTimer.restart()
			root.__focusFilter()
		}
	}

	// --- Max height for selected group (in items) before scrolling ---
	property int maxSelectedGroupItems: 4

	// --- Private: max popup height (screen height minus margins) ---
	property int __maxPopupHeight: ModalDialogManager.activeView ? Math.min(600, ModalDialogManager.activeView.height - 2 * Style.marginL) : 600

	onXChanged: root.__clampToHost()
	onYChanged: root.__clampToHost()
	onWidthChanged: root.__clampToHost()
	onHeightChanged: root.__clampToHost()

	// Callers place the popup at the anchor point; keep it inside the window.
	function __clampToHost(){
		if (root.embedded || !ModalDialogManager.activeView){
			return
		}

		let maxX = ModalDialogManager.activeView.width - root.width - Style.marginL
		if (root.x > maxX){
			root.x = Math.max(Style.marginL, maxX)
		}

		let maxY = ModalDialogManager.activeView.height - root.height - Style.marginL
		if (root.y > maxY){
			root.y = Math.max(Style.marginL, maxY)
		}
	}

	// --- Private: fixed height of the list stage ---
	// Loading / empty / error / results all reserve this SAME height regardless of
	// how many rows actually load - so the popup never resizes once opened. An
	// animated transition was tried first, but the popup opening at one size and
	// then visibly resizing shortly after (open then shrink/grow) reads as an
	// unstable window even when the resize itself is eased - a fixed stage removes
	// the resize entirely instead of smoothing it. When there are fewer results than
	// maxVisibleItems the list simply leaves blank space below, the same tradeoff
	// any fixed-height dropdown/autocomplete makes.
	// The selected group takes its place from the list, so ticking rows does not resize the popup either.
	readonly property int __listStageHeight: root.maxVisibleItems > 0
		? (root.embedded ? root.maxVisibleItems * root.itemHeight
			: Math.max(2 * root.itemHeight, root.__stageHeight - (selectedGroup.visible ? selectedGroup.height + contentColumn.spacing : 0)))
		: 200

	// --- Private: the list and the selected group together ---
	readonly property int __stageHeight: Math.min(root.maxVisibleItems * root.itemHeight, root.__maxPopupHeight - root.__reservedHeight)

	// --- Private: the selected group without its rows: caption, separator and spacings ---
	readonly property int __selectedGroupChromeHeight: Style.controlHeightS + 2 * selectedGroup.spacing + 1 + contentColumn.spacing

	// --- Private: selected rows shown before the group scrolls; the list keeps three rows under it ---
	readonly property int __selectedGroupRows: root.embedded || root.maxVisibleItems <= 0 ? root.maxSelectedGroupItems
		: Math.max(1, Math.min(root.maxSelectedGroupItems, Math.floor((root.__stageHeight - 3 * root.itemHeight - root.__selectedGroupChromeHeight) / root.itemHeight)))

	// --- Private: everything but the stage; on a short window the list gives way, so the footer (e.g. an apply button) stays reachable ---
	readonly property int __reservedHeight: 2 * Style.marginM
		+ (headerLoader.visible ? headerLoader.height + contentColumn.spacing : 0)
		+ filterField.height + contentColumn.spacing
		+ (footerLoader.visible ? footerLoader.height + contentColumn.spacing : 0)

	// --- Private: floor so loading/empty/error still show something in embedded
	// "-1" mode when there are (as yet) zero rows to size against ---
	readonly property int __placeholderMinHeight: 100

	// --- Private: suppress selectionChanged during initialization ---
	property bool __initializing: false
	// --- Private: tracks whether started() has been called (popup is open) ---
	property bool __started: false

	onDataProviderChanged: {
		if (root.__started && root.dataProvider) {
			root.selectionOnly = false
			for (var i = 0; i < root.knownItems.length; i++) {
				var item = root.knownItems[i]
				root.dataProvider.addKnownItem(item.id, item)
			}
			root.dataProvider.setPreselectedIds(root.preselectedIds)
			root.dataProvider.fetch("")
		}
	}

	// --- Embedded mode (no own background/shadow, parent provides chrome) ---
	property bool embedded: false

	// --- Injectable delegate ---
	property Component delegate: Component {
		PopupMenuDelegate {
			id: rowDelegate

			width: root.itemWidth

			height: root.itemHeight

			// Test instrumentation: PopupMenuDelegate.qml hardcodes objectName: "PopupMenuDelegate" on
			// every instance (identical for every row, not text/index-derived), and this popup has no
			// separate "OK"/confirm button - a single click on a row toggles its selection immediately.
			// Without a per-row objectName there was no way to address a SPECIFIC row at all. Inert -
			// overrides the base's objectName binding, no runtime/visual effect.
			objectName: "FilterableSelectItem_" + model.index

			readonly property bool locked: root.isItemLocked(root.getItemId(model.index))
			readonly property bool ticked: rowDelegate.locked || (root.dataProvider ? root.dataProvider.isItemSelected(root.getItemId(model.index)) : false)

			isSeparator: false

			text: root.showCheckBox ? "" : root.getItemText(model.index)

			// Painted by the row itself below, so the decorator adds nothing on top.
			selected: false
			highlighted: false

			onClicked: {
				root.handleItemClick(root.getItemId(model.index), model.index)
			}

			onEntered: {
				root.focusItem(model.index)
			}

			// The row paints its own state and handles its own pointer: the content
			// below sits above the delegate decorator, whose hover never fires then.
			Rectangle {
				anchors.fill: parent
				radius: Style.radiusM
				color: root.rowBackgroundColor(model.index,
					defaultRowMouseArea.containsMouse,
					root.dataProvider ? root.dataProvider.isItemSelected(root.getItemId(model.index)) : false)
			}

			MouseArea {
				id: defaultRowMouseArea

				anchors.fill: parent
				z: 20
				hoverEnabled: true
				cursorShape: rowDelegate.locked ? Qt.ArrowCursor : Qt.PointingHandCursor

				onEntered: {
					root.focusItem(model.index)
				}

				onClicked: {
					root.handleItemClick(root.getItemId(model.index), model.index)
				}
			}

			Row {
				z: 10
				anchors.verticalCenter: parent.verticalCenter
				anchors.left: parent.left
				anchors.leftMargin: Style.marginM
				anchors.right: parent.right
				anchors.rightMargin: Style.marginL
				spacing: Style.marginS
				visible: root.showCheckBox

				CheckBox {
					id: delegateCheckBox

					width: Style.itemSizeS
					height: Style.itemSizeS
					mainMargin: Style.marginM
					borderColor: Style.grayColor
					anchors.verticalCenter: parent.verticalCenter

					isActive: !rowDelegate.locked
					checkState: rowDelegate.ticked ? Qt.Checked : Qt.Unchecked

					function nextCheckState() {
						root.handleItemClick(root.getItemId(model.index), model.index)
					}
				}

				Text {
					z: 10
					anchors.verticalCenter: parent.verticalCenter
					font.pixelSize: root.textSize
					color: rowDelegate.locked ? Style.inactiveTextColor : root.fontColor
					width: Math.max(0, parent.width - delegateCheckBox.width - parent.spacing
						- (lockedMark.visible ? lockedMark.width + parent.spacing : 0))
					textFormat: Text.PlainText
					elide: Text.ElideRight
					text: root.getItemText(model.index)
				}

				Text {
					id: lockedMark

					objectName: "FilterableSelectLockedMark"
					z: 10
					anchors.verticalCenter: parent.verticalCenter
					visible: rowDelegate.locked && root.lockedText !== ""
					font.pixelSize: Style.fontSizeS
					color: Style.inactiveTextColor
					text: root.lockedText
				}
			}

			Rectangle {
				anchors.bottom: parent.bottom
				width: parent.width
				height: 1
				color: Style.borderColor
				visible: root.separatorVisible
				opacity: 0.4
			}
		}
	}

	// --- Signals ---
	signal itemSelected(string itemId, int index)
	signal selectionChanged(var selectedIds)
	signal requestClose()

	// --- Delegate helpers (public, use in custom delegates) ---

	/*!
		Returns the id of the item at the given index using the configured \c idRole.
		\param index The index in the displayed list.
	*/
	function getItemId(index){
		if (!root.dataProvider || index < 0 || index >= root.displayItems.length){
			return ""
		}
		return String(root.displayItems[index][root.idRole] || "")
	}

	/*!
		Returns the display text of the item at the given index using the configured \c textRole.
		\param index The index in the displayed list.
	*/
	function getItemText(index){
		if (!root.dataProvider || index < 0 || index >= root.displayItems.length){
			return ""
		}
		return String(root.displayItems[index][root.textRole] || "")
	}

	/*!
		Returns whether the item is taken already, see \c lockedIds.
	*/
	function isItemLocked(itemId){
		return itemId !== "" && root.lockedIds[itemId] === true
	}

	/*!
		Returns the full item object at the given index (for custom delegates needing extra fields).
		\param index The index in the displayed list.
	*/
	function getItem(index){
		if (!root.dataProvider || index < 0 || index >= root.displayItems.length){
			return null
		}
		return root.displayItems[index]
	}

	//! Row the keyboard/hover focus is on. Read it from an overriding \c delegate.
	property int focusedIndex: -1

	/*!
		Moves the focus to the given row. Call it from an overriding \c delegate.
		\param index The index in the displayed list.
	*/
	function focusItem(index){
		root.__leaveFooter()
		root.__internal.selectedFocusedIndex = -1
		root.__internal.clearAllFocused = false
		root.focusedIndex = index
	}

	// --- Internal state (UI-only) ---
	property QtObject __internal: QtObject {
		property int selectedFocusedIndex: -1
		property bool clearAllFocused: false
		property bool footerFocused: false
		property bool hoverBlocked: true
		property var selectedItemsList: []
		property int selectedItemsCount: 0
		property real restoredContentY: 0
		property real resultsY: 0
		property bool restoreAfterFetch: false
		property bool selectionRevealed: false
	}

	// The model is an item count, so appending a page recreates the delegates and drops
	// the scroll position; it is restored once the view has laid out again.
	Timer {
		id: __restoreScrollTimer

		interval: 0
		repeat: false

		onTriggered: {
			var maxContentY = Math.max(0, popupListView.contentHeight - popupListView.height)
			popupListView.contentY = Math.min(root.__internal.restoredContentY, maxContentY)
		}
	}

	/*!
		Brings the selected row into view once, when the first page of a freshly opened
		popup arrives. Rows loaded later are left alone - the reader is scrolling then.
	*/
	function __revealSelectedItem(){
		if (root.__internal.selectionRevealed || !root.dataProvider || root.selectionOnly){
			return
		}

		var selectedIds = root.dataProvider.getSelectedIds()
		if (selectedIds.length === 0){
			return
		}

		var items = root.displayItems
		for (var i = 0; i < items.length; i++){
			if (String(items[i][root.idRole] || "") === String(selectedIds[0])){
				root.__internal.selectionRevealed = true
				root.focusedIndex = i
				root.__scrollToRow(i)
				return
			}
		}
	}

	// A new filter replaces the rows: they are shown from the top, a shorter list must not
	// stay scrolled past its end (e.g. after the selected row was revealed further down).
	function __showFromTop(){
		root.__internal.restoreAfterFetch = false
		__restoreScrollTimer.stop()
		popupListView.contentY = 0
	}

	function __scrollToRow(index){
		var maxContentY = Math.max(0, popupListView.contentHeight - popupListView.height)
		var rowTop = index * root.itemHeight
		var rowBottom = rowTop + root.itemHeight

		if (rowTop < popupListView.contentY){
			popupListView.contentY = Math.min(rowTop, maxContentY)
		}
		else if (rowBottom > popupListView.contentY + popupListView.height){
			popupListView.contentY = Math.min(rowBottom - popupListView.height, maxContentY)
		}
	}

	// --- Lifecycle (called by ModalDialogManager via DialogManagerView) ---
	function started(){
		root.__initializing = true
		root.__started = true
		root.selectionOnly = false

		root.focusedIndex = -1
		root.__internal.selectedFocusedIndex = -1
		root.__internal.hoverBlocked = true
		root.__internal.clearAllFocused = false
		root.__internal.restoreAfterFetch = false
		root.__internal.selectionRevealed = false
		popupListView.itemCount = 0

		filterField.text = ""

		if (root.dataProvider){
			for (var i = 0; i < root.knownItems.length; i++){
				var item = root.knownItems[i]
				root.dataProvider.addKnownItem(item.id, item)
			}
			root.dataProvider.setPreselectedIds(root.preselectedIds)
			root.dataProvider.fetch("")
		}

		root.__rebuildSelectedGroup()

		root.__initializing = false

		// Delayed focus to prevent other elements from stealing it during dialog setup
		__focusTimer.start()
	}

	function closePopup(){
		root.__started = false
		if (root.embedded){
			root.requestClose()
			return
		}
		ModalDialogManager.closeDialog()
	}

	function handleItemClick(itemId, index){
		if (!root.dataProvider || itemId === "" || root.isItemLocked(itemId)){
			return
		}
		var item = root.getItem(index)
		root.dataProvider.toggleItem(itemId, item)
		root.itemSelected(itemId, index)

		if (!root.dataProvider.multiSelect){
			root.closePopup()
		}
	}

	function __rebuildSelectedGroup(){
		if (!root.showSelectedGroup || !root.dataProvider){
			root.__internal.selectedItemsList = []
			root.__internal.selectedItemsCount = 0
			root.__internal.selectedFocusedIndex = -1
			root.__internal.clearAllFocused = false
			return
		}
		var items = root.dataProvider.getSelectedItems()
		root.__internal.selectedItemsList = items
		root.__internal.selectedItemsCount = items.length
		// Adjust focused index if it's out of bounds after rebuild
		if (root.__internal.selectedFocusedIndex >= items.length){
			root.__internal.selectedFocusedIndex = items.length > 0 ? items.length - 1 : -1
		}
	}

	function __handleRemoveSelectedItem(itemId){
		if (!root.dataProvider || !itemId){
			return
		}
		// toggleItem() re-selects in single-select mode, so removing the one selected
		// item there means clearing the selection.
		if (!root.dataProvider.multiSelect){
			root.dataProvider.clearSelection()
			return
		}
		root.dataProvider.deselectItem(String(itemId))
	}

	// A partially selected item becomes fully selected, any other one is removed from the selection.
	function __handleToggleSelectedItem(itemId){
		if (root.dataProvider && root.dataProvider.isItemPartial(String(itemId))){
			root.dataProvider.makeItemFull(String(itemId))
			return
		}

		root.__handleRemoveSelectedItem(itemId)
	}

	function __focusFilter(){
		if (root.selectionOnly){
			root.selectionOnly = false
			return
		}
		root.__internal.selectedFocusedIndex = -1
		root.__internal.clearAllFocused = false
		root.__internal.footerFocused = false
		filterField.setFocus(true)
		filterField.forceActiveFocus()
	}

	// --- Focus delay timer (prevents focus theft during dialog setup) ---
	PauseAnimation {
		id: __focusTimer

		duration: 50
		onFinished: {
			root.__focusFilter()
		}
	}

	function __setRowCount(count){
		popupListView.itemCount = count
		if (root.focusedIndex >= count){
			root.focusedIndex = count - 1
		}
	}

	// --- Data provider connection ---
	Connections {
		target: root.dataProvider
		enabled: root.dataProvider !== null

		function onDataChanged() {
			if (root.selectionOnly){
				return
			}
			var count = root.dataProvider ? root.dataProvider.items.length : 0
			var previousCount = popupListView.itemCount
			var previousContentY = popupListView.contentY
			root.__setRowCount(count)

			// A page appended to an existing list must not scroll the reader back to the
			// top: rebuilding the model resets contentY, so it is put back afterwards.
			if (count > previousCount && previousCount > 0 && previousContentY > 0){
				root.__internal.restoredContentY = previousContentY
				__restoreScrollTimer.restart()
				return
			}

			// Same for the list rebuilt after a selection change.
			if (count > 0 && root.__internal.restoreAfterFetch){
				root.__internal.restoreAfterFetch = false
				__restoreScrollTimer.restart()
				return
			}

			root.__revealSelectedItem()
		}

		function onSelectionChanged(){
			// Suppress during initialization to avoid unwanted side-effects (e.g. doUpdateModel in TicketEditor)
			if (root.__initializing){
				return
			}
			root.selectionChanged(root.dataProvider.getSelectedIds())
			if (root.selectionOnly){
				root.__internal.restoredContentY = popupListView.contentY
				root.__setRowCount(root.dataProvider.getSelectedItems().length)
				__restoreScrollTimer.restart()
			}
			root.__rebuildSelectedGroup()

			// Re-fetch to apply server-side excludeIds filtering after selection change.
			// The list is rebuilt by it, so the reading position is carried over -
			// ticking a row must not throw the reader back to the top.
			if (root.showSelectedGroup && root.dataProvider){
				root.__internal.restoredContentY = popupListView.contentY
				root.__internal.restoreAfterFetch = true
				root.dataProvider.reload()
			}
		}

		function onIsInitialLoadingChanged(){
			if (!root.selectionOnly && root.dataProvider && root.dataProvider.isInitialLoading){
				loadingOverlay.start()
			} else {
				loadingOverlay.stop()
			}
		}
	}

	// --- Debounce Timer ---
	PauseAnimation {
		id: debounce

		duration: root.debounceInterval
		onFinished: {
			if (root.dataProvider){
				root.focusedIndex = -1
				root.__showFromTop()
				root.dataProvider.fetch(filterField.text)
			}
		}
	}

	// --- Background (single visual container for shadow) ---
	Rectangle {
		id: background

		anchors.fill: parent
		color: Style.baseColor
		radius: Style.radiusM
		border.width: 1
		border.color: Style.inputBorderColor
		visible: !root.embedded
	}

	MouseArea {
		anchors.fill: background
		visible: !root.embedded
		// The background takes the pointer, so nothing under the popup gets it: a connected handler accepts the event
		onWheel: {}
		onClicked: {}
		onReleased: {}
		onPressAndHold: {}
		onPressed: {}
		onPositionChanged: {}
	}

	// --- Body with margins (following TimeFilterParamView pattern) ---
	Item {
		id: body

		anchors.fill: parent
		anchors.margins: root.embedded ? 0 : Style.marginM

		// --- Content column ---
		Column {
			id: contentColumn

			width: parent.width
			spacing: Style.marginM

			// --- Optional header (e.g. entity type selector) ---
			Loader {
				id: headerLoader
				width: parent.width
				sourceComponent: root.headerComponent
				visible: root.headerComponent !== null
			}

			// --- Search Field ---
			CustomTextField {
				id: filterField

				visible: !root.selectionOnly

				// Web text inputs consume arrows before window shortcuts.
				Keys.onDownPressed: downShortcut.activated()

				width: parent.width
				height: Style.controlHeightM
				margin: Style.marginM
				textFieldRightMargin: clearButton.width + Style.marginM + Style.marginXS
				textSize: root.textSize
				fontColor: root.fontColor
				placeHolderText: root.filterPlaceholder
				radius: root.filterRadius

				// A click into the filter moves the focus off the footer as well
				onTextInputFocusChanged: {
					if (filterField.textInputFocus){
						root.__internal.footerFocused = false
					}
				}

				onTextChanged: {
					root.focusedIndex = -1
					debounce.stop()
					debounce.start()
				}

				onAccepted: {
					debounce.stop()
					if (root.dataProvider){
						root.focusedIndex = -1
						root.__showFromTop()
						root.dataProvider.fetch(filterField.text)
					}
				}

				Button {
					id: clearButton

					anchors.verticalCenter: filterField.verticalCenter
					anchors.right: filterField.right
					anchors.rightMargin: Style.marginXS

					width: height
					height: 12
					z: filterField.z + 1

					decorator: Component { IconButtonDecorator {} }
					iconSource: "qrc:/" + Style.getIconPath("Icons/Close", Icon.State.On, Icon.Mode.Normal)

					visible: filterField.text !== ""
					enabled: visible

					onClicked: {
						filterField.text = ""
					}
				}
			}

			Text {
				visible: root.selectionOnly
				width: contentColumn.width
				height: filterField.height
				verticalAlignment: Text.AlignVCenter
				font.pixelSize: root.textSize
				color: root.fontColor
				text: root.selectionCaption
			}

			// --- Selected items group ---
			Column {
				id: selectedGroup

				width: parent.width
				visible: root.showSelectedGroup && root.__internal.selectedItemsCount > 0
				spacing: Style.marginS

				// Header row: "Selected (N)" + "Clear all"
				Item {
					width: parent.width
					height: Style.controlHeightS

					Text {
						anchors.left: parent.left
						anchors.verticalCenter: parent.verticalCenter
						font.pixelSize: Style.fontSizeS
						color: Style.placeHolderTextColor
						text: qsTr("Selected") + " (" + root.__internal.selectedItemsCount + ")"
					}

					Text {
						id: clearAllBtn

						anchors.right: parent.right
						anchors.verticalCenter: parent.verticalCenter
						font.pixelSize: Style.fontSizeS
						color: root.__internal.clearAllFocused ? Style.textSelectedColor : Style.linkColor
						text: qsTr("Clear all")
						font.underline: root.__internal.clearAllFocused

						MouseArea {
							anchors.fill: parent
							hoverEnabled: true
							cursorShape: Qt.PointingHandCursor
							onClicked: {
								if (root.dataProvider){
									root.dataProvider.clearSelection()
								}
								root.__internal.clearAllFocused = false
								root.__focusFilter()
							}
						}
					}
				}

				// Selected items list (scrollable)
				Item {
					id: selectedListContainer

					width: parent.width
					height: Math.min(root.__internal.selectedItemsCount, root.__selectedGroupRows) * root.itemHeight

					ListView {
						id: selectedListView

						anchors.fill: parent
						clip: true
						boundsBehavior: Flickable.StopAtBounds
						model: root.__internal.selectedItemsCount

						delegate: Item {
							width: selectedListView.width
							height: root.itemHeight

							property var __selItem: model.index >= 0 && model.index < root.__internal.selectedItemsList.length
								? root.__internal.selectedItemsList[model.index] : null

							// Same reading as the list below: hover or keyboard focus, then
							// the zebra stripe.
							Rectangle {
								anchors.fill: parent
								color: {
									if (selectedRowMouseArea.containsMouse
											|| root.__internal.selectedFocusedIndex === model.index){
										return root.hoverColor
									}
									if (root.enableAlternating && (model.index % 2 === 1)){
										return root.alternatingColor
									}
									return "transparent"
								}
							}

							MouseArea {
								id: selectedRowMouseArea

								anchors.fill: parent
								hoverEnabled: true
								acceptedButtons: Qt.NoButton
							}

							Row {
								anchors.verticalCenter: parent.verticalCenter
								anchors.left: parent.left
								anchors.leftMargin: Style.marginM
								anchors.right: removeBtn.left
								anchors.rightMargin: Style.marginS
								spacing: Style.marginS

								CheckBox {
									width: Style.itemSizeS
									height: Style.itemSizeS
									mainMargin: Style.marginM
									borderColor: Style.grayColor
									anchors.verticalCenter: parent.verticalCenter
									visible: root.showCheckBox
									checkState: parent.parent.__selItem && root.dataProvider && root.dataProvider.isItemPartial(parent.parent.__selItem[root.idRole]) ? Qt.PartiallyChecked : Qt.Checked
									function nextCheckState() {
										var si = parent.parent.__selItem
										if (si){
											root.__handleToggleSelectedItem(si[root.idRole])
										}
										root.__focusFilter()
									}
								}

								Text {
									anchors.verticalCenter: parent.verticalCenter
									font.pixelSize: root.textSize
									color: root.fontColor
									text: {
										var si = parent.parent.__selItem
										return si ? String(si[root.textRole] || "") : ""
									}
									elide: Text.ElideRight
									width: parent.width - parent.spacing - (root.showCheckBox ? Style.itemSizeS + parent.spacing : 0)
								}
							}

							Button {
								id: removeBtn

								anchors.verticalCenter: parent.verticalCenter
								anchors.right: parent.right
								anchors.rightMargin: Style.marginM + (selectedScrollbar.visible ? selectedScrollbar.secondSize + Style.marginXS : 0)

								width: Style.iconSizeXS
								height: Style.iconSizeXS

								decorator: Component { IconButtonDecorator {} }
								iconSource: "qrc:/" + Style.getIconPath("Icons/Close", Icon.State.On, Icon.Mode.Normal)

								onClicked: {
									var si = parent.__selItem
									if (si){
										root.__handleRemoveSelectedItem(si[root.idRole])
									}
									root.__focusFilter()
								}
							}

							Rectangle {
								anchors.bottom: parent.bottom
								width: parent.width
								height: 1
								color: Style.borderColor
								visible: root.separatorVisible
								opacity: 0.4
							}
						}
					}

					CustomScrollbar {
						id: selectedScrollbar

						z: 100

						anchors.right: parent.right
						anchors.bottom: parent.bottom

						secondSize: 8
						targetItem: selectedListView
						visible: root.__internal.selectedItemsCount > root.__selectedGroupRows
					}
				}

				// Group separator line
				Rectangle {
					width: parent.width
					height: 1
					color: Style.borderColor
					opacity: 0.6
				}
			}

			// --- List Body ---
			// Fixed to __listStageHeight (uncapped in the maxVisibleItems === -1
			// "embedded, show everything" mode, where the surrounding page already
			// scrolls) so switching between loading/empty/error/results never
			// resizes the popup - see __listStageHeight above for why.
			Item {
				id: itemBody

				width: parent.width
				height: root.maxVisibleItems === -1
					? Math.max(popupListView.height, root.__placeholderMinHeight)
					: root.__listStageHeight

				Item {
					id: noDataItem

					width: parent.width
					height: parent.height
					visible: !root.selectionOnly && root.dataProvider
							&& !root.dataProvider.isInitialLoading
							&& !root.dataProvider.error
							&& root.displayItems.length === 0

					Text {
						anchors.centerIn: parent
						width: parent.width - 2 * Style.marginM
						horizontalAlignment: Text.AlignHCenter
						wrapMode: Text.WordWrap
						font.pixelSize: root.textSize
						color: root.fontColor
						text: root.nothingToChooseText !== "" && filterField.text === "" ? root.nothingToChooseText : root.emptyText
					}
				}

				Item {
					id: errorItem

					width: parent.width
					height: parent.height
					visible: !root.selectionOnly && root.dataProvider
							&& root.dataProvider.error !== null
							&& !root.dataProvider.isInitialLoading
							&& !root.dataProvider.isPageLoading
							&& root.displayItems.length === 0

					Text {
						anchors.centerIn: parent
						font.pixelSize: root.textSize
						color: Style.errorColor
						text: root.dataProvider && root.dataProvider.error
							? (root.dataProvider.error.message || qsTr("Error loading items"))
							: qsTr("Error loading items")
					}

					MouseArea {
						anchors.fill: parent
						onClicked: {
							if (root.dataProvider){
								root.dataProvider.retry()
							}
						}
					}
				}

				Loading {
					id: loadingOverlay

					width: parent.width
					height: parent.height
					visible: false
					indicatorSize: 30
					background.color: "transparent"
				}

				CustomScrollbar {
					id: scrollbar

					z: 100

					anchors.right: parent.right
					anchors.bottom: parent.bottom

					secondSize: 8
					targetItem: popupListView
					visible: popupListView.itemCount > 0 && popupListView.contentHeight > popupListView.height
				}

				ListView {
					id: popupListView

					// Managed imperatively via onDataChanged signal handler
					property int itemCount: 0

					width: parent.width
					// Fixed to the reserved stage height (see __listStageHeight) instead of
					// shrinking to fit the actual item count - fewer results just leave
					// blank space below rather than resizing the popup. Uncapped in
					// embedded "-1" mode, where the surrounding page already scrolls.
					height: root.maxVisibleItems === -1 ? itemCount * root.itemHeight : parent.height
					visible: itemCount > 0

					boundsBehavior: Flickable.StopAtBounds
					clip: true
					model: popupListView.itemCount

					delegate: root.delegate

					onContentYChanged: {
						if (!root.selectionOnly && contentHeight > 0 && contentHeight - contentY - popupListView.height <= root.itemHeight){
							if (root.dataProvider){
								root.dataProvider.fetchMore()
							}
						}
					}
				}

				// The next page loading, or failing, shown as a bar over the last row of a filled list
				Rectangle {
					id: pageStatusBar

					objectName: "FilterableSelectPageStatus"

					// Above the hover block, which would take the retry click
					z: 1

					anchors.left: parent.left
					anchors.right: parent.right
					anchors.bottom: parent.bottom

					height: root.itemHeight
					color: Style.baseColor
					visible: !root.selectionOnly && root.dataProvider
							&& root.displayItems.length > 0
							&& !root.dataProvider.isInitialLoading
							&& (root.dataProvider.isPageLoading || root.dataProvider.error !== null)

					Rectangle {
						width: parent.width
						height: 1
						color: Style.borderColor
					}

					Row {
						anchors.centerIn: parent
						spacing: Style.marginS

						Loading {
							anchors.verticalCenter: parent.verticalCenter
							width: Style.iconSizeXS
							height: Style.iconSizeXS
							indicatorSize: Style.iconSizeXS
							background.color: "transparent"
							visible: pageStatusBar.visible && root.dataProvider.isPageLoading
						}

						Text {
							anchors.verticalCenter: parent.verticalCenter
							font.pixelSize: Style.fontSizeS
							color: root.dataProvider && root.dataProvider.isPageLoading ? Style.placeHolderTextColor : Style.errorColor
							text: root.dataProvider && root.dataProvider.isPageLoading ? qsTr("Loading more...") : qsTr("Loading failed. Click to retry")
						}
					}

					MouseArea {
						anchors.fill: parent
						hoverEnabled: true
						enabled: root.dataProvider && !root.dataProvider.isPageLoading
						cursorShape: Qt.PointingHandCursor
						onClicked: {
							root.dataProvider.retry()
						}
					}
				}

				// Only a real pointer move ends the block: the block appears under a still pointer, and the list moves under it
				// when the selected group changes, so the position is compared in the window
				MouseArea {
					id: hoverBlockMouseArea

					property point enteredPosition: Qt.point(-1, -1)

					anchors.fill: parent
					hoverEnabled: true
					// It blocks the hover only: a click goes to the row under it, so a pointer that did not move (a touch, a click at once) selects
					acceptedButtons: Qt.NoButton
					visible: root.__internal.hoverBlocked

					onEntered: {
						hoverBlockMouseArea.enteredPosition = hoverBlockMouseArea.mapToItem(null, hoverBlockMouseArea.mouseX, hoverBlockMouseArea.mouseY)
					}

					onPositionChanged: {
						let position = hoverBlockMouseArea.mapToItem(null, hoverBlockMouseArea.mouseX, hoverBlockMouseArea.mouseY)
						if (Math.abs(position.x - hoverBlockMouseArea.enteredPosition.x) >= 1 || Math.abs(position.y - hoverBlockMouseArea.enteredPosition.y) >= 1){
							root.__internal.hoverBlocked = false
						}
					}
				}
			}

			// --- Footer (loading more) — shown as overlay at bottom of list ---
			Item {
				id: footerItem

				width: parent.width
				height: 0
				visible: false
			}

			Loader {
				id: footerLoader
				width: parent.width
				sourceComponent: root.footerComponent
				visible: root.footerComponent !== null
			}
		}
	}

	// --- Shadow (covers entire background including filter field) ---
	DropShadow {
		id: dropShadow

		anchors.fill: background
		z: background.z - 1
		visible: !root.embedded

		horizontalOffset: 3
		verticalOffset: 3
		radius: Style.radiusM
		color: Style.shadowColor
		source: background
	}

	// --- Helper: clear all focus indicators ---
	function __clearAllFocusIndicators(){
		root.focusedIndex = -1
		root.__internal.selectedFocusedIndex = -1
		root.__internal.clearAllFocused = false
		root.__internal.footerFocused = false
	}

	// --- Helper: the footer control the keyboard reaches, if the footer offers an enabled one ---
	function __footerKeyboardItem(){
		let footerItem = footerLoader.item
		if (!footerItem || footerItem.keyboardItem === undefined || !footerItem.keyboardItem){
			return null
		}

		return footerItem.keyboardItem.enabled ? footerItem.keyboardItem : null
	}

	// --- Helper: the footer control gives up the focus; true when it had it ---
	function __leaveFooter(){
		if (!root.__internal.footerFocused){
			return false
		}

		root.__internal.footerFocused = false
		root.forceActiveFocus()

		return true
	}

	// --- Helper: the target before the footer: the last row, the last selected item or the filter ---
	function __focusBeforeFooter(){
		root.__internal.footerFocused = false
		root.forceActiveFocus()
		root.__internal.hoverBlocked = true
		let itemCount = root.displayItems.length
		if (itemCount > 0){
			root.focusedIndex = itemCount - 1
			root.__scrollToRow(itemCount - 1)
		} else if (root.showSelectedGroup && root.__internal.selectedItemsCount > 0){
			root.__internal.selectedFocusedIndex = root.__internal.selectedItemsCount - 1
			root.__selectedContentYCorrection(false)
		} else {
			root.__focusFilter()
		}
	}

	function __focusFooter(){
		let keyboardItem = root.__footerKeyboardItem()
		root.__clearAllFocusIndicators()
		if (!keyboardItem){
			root.__focusFilter()
			return
		}

		root.__internal.footerFocused = true
		keyboardItem.forceActiveFocus()
	}

	// --- Helper: handle "Clear all" action from keyboard ---
	function __handleClearAllAction(){
		if (root.dataProvider){
			root.dataProvider.clearSelection()
		}
		root.__internal.clearAllFocused = false
		root.__focusFilter()
	}

	// --- Helper: remove focused selected item and adjust focus ---
	function __handleRemoveSelectedItemAndAdjustFocus(){
		var idx = root.__internal.selectedFocusedIndex
		var si = idx >= 0 && idx < root.__internal.selectedItemsList.length
			? root.__internal.selectedItemsList[idx] : null
		if (si){
			root.__handleToggleSelectedItem(si[root.idRole])
		}
		// Adjust index after removal
		if (root.__internal.selectedFocusedIndex >= root.__internal.selectedItemsCount){
			root.__internal.selectedFocusedIndex = root.__internal.selectedItemsCount - 1
		}
		if (root.__internal.selectedItemsCount === 0){
			root.__internal.selectedFocusedIndex = -1
			root.__focusFilter()
		}
	}

	// --- Helper: handle keyboard activation (Return/Enter/Space) ---
	function __handleKeyboardActivation(){
		// Footer control (e.g. an apply button) — press it
		if (root.__internal.footerFocused){
			let keyboardItem = root.__footerKeyboardItem()
			if (keyboardItem){
				keyboardItem.clicked()
			}
			return
		}
		// "Clear all" button action
		if (root.__internal.clearAllFocused){
			root.__handleClearAllAction()
			return
		}
		// Selected group item — remove
		if (root.__internal.selectedFocusedIndex >= 0){
			root.__handleRemoveSelectedItemAndAdjustFocus()
			return
		}
		// Main list item — toggle
		if (root.focusedIndex >= 0){
			var id = root.getItemId(root.focusedIndex)
			root.handleItemClick(id, root.focusedIndex)
		}
	}

	// --- Keyboard navigation ---
	Shortcut {
		sequence: "Escape"
		enabled: !root.embedded
		onActivated: {
			root.closePopup()
		}
	}

	Shortcut {
		sequence: "Return"
		enabled: !filterField.textInputFocus
		onActivated: root.__handleKeyboardActivation()
	}

	// Enter key (numpad) — same behavior as Return
	Shortcut {
		sequence: "Enter"
		enabled: !filterField.textInputFocus
		onActivated: root.__handleKeyboardActivation()
	}

	Shortcut {
		sequence: "Space"
		enabled: !filterField.textInputFocus
		onActivated: root.__handleKeyboardActivation()
	}

	Shortcut {
		sequence: "Tab"
		onActivated: {
			if (root.__internal.footerFocused){
				// Tab from the footer → back to filter
				root.__focusFilter()
				root.__clearAllFocusIndicators()
			} else if (filterField.textInputFocus){
				filterField.setFocus(false)
				root.forceActiveFocus()
				root.__internal.hoverBlocked = true
				// If selected group visible, tab to "Clear all" first
				if (root.showSelectedGroup && root.__internal.selectedItemsCount > 0){
					root.__internal.clearAllFocused = true
					root.__internal.selectedFocusedIndex = -1
					root.focusedIndex = -1
				} else {
					var count = root.displayItems.length
					if (root.focusedIndex < 0 && count > 0){
						root.focusedIndex = 0
					}
				}
			} else if (root.__internal.clearAllFocused){
				// Tab from "Clear all" → first selected item
				root.__internal.clearAllFocused = false
				if (root.__internal.selectedItemsCount > 0){
					root.__internal.selectedFocusedIndex = 0
				} else {
					var cnt = root.displayItems.length
					root.focusedIndex = cnt > 0 ? 0 : -1
				}
			} else if (root.__internal.selectedFocusedIndex >= 0){
				// Tab from selected group → main list, or the footer when the list is empty
				root.__internal.selectedFocusedIndex = -1
				var mainCount = root.displayItems.length
				if (mainCount > 0){
					root.focusedIndex = 0
				} else {
					root.__focusFooter()
				}
			} else {
				// Tab from main list → the footer, if it offers a control, or back to filter
				root.__focusFooter()
			}
		}
	}

	Shortcut {
		sequence: "Shift+Tab"
		onActivated: {
			// Rows that move under a still pointer do not take the keyboard target
			root.__internal.hoverBlocked = true
			if (root.__internal.footerFocused){
				root.__focusBeforeFooter()
			} else if (root.focusedIndex >= 0){
				// Shift+Tab from main list → selected group (last item) or "Clear all" or filter.
				// A hovered row is reached with the text focus still in the filter, which would take Return.
				filterField.setFocus(false)
				root.focusedIndex = -1
				if (root.showSelectedGroup && root.__internal.selectedItemsCount > 0){
					root.__internal.selectedFocusedIndex = root.__internal.selectedItemsCount - 1
				} else {
					root.__focusFilter()
				}
			} else if (root.__internal.selectedFocusedIndex >= 0){
				// Shift+Tab from selected group → "Clear all"
				root.__internal.selectedFocusedIndex = -1
				root.__internal.clearAllFocused = true
			} else if (root.__internal.clearAllFocused){
				// Shift+Tab from "Clear all" → filter
				root.__internal.clearAllFocused = false
				root.__focusFilter()
			} else if (!filterField.textInputFocus){
				root.__focusFilter()
				root.__clearAllFocusIndicators()
			} else if (root.__footerKeyboardItem()){
				// Shift+Tab from the filter → the end of the popup: the footer or the last row
				root.__focusFooter()
			} else {
				root.__focusBeforeFooter()
			}
		}
	}

	Shortcut {
		sequence: "Up"
		onActivated: {
			if (root.__internal.footerFocused){
				root.__focusBeforeFooter()
				return
			}
			if (filterField.textInputFocus){
				filterField.setFocus(false)
				root.forceActiveFocus()
			}
			root.__internal.hoverBlocked = true

			// Navigate within selected group
			if (root.__internal.selectedFocusedIndex > 0){
				root.__internal.selectedFocusedIndex--
				root.__selectedContentYCorrection(false)
				return
			}
			if (root.__internal.selectedFocusedIndex === 0){
				// Up from first selected item → "Clear all"
				root.__internal.selectedFocusedIndex = -1
				root.__internal.clearAllFocused = true
				return
			}
			if (root.__internal.clearAllFocused){
				// Up from "Clear all" → go to filter
				root.__internal.clearAllFocused = false
				root.__focusFilter()
				return
			}

			// Navigate within main list
			if (root.focusedIndex > 0){
				root.focusedIndex--
				root.contentYCorrection(false)
			} else if (root.focusedIndex === 0){
				// Up from first main item → last selected item (if exists) or filter
				root.focusedIndex = -1
				if (root.showSelectedGroup && root.__internal.selectedItemsCount > 0){
					root.__internal.selectedFocusedIndex = root.__internal.selectedItemsCount - 1
					root.__selectedContentYCorrection(false)
				} else {
					root.__focusFilter()
				}
			}
		}
	}

	Shortcut {
		id: downShortcut
		sequence: "Down"
		onActivated: {
			if (root.__leaveFooter()){
				root.__focusFilter()
				return
			}
			if (filterField.textInputFocus){
				filterField.setFocus(false)
				root.forceActiveFocus()
			}
			root.__internal.hoverBlocked = true

			// From filter or "Clear all" → navigate into selected group or main list
			if (root.__internal.clearAllFocused){
				root.__internal.clearAllFocused = false
				if (root.__internal.selectedItemsCount > 0){
					root.__internal.selectedFocusedIndex = 0
					root.__selectedContentYCorrection(true)
				} else {
					var mc = root.displayItems.length
					root.focusedIndex = mc > 0 ? 0 : -1
				}
				return
			}

			// Navigate within selected group
			if (root.__internal.selectedFocusedIndex >= 0){
				if (root.__internal.selectedFocusedIndex < root.__internal.selectedItemsCount - 1){
					root.__internal.selectedFocusedIndex++
					root.__selectedContentYCorrection(true)
				} else {
					// Down from last selected item → first main list item
					root.__internal.selectedFocusedIndex = -1
					var mainCount = root.displayItems.length
					root.focusedIndex = mainCount > 0 ? 0 : -1
				}
				return
			}

			// Navigate within main list
			var itemCount = root.displayItems.length
			if (root.focusedIndex < 0){
				// Down from filter → the first found item, not "Clear all": Space would drop the whole selection
				if (itemCount > 0){
					root.focusedIndex = 0
				} else if (root.showSelectedGroup && root.__internal.selectedItemsCount > 0){
					root.__internal.clearAllFocused = true
				}
				return
			}
			if (root.focusedIndex < itemCount - 1){
				root.focusedIndex++
				root.contentYCorrection(true)
			}
			else if (!root.selectionOnly && root.focusedIndex === itemCount - 1 && root.dataProvider){
				root.dataProvider.fetchMore()
			}
		}
	}

	// By the real height of the list: the selected group takes rows from it
	function contentYCorrection(down_){
		if (root.focusedIndex >= 0){
			root.__scrollToRow(root.focusedIndex)
		}
	}

	function __selectedContentYCorrection(down_){
		if (root.__internal.selectedFocusedIndex >= 0){
			var contentY = selectedListView.contentY
			var itemH = root.itemHeight
			var visibleCount = root.__selectedGroupRows
			if (visibleCount <= 0) return
			var index = root.__internal.selectedFocusedIndex

			if (down_){
				if ((index + 1) * itemH > contentY + visibleCount * itemH){
					selectedListView.contentY = (index + 1) * itemH - visibleCount * itemH
				}
			}
			else {
				if (index * itemH < contentY){
					selectedListView.contentY = index * itemH
				}
			}
		}
	}
}
