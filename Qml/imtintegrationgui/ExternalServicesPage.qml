// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.15
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtcontrols 1.0
import imtgui 1.0
import imtauthgui 1.0
import imtintegrationgui 1.0

/**
	ExternalServicesPage

	Page with the external services of the organization, e.g. language models, generators and converters. The product
	describes its services and their categories in the composition of the server (ImtIntegrationPck/ExternalService); the
	page shows what it gets, so it needs no changes for another product.

	On a wide page the settings are next to the list. On a narrow one, e.g. on a phone, they take its place.
*/
Item {
	id: servicesPage

	property string permissionPath: ""

	// Whether the user may change the settings; the server checks it again.
	property bool canEdit: PermissionsController.checkPermission("/ExternalServices/Edit")
	property string selectedId: ""

	readonly property bool compact: servicesPage.width < Style.sizeHintXXL
	readonly property bool editorVisible: servicesPage.currentService !== null
	property var currentService: null
	property alias provider: servicesProvider

	QtObject {
		id: internal

		property var pendingAction: null
	}

	onCompactChanged: {
		servicesPage.selectFirst()
	}

	function selectFirst(){
		if (!servicesPage.compact && servicesPage.currentService === null && servicesProvider.services.length > 0){
			servicesPage.openService(servicesProvider.services[0].id)
		}
	}

	function openService(serviceId){
		servicesPage.selectedId = serviceId
		servicesPage.currentService = servicesProvider.findService(serviceId)
	}

	function createService(category){
		servicesPage.selectedId = ""
		servicesPage.currentService = {
			"id": "",
			"categoryId": category.id,
			"isCustom": true,
			"isEnabled": true,
			"isEndpointEditable": true,
			"isModelService": category.isModelCategory,
			"workModes": category.workModes,
			"workMode": "manual"
		}
	}

	// Entered settings are not lost without a question
	function leaveEditor(action){
		if (servicesPage.canEdit && servicesPage.currentService !== null && serviceEditor.isChanged()){
			internal.pendingAction = action
			ModalDialogManager.openDialog(leaveDialogComp, {})

			return
		}

		action()
	}

	ExternalServicesProvider {
		id: servicesProvider

		onLoaded: {
			if (servicesPage.selectedId !== ""){
				servicesPage.openService(servicesPage.selectedId)
			}
			servicesPage.selectFirst()
		}

		onSaved: {
			servicesPage.selectedId = serviceId
			servicesProvider.load()
			PopupManager.addSuccessMessage(qsTr("The settings were saved."))
		}

		onRemoved: {
			servicesPage.selectedId = ""
			servicesPage.currentService = null
			servicesProvider.load()
		}

		onSaveFailed: {
			serviceEditor.errorText = errorText
		}

		onChecked: {
			serviceEditor.showCheckResult(resultId, models)
		}
	}

	Rectangle {
		anchors.fill: parent
		color: Style.baseColor
	}

	Item {
		id: listPane

		visible: !servicesPage.compact || !servicesPage.editorVisible
		anchors.left: parent.left
		anchors.top: parent.top
		anchors.bottom: parent.bottom
		width: servicesPage.compact ? parent.width : Style.sizeHintXS

		Flickable {
			id: listFlickable

			anchors.fill: parent
			contentHeight: listColumn.height + 2 * Style.marginM
			boundsBehavior: Flickable.StopAtBounds
			clip: true

			Column {
				id: listColumn

				x: Style.marginM
				y: Style.marginM
				width: listFlickable.width - 2 * Style.marginM
				spacing: Style.marginL

				Repeater {
					model: servicesProvider.categories

					delegate: Column {
						id: categoryDelegate

						readonly property var category: modelData

						width: listColumn.width
						spacing: Style.spacingXXS

						Item {
							width: parent.width
							height: Style.controlHeightM

							BaseText {
								anchors.left: parent.left
								anchors.leftMargin: Style.marginM
								anchors.right: addButton.left
								anchors.rightMargin: Style.marginM
								anchors.verticalCenter: parent.verticalCenter
								text: categoryDelegate.category.name
								font.bold: true
							}

							LinkButton {
								id: addButton
								objectName: "ExternalServiceAdd_" + categoryDelegate.category.id

								anchors.right: parent.right
								anchors.rightMargin: Style.marginM
								anchors.verticalCenter: parent.verticalCenter
								visible: servicesPage.canEdit
								text: "+ " + qsTr("Add")

								onClicked: {
									servicesPage.leaveEditor(function(){
										servicesPage.createService(categoryDelegate.category)
									})
								}
							}
						}

						Repeater {
							model: servicesProvider.services.filter(function(service){
								return service.categoryId === categoryDelegate.category.id
							})

							delegate: ExternalServiceListItem {
								objectName: "ExternalService_" + modelData.id
								width: categoryDelegate.width
								service: modelData
								isSelected: !servicesPage.compact && modelData.id === servicesPage.selectedId

								onClicked: {
									let serviceId = modelData.id
									servicesPage.leaveEditor(function(){
										servicesPage.openService(serviceId)
									})
								}
							}
						}
					}
				}
			}
		}

		CustomScrollbar {
			anchors.right: parent.right
			anchors.top: listFlickable.top
			anchors.bottom: listFlickable.bottom
			secondSize: Style.marginM
			targetItem: listFlickable
		}

		BaseText {
			objectName: "ExternalServicesError"
			anchors.centerIn: parent
			width: parent.width - 2 * Style.marginL
			visible: servicesProvider.errorText !== ""
			wrapMode: Text.WordWrap
			horizontalAlignment: Text.AlignHCenter
			text: servicesProvider.errorText
			color: Style.errorTextColor
		}

		Loading {
			anchors.fill: parent
			visible: servicesProvider.loading && servicesProvider.services.length === 0
		}
	}

	Rectangle {
		id: paneBorder

		visible: !servicesPage.compact
		anchors.left: listPane.right
		anchors.top: parent.top
		anchors.bottom: parent.bottom
		width: 1
		color: Style.borderColor
	}

	ExternalServiceEditor {
		id: serviceEditor
		objectName: "ExternalServiceEditor"

		anchors.left: servicesPage.compact ? parent.left : paneBorder.right
		anchors.right: parent.right
		anchors.top: parent.top
		anchors.bottom: parent.bottom
		visible: servicesPage.editorVisible
		service: servicesPage.currentService !== null ? servicesPage.currentService : ({})
		canEdit: servicesPage.canEdit
		saving: servicesProvider.saving
		checking: servicesProvider.checking
		backVisible: servicesPage.compact
		contentMargin: servicesPage.compact ? Style.marginL : Style.marginXL

		onSaveRequested: {
			servicesProvider.save(service)
		}

		onCheckRequested: {
			servicesProvider.check(service)
		}

		onRemoveRequested: {
			ModalDialogManager.openDialog(removeDialogComp, {"message": qsTr("Delete the service '%1' and its settings?").arg(servicesPage.currentService.name)})
		}

		onCloseRequested: {
			servicesPage.leaveEditor(function(){
				servicesPage.selectedId = ""
				servicesPage.currentService = null
			})
		}
	}

	Component {
		id: leaveDialogComp

		MessageDialog {
			title: qsTr("Settings not saved")
			message: qsTr("Discard the changes of this service?")
			destructive: true

			onFinished: {
				if (buttonId == Enums.yes && internal.pendingAction){
					internal.pendingAction()
				}
				internal.pendingAction = null
			}
		}
	}

	Component {
		id: removeDialogComp

		MessageDialog {
			title: qsTr("Delete service")
			destructive: true

			onFinished: {
				if (buttonId == Enums.yes){
					servicesProvider.remove(servicesPage.selectedId)
				}
			}
		}
	}
}


