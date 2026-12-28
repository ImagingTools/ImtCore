// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcontrols 1.0

/**
 * AssignmentsTable
 *
 * Roles, groups, users or permissions in one list: the ones assigned directly and the
 * inherited ones with the paths they come through. Rendered like the document history
 * table. Direct items can be checked and removed together when editable, inherited ones are
 * locked. Clicking the name navigates to the item when navigationPath is set.
 *
 * The rows are loaded from an SDL Assignment list and written back with syncAssignments().
 * Give this item a bounded height, or bind it to contentHeight.
 */
Rectangle {
	id: container

	color: Style.baseColor
	clip: true

	// SDL list of AccessWarning, optional.
	property var warnings: null
	// Ready rows [{id, title, direct, paths: [string]}] for a read-only table.
	property var plainRows: null
	// Optional {id: name} map, e.g. permission display names.
	property var nameMap: null
	property bool editable: false
	// Prefix the item id is appended to for NavigationController, e.g. "Administration/Roles/Role/".
	property string navigationPath: ""
	property string nameTitle: qsTr("Name")
	property string emptyText: qsTr("Nothing assigned")
	property string filterPlaceholder: qsTr("Filter...")
	// Explains a locked row; the sources of the row are appended.
	property string lockedHint: qsTr("Inherited, it cannot be removed here. Remove it from its source:")
	// Hide the "Inherited from" column where nothing can be inherited, e.g. group members.
	property bool showSourceColumn: true
	// Share of the name column; the user changes it by dragging the header divider.
	property real nameColumnRatio: 0.7
	readonly property real __nameRatio: container.showSourceColumn ? container.nameColumnRatio : 1

	readonly property int itemsCount: container.__visibleRows.length
	readonly property int selectedCount: itemsTable.selectionManager.selectedIds.length
	property string removeTitle: qsTr("Remove the selected items?")
	property string removeMessage: qsTr("The selected items will be removed from the list.")
	readonly property real contentHeight: warningsText.height + itemsTable.contentHeight
		+ Style.controlHeightM + 2 * Style.marginM + Style.marginL

	// All rows [{id, title, direct, paths}], the state edited through the functions below.
	property var rows: []
	property var __visibleRows: []
	readonly property int __checkBoxSize: Style.itemSizeS + Style.marginXS
	property string __filterText: ""

	// The checked direct items were removed after the user confirmed it.
	signal removed()

	onRowsChanged: {
		container.keepSelectedDirectRows()
		container.updateRows()
	}
	onPlainRowsChanged: {
		if (container.plainRows){
			container.rows = container.plainRows
		}
	}
	onNameMapChanged: container.updateRows()
	onWarningsChanged: container.updateWarnings()

	Component.onCompleted: {
		if (container.plainRows){
			container.rows = container.plainRows
		}
		container.updateRows()
		container.updateWarnings()
	}

	function kindText(kind){
		let kindId = String(kind)
		if (kindId === "Group"){
			return qsTr("Group")
		}
		if (kindId === "ParentGroup"){
			return qsTr("Parent group")
		}
		if (kindId === "Role"){
			return qsTr("Role")
		}
		if (kindId === "ParentRole"){
			return qsTr("Parent role")
		}
		if (kindId === "DelegatedRole"){
			return qsTr("Delegated role")
		}
		if (kindId === "Requirement"){
			return qsTr("Required by")
		}

		return kindId
	}

	function pathText(steps){
		let parts = []
		for (let i = 0; i < steps.count; i++){
			let step = steps.get(i).item
			let stepName = step.m_name ? String(step.m_name) : String(step.m_id)
			parts.push(container.kindText(step.m_kind) + " " + stepName)
		}

		return parts.join(" " + String.fromCharCode(0x2192) + " ")
	}

	// Rows from an SDL list of Assignment.
	function loadAssignments(assignments){
		let rows = []
		for (let i = 0; assignments && i < assignments.count; i++){
			let item = assignments.get(i).item
			let itemId = String(item.m_id)
			let row = {id: itemId, title: item.m_name ? String(item.m_name) : itemId, direct: item.m_direct === true, paths: []}
			let sources = item.m_sources
			for (let k = 0; sources && k < sources.count; k++){
				let steps = sources.get(k).item.m_steps
				if (steps && steps.count > 0){
					row.paths.push(container.pathText(steps))
				}
			}
			rows.push(row)
		}
		container.rows = rows
		// A re-read refills the warning list in place, so its property does not change.
		container.updateWarnings()
	}

	// Direct rows as [{id, name}], e.g. the locked rows of a picker.
	function directItems(){
		let items = []
		for (let i = 0; i < container.rows.length; i++){
			if (container.rows[i].direct){
				items.push({id: container.rows[i].id, name: container.rows[i].title})
			}
		}
		return items
	}

	// Makes exactly the given items [{id, name}] direct; rows left with no source disappear.
	function setDirectItems(items){
		let rows = []
		// Looked up by the ID: a group can have tens of thousands of members
		let directIds = {}
		for (let i = 0; i < items.length; i++){
			directIds[String(items[i].id)] = true
		}
		let shownIds = {}
		for (let k = 0; k < container.rows.length; k++){
			let row = container.rows[k]
			let direct = directIds[row.id] === true
			if (direct || row.paths.length > 0){
				rows.push({id: row.id, title: row.title, direct: direct, paths: row.paths})
				shownIds[row.id] = true
			}
		}
		for (let j = 0; j < items.length; j++){
			let itemId = String(items[j].id)
			if (shownIds[itemId] !== true){
				rows.push({id: itemId, title: items[j].name ? String(items[j].name) : itemId, direct: true, paths: []})
				shownIds[itemId] = true
			}
		}
		container.rows = rows
	}

	function removeDirect(itemIds){
		let removedIds = {}
		for (let k = 0; k < itemIds.length; k++){
			removedIds[itemIds[k]] = true
		}
		let items = container.directItems()
		let kept = []
		for (let i = 0; i < items.length; i++){
			if (removedIds[items[i].id] !== true){
				kept.push(items[i])
			}
		}
		container.setDirectItems(kept)
	}

	// Unchecks the rows that are gone or no longer direct, e.g. after the assignments were re-read.
	function keepSelectedDirectRows(){
		let directIds = {}
		for (let i = 0; i < container.rows.length; i++){
			if (container.rows[i].direct){
				directIds[container.rows[i].id] = true
			}
		}

		let selectedIds = itemsTable.selectionManager.selectedIds
		let staleIds = []
		for (let k = 0; k < selectedIds.length; k++){
			if (directIds[selectedIds[k]] !== true){
				staleIds.push(selectedIds[k])
			}
		}
		itemsTable.selectionManager.deselect(staleIds)
	}

	// Asks for confirmation, then removes the checked items.
	function removeSelected(){
		if (container.selectedCount === 0){
			return
		}

		ModalDialogManager.openDialog(confirmRemoveDialogComp, {})
	}

	Component {
		id: confirmRemoveDialogComp

		MessageDialog {
			title: container.removeTitle
			message: container.removeMessage

			onFinished: {
				if (buttonId == Enums.yes){
					container.removeDirect(itemsTable.selectionManager.selectedIds.slice())
					container.removed()
				}
			}
		}
	}

	/**
	 * Brings an SDL list of Assignment in line with the rows: updates the direct flag, drops items that
	 * are no longer there and returns the direct rows the caller has to add as new elements.
	 */
	function syncAssignments(assignments){
		let rowsById = {}
		for (let k = 0; k < container.rows.length; k++){
			rowsById[container.rows[k].id] = container.rows[k]
		}
		let presentIds = {}
		for (let i = assignments.count - 1; i >= 0; i--){
			let item = assignments.get(i).item
			let itemId = String(item.m_id)
			let row = rowsById[itemId]
			if (!row){
				assignments.removeElement(i)
				continue
			}
			item.m_direct = row.direct
			presentIds[itemId] = true
		}

		let added = []
		for (let n = 0; n < container.rows.length; n++){
			if (container.rows[n].direct && presentIds[container.rows[n].id] !== true){
				added.push(container.rows[n])
			}
		}
		return added
	}

	// Natural order: numbers inside titles compare by value, so "Member 2" goes before "Member 10".
	function compareTitles(first, second){
		let firstParts = first.match(/\d+|\D+/g) || []
		let secondParts = second.match(/\d+|\D+/g) || []
		let count = Math.min(firstParts.length, secondParts.length)
		for (let i = 0; i < count; i++){
			let firstNumber = /^\d/.test(firstParts[i])
			let secondNumber = /^\d/.test(secondParts[i])
			let result = firstNumber && secondNumber
				? Number(firstParts[i]) - Number(secondParts[i])
				: firstParts[i].localeCompare(secondParts[i])
			if (result !== 0){
				return result
			}
		}

		return firstParts.length - secondParts.length
	}

	function updateRows(){
		let rows = []
		let filter = container.__filterText.toLowerCase()
		let source = container.rows ? container.rows : []
		for (let i = 0; i < source.length; i++){
			let row = {id: source[i].id, title: source[i].title, direct: source[i].direct, paths: source[i].paths}
			if (container.nameMap && container.nameMap[row.id]){
				row.title = container.nameMap[row.id]
			}
			if (filter !== "" && row.title.toLowerCase().indexOf(filter) < 0){
				continue
			}
			rows.push(row)
		}

		rows.sort(function(a, b){
			if (a.direct !== b.direct){
				return a.direct ? -1 : 1
			}
			return container.compareTitles(a.title, b.title)
		})

		container.__visibleRows = rows
		itemsTable.model = rows
	}

	// Shows the full text of a cell that does not fit. One tooltip serves the whole table.
	function showOverflow(textItem, mouseX, mouseY){
		// Measured apart: the web runtime caps implicitWidth of an eliding Text at its width.
		overflowMeasure.font.pixelSize = textItem.font.pixelSize
		overflowMeasure.text = textItem.text
		if (overflowMeasure.implicitWidth <= textItem.width + 1){
			return
		}

		overflowTooltip.hide()
		// The decorator places the tooltip next to the tooltip item, so put the item over the cut text.
		let point = textItem.mapToItem(container, 0, 0)
		overflowTooltip.x = point.x
		overflowTooltip.y = point.y
		overflowTooltip.width = textItem.width
		overflowTooltip.height = textItem.height
		overflowTooltip.targetItem = textItem
		overflowTooltip.text = textItem.text
		overflowTooltip.show(mouseX, mouseY)
	}

	function hideOverflow(){
		overflowTooltip.hide()
	}

	function updateWarnings(){
		let lines = []
		let warnings = container.warnings
		for (let i = 0; warnings && i < warnings.count; i++){
			// The server puts the names of the affected roles or groups into the message.
			lines.push(String(warnings.get(i).item.m_message))
		}
		warningsText.text = lines.join("\n")
	}

	Text {
		id: warningsText
		objectName: "AccessWarnings"
		anchors.top: parent.top
		anchors.left: parent.left
		anchors.right: parent.right
		visible: text !== ""
		height: visible ? implicitHeight + Style.marginM : 0
		color: Style.errorTextColor
		font.family: Style.fontFamily
		font.pixelSize: Style.fontSizeM
		wrapMode: Text.WordWrap
	}

	Component {
		id: columnHeaderComp

		Item {
			height: Style.controlHeightL + Style.marginM

			Rectangle {
				anchors.fill: parent
				color: Style.backgroundColor2
			}

			Row {
				id: headerRow
				anchors.left: parent.left
				anchors.right: parent.right
				anchors.leftMargin: Style.marginL
				anchors.rightMargin: Style.marginL
				anchors.verticalCenter: parent.verticalCenter
				spacing: Style.marginL

				readonly property real columnsWidth: width - (container.editable ? container.__checkBoxSize + 2 * spacing : spacing)

				Item {
					visible: container.editable
					width: container.__checkBoxSize
					height: 1
				}

				BaseText {
					width: headerRow.columnsWidth * container.__nameRatio
					text: container.nameTitle
					font.bold: true
					font.pixelSize: Style.fontSizeS
					color: Style.inactiveTextColor
				}

				BaseText {
					visible: container.showSourceColumn
					width: headerRow.columnsWidth * (1 - container.__nameRatio)
					text: qsTr("Inherited from")
					font.bold: true
					font.pixelSize: Style.fontSizeS
					color: Style.inactiveTextColor
				}
			}

			// Column divider: drag it to change the width of the name column.
			Item {
				id: columnDivider
				readonly property real leftOffset: headerRow.x + (container.editable ? container.__checkBoxSize + headerRow.spacing : 0)
				x: leftOffset + headerRow.columnsWidth * container.__nameRatio + headerRow.spacing / 2 - width / 2
				width: Style.marginM
				height: parent.height
				visible: container.showSourceColumn

				Rectangle {
					anchors.horizontalCenter: parent.horizontalCenter
					anchors.verticalCenter: parent.verticalCenter
					width: dividerMouseArea.containsMouse || dividerMouseArea.pressed ? 2 : 1
					height: parent.height / 2
					color: dividerMouseArea.containsMouse || dividerMouseArea.pressed ? Style.linkColor : Style.borderColor
				}

				MouseArea {
					id: dividerMouseArea
					objectName: "ColumnDivider"
					anchors.fill: parent
					hoverEnabled: true
					preventStealing: true
					cursorShape: Qt.SizeHorCursor

					onPositionChanged: {
						if (!pressed || headerRow.columnsWidth <= 0){
							return
						}

						let point = mapToItem(columnDivider.parent, mouse.x, 0)
						let ratio = (point.x - columnDivider.leftOffset) / headerRow.columnsWidth
						container.nameColumnRatio = Math.max(0.15, Math.min(0.85, ratio))
					}
				}
			}

			Rectangle {
				anchors.left: parent.left
				anchors.right: parent.right
				anchors.bottom: parent.bottom
				height: 1
				color: Style.borderColor
			}
		}
	}

	Component {
		id: rowDelegateComp

		SimpleCollectionItemDelegateBase {
			id: rowDelegate
			showCheckBox: false
			showDefaultActionsMenu: false
			enableDefaultDoubleClickEdit: false

			readonly property var row: rowDelegate.modelItem
			readonly property bool isDirect: rowDelegate.row ? rowDelegate.row.direct : false
			readonly property string sourcesText: rowDelegate.row ? rowDelegate.row.paths.join("; ") : ""

			Row {
				id: dataRow
				width: parent.width
				spacing: Style.marginL

				readonly property real columnsWidth: width - (container.editable ? container.__checkBoxSize + 2 * spacing : spacing)

				Item {
					anchors.verticalCenter: parent.verticalCenter
					visible: container.editable
					width: container.__checkBoxSize
					height: container.__checkBoxSize

					CheckBox {
						objectName: "SelectCheckBox"
						// The keys select the rows of the table
						activeFocusOnTab: false
						anchors.fill: parent
						visible: rowDelegate.isDirect
						checkState: itemsTable.selectionManager.selectedIds.indexOf(rowDelegate.itemId) >= 0 ? Qt.Checked : Qt.Unchecked

						MouseArea {
							objectName: "MouseArea"
							anchors.fill: parent
							cursorShape: Qt.PointingHandCursor
							onClicked: {
								itemsTable.selectionManager.toggleSelect(rowDelegate.itemId)
							}
						}
					}

					Image {
						id: lockImage
						objectName: "LockedIcon"
						anchors.centerIn: parent
						visible: !rowDelegate.isDirect
						width: Style.iconSizeS
						height: width
						sourceSize.width: width
						sourceSize.height: height
						source: "qrc:/" + Style.getIconPath("Icons/Lock", Icon.State.On, Icon.Mode.Normal)

						MouseArea {
							anchors.fill: parent
							hoverEnabled: true

							onEntered: {
								lockTooltipLoader.active = true
								lockTooltipLoader.item.show(mouseX, mouseY)
							}

							onExited: {
								if (lockTooltipLoader.item){
									lockTooltipLoader.item.hide()
								}
							}
						}

						// Created on the first hover: a tooltip per row is a large part of building a long table.
						Loader {
							id: lockTooltipLoader
							anchors.fill: parent
							active: false

							sourceComponent: Component {
								CustomTooltip {
									text: container.lockedHint + " " + rowDelegate.sourcesText
									componentWidth: Style.sizeHintXS
								}
							}
						}
					}
				}

				Item {
					anchors.verticalCenter: parent.verticalCenter
					width: dataRow.columnsWidth * container.__nameRatio
					height: nameText.height

					Text {
						id: nameText
						objectName: "ItemName"
						width: Math.min(implicitWidth, parent.width)
						text: rowDelegate.row ? rowDelegate.row.title : ""
						font.pixelSize: Style.fontSizeM
						font.underline: nameMouseArea.containsMouse && container.navigationPath !== ""
						color: container.navigationPath !== "" ? Style.linkColor : Style.textColor
						elide: Text.ElideRight

						MouseArea {
							id: nameMouseArea
							objectName: "MouseArea"
							anchors.fill: parent
							hoverEnabled: true
							cursorShape: container.navigationPath !== "" ? Qt.PointingHandCursor : Qt.ArrowCursor

							onEntered: {
								container.showOverflow(nameText, mouseX, mouseY)
							}

							onExited: {
								container.hideOverflow()
							}

							onClicked: {
								if (container.navigationPath !== ""){
									container.hideOverflow()
									NavigationController.navigate(container.navigationPath + rowDelegate.row.id)
								}
							}
						}
					}
				}

				Text {
					id: sourcesText
					anchors.verticalCenter: parent.verticalCenter
					visible: container.showSourceColumn
					width: dataRow.columnsWidth * (1 - container.__nameRatio)
					text: rowDelegate.sourcesText
					font.pixelSize: Style.fontSizeM
					color: Style.inactiveTextColor
					elide: Text.ElideRight

					MouseArea {
						anchors.fill: parent
						hoverEnabled: true
						acceptedButtons: Qt.NoButton

						onEntered: {
							container.showOverflow(sourcesText, mouseX, mouseY)
						}

						onExited: {
							container.hideOverflow()
						}
					}
				}
			}
		}
	}

	Text {
		id: overflowMeasure
		visible: false
	}

	CustomTooltip {
		id: overflowTooltip
		z: 10
		componentWidth: Style.sizeHintS
	}

	SimpleCollectionTable {
		id: itemsTable
		canMoveColumns: true
		anchors.top: warningsText.bottom
		anchors.left: parent.left
		anchors.right: parent.right
		anchors.bottom: parent.bottom
		selectionEnabled: false
		maximumWidth: container.width
		horizontalMargin: 0
		emptyText: container.emptyText
		filterPlaceholder: container.filterPlaceholder
		columnHeaderComponent: columnHeaderComp
		delegateComponent: rowDelegateComp

		onFilterRequested: {
			container.__filterText = text
			container.updateRows()
		}
	}
}
