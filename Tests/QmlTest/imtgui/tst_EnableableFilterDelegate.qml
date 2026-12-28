// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import QtTest 1.3
import imtcontrols 1.0
import imtgui 1.0
import imtcolgui 1.0

Item {
	id: root
	width: 600
	height: 100

	CollectionFilter {
		id: filter
	}

	property var toldActive: []

	Connections {
		target: filter
		function onFilterChanged(){
			root.toldActive.push(assignedToMe.isActive)
		}
	}

	EnableableFilterDelegate {
		id: assignedToMe
		name: "Assigned to me"
		collectionFilter: filter
		defaultFieldFilter.m_fieldId: "AssigneeIds"
		filterValue: "user"
	}

	EnableableFilterDelegate {
		id: withoutAssignees
		name: "Without assignees"
		collectionFilter: filter
		defaultFieldFilter.m_fieldId: "AssigneeIds"
		filterValue: ""
		allowEmptyFilterValue: true
	}

	TestCase {
		name: "EnableableFilterDelegate"
		when: windowShown

		function fieldValues(){
			let values = []
			let fields = filter.m_fieldsFilter.m_fieldFilters
			for (let i = 0; i < fields.count; ++i){
				values.push(fields.get(i).item.m_filterValue)
			}
			return values
		}

		// The badge of the filter button counts the active filters when the filter is told as changed
		function test_isActiveWhenTheFilterIsTold(){
			root.toldActive = []
			assignedToMe.openFilter()
			assignedToMe.openFilter()
			compare(root.toldActive, [true, false])
		}

		function test_switchRemovesOnlyItsOwnFilter(){
			assignedToMe.openFilter()
			withoutAssignees.openFilter()
			compare(fieldValues(), ["user", ""])

			assignedToMe.openFilter()
			compare(assignedToMe.isActive, false)
			compare(withoutAssignees.isActive, true)
			compare(fieldValues(), [""])

			withoutAssignees.openFilter()
			compare(fieldValues(), [])
		}
	}
}
