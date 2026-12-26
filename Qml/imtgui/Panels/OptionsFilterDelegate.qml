import QtQuick 2.12
import Acf 1.0
import imtcontrols 1.0
import imtcolgui 1.0
import imtbaseImtBaseTypesSdl 1.0
import imtbaseComplexCollectionFilterSdl 1.0

FilterDelegateBase {
	id: filterDelegate
	isActive: selectionParam ? selectionParam.m_selectedIndex >= 0 : false
	property SelectionParam selectionParam: SelectionParam {
		m_selectedIndex: -1
	}

	property int visibleItemCount: 5
	property CollectionFilter collectionFilter: null

	signal optionSelectionChanged(var optionIds, var optionIndexes, bool beQuiet)

	onCollectionFilterChanged: {
		if (collectionFilter && selectionParam && internal.delaySignal){
			let optionId = getOptionId(selectionParam.m_selectedIndex)
			optionSelectionChanged([optionId], [selectionParam.m_selectedIndex], false)

			internal.delaySignal = false
		}
	}

	Connections {
		target: filterDelegate.collectionFilter
		function onFilterChanged(){
			if (filterDelegate.collectionFilter){
				filterDelegate.collectionFilter.isEmpty()
			}
		}

		function onCleared(beQiuet){
			filterDelegate.clearFilter(beQiuet)
		}
	}

	Connections {
		id: filterConnections
		target: filterDelegate.selectionParam
		function onM_selectedIndexChanged(){
			if (!internal.block){
				filterDelegate.setSelectedIndex(target.m_selectedIndex)
			}
			
			filterDelegate.updateMainText()
		}
	}
	
	QtObject {
		id: internal
		property bool delaySignal: false
		property bool block: false
		property bool retranslating: false
	}

	Component.onCompleted: {
		filterDelegate.createOptions()
	}

	// The names are taken again in the new language; the options and the selection stay
	LocalizationEvent {
		onLocalizationChanged: {
			internal.retranslating = true
			filterDelegate.createOptions()
			internal.retranslating = false

			filterDelegate.updateMainText()
		}
	}

	// Override to add the fixed options with createAndAddOption; called again on a language change
	function createOptions(){
	}

	function setSelectedId(optionId, beQuiet){
		let optionIndex = getOptionIndex(optionId)
		if (optionIndex >= 0){
			setSelectedIndex(optionIndex, beQuiet)
		}
	}

	function setSelectedIndex(index, beQuiet){
		if (!selectionParam){
			return
		}

		if (!beQuiet){
			beQuiet = false
		}

		internal.block = true

		let optionIds = []
		let optionIndexes = []
		if (index >= 0){
			selectionParam.m_selectedIndex = index
			optionIds = [getOptionId(index)]
			optionIndexes = [index]
		}
		else{
			selectionParam.m_selectedIndex = -1
		}

		if (!collectionFilter){
			internal.block = false
			internal.delaySignal = true
			return
		}

		optionSelectionChanged(optionIds, optionIndexes, beQuiet)

		internal.block = false
	}

	function updateMainText(){
		if (selectionParam.m_selectedIndex >= 0 && filterDelegate.isValidModel()){
			filterDelegate.mainButtonText = selectionParam.m_constraints.m_options.get(selectionParam.m_selectedIndex).item.m_name
		}
		else{
			filterDelegate.mainButtonText = filterDelegate.name
		}
	}

	function setOptionsList(optionsList){
		if (!selectionParam){
			console.error("Unable to set options list. Error: selectionParam is invaid")
			return false
		}

		if (!selectionParam.hasConstraints()){
			selectionParam.emplaceConstraints()
		}

		selectionParam.m_constraints.m_options = optionsList

		return true
	}

	function addOption(option){
		if (!selectionParam){
			console.error("Unable to add option. Error: selectionParam is invaid")
			return false
		}

		if (!selectionParam.hasConstraints()){
			selectionParam.emplaceConstraints()
		}

		if (!selectionParam.m_constraints.hasOptions()){
			selectionParam.m_constraints.emplaceOptions()
		}

		selectionParam.m_constraints.m_options.addElement(option)

		return true
	}

	Component {
		id: optionFactory
		Option {}
	}

	function createAndAddOption(id, name, description, enabled){
		if (internal.retranslating){
			let optionIndex = filterDelegate.getOptionIndex(id)
			if (optionIndex >= 0){
				let option = filterDelegate.selectionParam.m_constraints.m_options.get(optionIndex).item
				option.m_name = name
				option.m_description = description
			}

			return optionIndex >= 0
		}

		let optionObj = optionFactory.createObject(selectionParam)
		optionObj.m_id = id
		optionObj.m_name = name
		optionObj.m_description = description
		optionObj.m_enabled = enabled

		return addOption(optionObj)
	}

	function removeOption(optionId){
		if (!isValidModel()){
			console.error("Unable to get option index. Error: Invalid model")
			return false
		}

		let optionIndex = getOptionIndex(optionId)
		return removeOptionByIndex(optionIndex)
	}

	function removeOptionByIndex(optionIndex){
		if (!isValidModel()){
			console.error("Unable to get option index. Error: Invalid model")
			return false
		}

		let options = selectionParam.m_constraints.m_options
		if (optionIndex < 0 || optionIndex >= options.count){
			return false
		}

		options.remove(optionIndex)

		return true
	}

	// The list this filter offers, for a menu that would rather show the options
	// beside it than send the reader through a second popup to reach them.
	function optionCount(){
		if (!filterDelegate.isValidModel()){
			return 0
		}

		return filterDelegate.selectionParam.m_constraints.m_options.count
	}

	function optionName(index){
		if (!filterDelegate.isValidModel()){
			return ""
		}

		let options = filterDelegate.selectionParam.m_constraints.m_options
		if (index < 0 || index >= options.count){
			return ""
		}

		return options.get(index).item.m_name
	}

	function optionEnabled(index){
		if (!filterDelegate.isValidModel()){
			return false
		}

		let options = filterDelegate.selectionParam.m_constraints.m_options
		if (index < 0 || index >= options.count){
			return false
		}

		return options.get(index).item.m_enabled
	}

	function optionChecked(index){
		return filterDelegate.selectionParam ? filterDelegate.selectionParam.m_selectedIndex === index : false
	}

	function selectOption(index){
		filterDelegate.setSelectedIndex(index)
	}

	function isValidModel(){
		return	selectionParam &&
				selectionParam.hasConstraints() &&
				selectionParam.m_constraints.hasOptions()
	}

	function getOptionId(optionIndex){
		if (!isValidModel()){
			console.error("Unable to get option ID. Error: Invalid model")
			return ""
		}

		let options = selectionParam.m_constraints.m_options
		if (optionIndex < 0 || optionIndex >= options.count){
			return false
		}

		return options.get(optionIndex).item.m_id
	}

	function getOptionIndex(optionId){
		if (!isValidModel()){
			console.error("Unable to get option index. Error: Invalid model")
			return -1
		}

		let options = selectionParam.m_constraints.m_options
		for (let i = 0; i < options.count; i++){
			let currentOptionId = options.get(i).item.m_id
			if (currentOptionId === optionId){
				return i
			}
		}

		return -1
	}

	onOpenFilter: {
		var point = filterDelegate.popupPoint();
		ModalDialogManager.openDialog(popupMenuDialogComp, {"x": point.x, "y": point.y})
	}

	onClearFilter: {
		setSelectedIndex(-1, beQuiet)
	}

	Component {
		id: popupMenuDialogComp
		PopupMenuDialog {
			id: popupMenuContainer
			model: filterDelegate.isValidModel() ? filterDelegate.selectionParam.m_constraints.m_options : null
			selectedIndex: filterDelegate.selectionParam ? filterDelegate.selectionParam.m_selectedIndex : -1
			// The widest option name fits next to the check mark
			property int optionNameWidth: 0
			itemWidth: Math.max(Style.sizeHintXS, popupMenuContainer.optionNameWidth + Style.iconSizeM + 3 * Style.marginM)
			moveToIndex: selectedIndex
			shownItemsCount: filterDelegate.visibleItemCount
			onFinished: {
				if (!filterDelegate.selectionParam){
					return
				}

				if (index >= 0){
					filterDelegate.setSelectedIndex(index)
				}
			}

			Repeater {
				model: popupMenuContainer.model
				delegate: Text {
					visible: false
					font.family: Style.fontFamily
					font.pixelSize: Style.fontSizeM
					text: model.item["m_name"]
					onImplicitWidthChanged: {
						popupMenuContainer.optionNameWidth = Math.max(popupMenuContainer.optionNameWidth, implicitWidth)
					}
				}
			}

			delegate: Component {PopupMenuDelegate {
					objectName: text.replace(/\s/g, '')
					width: popupMenuContainer.width
					height: popupMenuContainer.itemHeight
					text: model.item["m_name"]
					enabled: model.item["m_enabled"]
					// The row under the pointer or keyboard is highlighted, as in the default delegate of PopupMenuDialog;
					// the chosen option keeps its check mark
					selected: popupMenuContainer.selectedIndex === model.index;
					icon.source: filterDelegate.selectionParam.m_selectedIndex === model.index ? "qrc:/" + Style.getIconPath("Icons/Ok", Icon.State.On, Icon.Mode.Normal) : ""

					onClicked: {
						popupMenuContainer.finished(model.item.m_id, model.index);
					}

					onEntered: {
						popupMenuContainer.selectedIndex = model.index;
					}
				}
			}
		}
	}
}


