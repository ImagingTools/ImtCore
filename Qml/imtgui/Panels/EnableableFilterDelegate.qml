import QtQuick 2.12
import Acf 1.0
import imtcontrols 1.0
import imtcolgui 1.0
import imtbaseComplexCollectionFilterSdl 1.0

Item {
	id: filterDelegate

	// The margin keeps the text apart from the switch of the next filter
	width: switchControl.width + Style.marginL
	implicitWidth: width
	height: Style.controlHeightM
	objectName: filterId

	property string filterId
	property string name
	// Set before the filter is told as changed: those who count the active filters ask then
	property bool isActive: false
	property bool readOnly: false
	property FilterMenu filterMenu: null
	property CollectionFilter collectionFilter: null

	property FieldFilter defaultFieldFilter: FieldFilter {
		m_filterValueType: "String"
		m_filterOperations: ["Equal"]
	}
	property string filterValue: ""
	property bool allowEmptyFilterValue: false

	// The same face to FilterPanelDecorator as FilterDelegateBase. Folded into
	// the overflow menu, a switch is a checkable row that flips it.
	readonly property bool toggleable: true
	readonly property string valueText: ""
	property Item popupAnchorItem: null

	signal clearFilter(bool beQuiet)
	signal openFilter()

	function optionCount(){
		return 0
	}

	onOpenFilter: {
		if (!filterDelegate.readOnly){
			switchControl.setChecked(!switchControl.checked)
		}
	}

	Connections {
		target: filterDelegate.filterMenu ? filterDelegate.filterMenu : null
		function onClearAllFilters(beQuiet){
			filterDelegate.clearFilter(beQuiet)
		}
	}

	QtObject {
		id: internal
		property bool beQuiet: false
		// The filter added by this switch: another switch can filter the same field
		property var fieldFilter: null
	}

	onClearFilter: {
		if (switchControl.checked){
			internal.beQuiet = beQuiet
			switchControl.setChecked(false)
			internal.beQuiet = false
		}
	}

	SwitchCustom {
		id: switchControl
		text: filterDelegate.name
		anchors.verticalCenter: parent.verticalCenter
		readOnly: filterDelegate.readOnly

		onCheckedChanged: {
			filterDelegate.isActive = checked
			if (!filterDelegate.collectionFilter){
				return
			}

			if (checked){
				if (!filterDelegate.allowEmptyFilterValue && filterDelegate.filterValue === ""){
					return
				}
				var filter = filterDelegate.defaultFieldFilter.copyMe()
				filter.m_filterValue = filterDelegate.filterValue
				filterDelegate.collectionFilter.addFieldFilter(filter)
				internal.fieldFilter = filter
			}
			else{
				if (internal.fieldFilter){
					filterDelegate.collectionFilter.removeFieldFilter(internal.fieldFilter)
					internal.fieldFilter = null
				}
			}

			if (!internal.beQuiet){
				filterDelegate.collectionFilter.filterChanged()
			}
		}
	}
}
