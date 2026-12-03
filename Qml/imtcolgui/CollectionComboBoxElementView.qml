// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcontrols 1.0
import imtcolgui 1.0

/*!
	\qmltype CollectionComboBoxElementView
	\inqmlmodule imtcolgui
	\brief ElementView with a \c CollectionComboBox: one row of a small collection, the host keeps only its id.

	\qml
	CollectionComboBoxElementView {
		name: qsTr("Project")
		commandId: SupportProjectsSdlCommandIds.s_projectsList
		titleField: "name"
		onEdited: model.m_projectId = id
	}
	\endqml
*/
ElementView {
	id: root

	property string commandId: ""
	property string idField: "id"
	property string titleField: "name"
	property string noneText: qsTr("None")
	property bool changeable: true

	//! Id of the chosen row, empty for none.
	property string selectedId: ""

	//! The user chose another row.
	signal edited(string id)

	controlComp: Component {
		CollectionComboBox {
			id: comboBox
			objectName: "CollectionComboBox"

			width: root.fittedControlWidth
			height: root.controlHeight
			commandId: root.commandId
			idField: root.idField
			titleField: root.titleField
			noneText: root.noneText
			changeable: root.changeable

			Component.onCompleted: {
				comboBox.selectedId = root.selectedId
			}

			onEdited: {
				root.selectedId = id
				root.edited(id)
			}

			Connections {
				target: root

				function onSelectedIdChanged(){
					if (comboBox.selectedId !== root.selectedId){
						comboBox.selectedId = root.selectedId
					}
				}
			}
		}
	}
}