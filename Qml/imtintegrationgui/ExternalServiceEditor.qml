// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.15
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtcontrols 1.0
import imtgui 1.0

/**
	ExternalServiceEditor

	Settings of one external service, used by ExternalServicesPage. The editor only keeps what the user entered;
	the page saves and checks it (saveRequested(), checkRequested()).

	Only the fields of the chosen way to work are shown: an API key and a model belong to a service the server calls itself.
*/
Item {
	id: editor

	// The service as loaded, see ExternalServicesProvider.services. A new one has an empty ID.
	property var service: ({})
	property bool canEdit: true
	property bool saving: false
	property bool checking: false
	property bool backVisible: false
	property string errorText: ""
	property string checkText: ""
	property bool checkSucceeded: false
	property bool removeApiKey: false
	property int contentMargin: Style.marginXL

	readonly property bool isNew: !editor.service.id
	readonly property int workModeCount: editor.service.workModes ? editor.service.workModes.length : 0
	readonly property bool readOnly: !editor.canEdit || editor.saving
	property string workMode: ""
	readonly property bool isDirect: editor.workMode === "direct"
	readonly property bool usesEndpoint: editor.service.isEndpointEditable === true && (editor.isDirect || editor.service.isCustom === true)
	readonly property bool usesModel: editor.service.isModelService === true && editor.isDirect
	readonly property bool hasStoredKey: editor.service.hasApiKey === true && !editor.removeApiKey
	readonly property int contentHeight: editorColumn.height + 2 * editor.contentMargin

	signal saveRequested(var service)
	signal checkRequested(var service)
	signal removeRequested()
	signal closeRequested()

	QtObject {
		id: internal

		property string loadedState: ""
		property int modelCount: 0
	}

	Component.onCompleted: {
		editor.reset()
	}

	onServiceChanged: {
		editor.reset()
	}

	function workModeName(workMode){
		switch (workMode){
		case "direct":
			return qsTr("Connected to the server")
		case "local":
			return qsTr("On the user's computer")
		}

		return qsTr("By hand")
	}

	function workModeDescription(workMode){
		switch (workMode){
		case "direct":
			return qsTr("The server calls the service itself, with the API key of the organization.")
		case "local":
			return qsTr("The program on the user's computer works with the service, with the account of the user.")
		}

		return qsTr("The user works on the page of the service and transfers the files.")
	}

	function checkResultText(resultId){
		switch (resultId){
		case "connected":
			return qsTr("The connection works.")
		case "notSupported":
			return qsTr("This service offers no check. The first task shows whether the connection works.")
		case "invalidEndpoint":
			return qsTr("Enter a public address that begins with https://")
		case "apiKeyNeeded":
			return qsTr("Enter the API key first.")
		case "apiKeyRefused":
			return qsTr("The service refused the API key.")
		case "busy":
			return qsTr("Other connections are being checked. Try again in a moment.")
		case "unreachable":
			return qsTr("The service did not answer as expected. Check the address or try again later.")
		}

		return qsTr("The connection could not be checked.")
	}

	function reset(){
		let workModes = editor.service.workModes ? editor.service.workModes : []
		let items = []
		for (let i = 0; i < workModes.length; i++){
			items.push({"id": workModes[i], "name": editor.workModeName(workModes[i])})
		}

		workModeInput.currentIndex = editor.fillChoices(workModeModel, items, editor.service.workMode)
		editor.workMode = editor.choiceAt(workModeModel, workModeInput.currentIndex)
		modelsModel.clear()
		internal.modelCount = 0
		modelsInput.currentIndex = -1
		enabledSwitch.checked = editor.service.isEnabled === true
		defaultSwitch.checked = editor.service.isDefault === true
		nameInput.text = editor.service.name ? editor.service.name : ""
		endpointInput.text = editor.service.endpoint ? editor.service.endpoint : ""
		modelInput.text = editor.service.model ? editor.service.model : ""
		apiKeyInput.text = ""
		editor.removeApiKey = false
		editor.errorText = ""
		editor.checkText = ""
		internal.loadedState = JSON.stringify(editor.createService())
	}

	function isChanged(){
		return JSON.stringify(editor.createService()) !== internal.loadedState
	}

	function createService(){
		let apiKey = editor.isDirect ? apiKeyInput.text.trim() : ""
		let result = {
			"id": editor.service.id ? editor.service.id : "",
			"name": nameInput.text.trim(),
			"categoryId": editor.service.categoryId ? editor.service.categoryId : "",
			"workMode": editor.workMode,
			"isEnabled": enabledSwitch.checked,
			"isDefault": enabledSwitch.checked && defaultSwitch.checked,
			"endpoint": endpointInput.text.trim(),
			"model": modelInput.text.trim(),
			"apiKeyChange": "keep",
			"apiKey": apiKey
		}
		if (apiKey !== ""){
			result.apiKeyChange = "set"
		}
		else if (editor.removeApiKey){
			result.apiKeyChange = "clear"
		}

		return result
	}

	function showCheckResult(resultId, models){
		editor.checkSucceeded = resultId === "connected"
		editor.checkText = editor.checkResultText(resultId)

		let items = []
		for (let i = 0; i < models.length; i++){
			items.push({"id": models[i], "name": models[i]})
		}

		internal.modelCount = items.length
		modelsInput.currentIndex = editor.fillChoices(modelsModel, items, modelInput.text.trim())
	}

	function fillChoices(model, items, selectedId){
		model.clear()
		let selectedIndex = -1
		for (let i = 0; i < items.length; i++){
			let index = model.insertNewItem()
			model.setData("id", items[i].id, index)
			model.setData("name", items[i].name, index)
			if (items[i].id === selectedId){
				selectedIndex = index
			}
		}

		return selectedIndex
	}

	function choiceAt(model, index){
		if (index < 0 || index >= model.getItemsCount()){
			return ""
		}

		return String(model.getData("id", index))
	}

	TreeItemModel {
		id: workModeModel
	}

	TreeItemModel {
		id: modelsModel
	}

	Flickable {
		id: editorFlickable

		anchors.fill: parent
		contentHeight: editor.contentHeight
		boundsBehavior: Flickable.StopAtBounds
		clip: true

		Column {
			id: editorColumn

			x: editor.contentMargin
			y: editor.contentMargin
			width: Math.min(editorFlickable.width - 2 * editor.contentMargin, Style.sizeHintXXL)
			spacing: Style.marginL

			LinkButton {
				objectName: "ExternalServiceBack"

				visible: editor.backVisible
				text: "‹ " + qsTr("All services")

				onClicked: {
					editor.closeRequested()
				}
			}

			Column {
				width: parent.width
				spacing: Style.spacingXS

				BaseText {
					objectName: "ExternalServiceTitle"
					width: parent.width
					wrapMode: Text.WordWrap
					text: editor.isNew ? qsTr("New service") : editor.service.name
					font.pixelSize: Style.fontSizeXL
				}

				BaseText {
					width: parent.width
					visible: text !== ""
					wrapMode: Text.WordWrap
					text: editor.service.description ? editor.service.description : ""
					color: Style.subtitleColor
				}

				LinkButton {
					objectName: "ExternalServiceWebsite"

					visible: !!editor.service.website
					text: editor.service.website ? editor.service.website.replace("https://", "") : ""
					maximumWidth: parent.width

					onClicked: {
						Qt.openUrlExternally(editor.service.website)
					}
				}
			}

			GroupElementView {
				width: parent.width

				TextInputElementView {
					id: nameInput
					objectName: "ExternalServiceName"

					visible: editor.service.isCustom === true
					name: qsTr("Name")
					maximumLength: 60
					readOnly: editor.readOnly
				}

				SwitchElementView {
					id: enabledSwitch
					objectName: "ExternalServiceEnabled"

					name: qsTr("Use this service")
					description: qsTr("The members of the organization can choose it for their work")
					readOnly: editor.readOnly
				}

				SwitchElementView {
					id: defaultSwitch
					objectName: "ExternalServiceDefault"

					visible: enabledSwitch.checked
					name: qsTr("First choice")
					description: qsTr("Already chosen in a new task of this kind")
					readOnly: editor.readOnly
				}

				ComboBoxElementView {
					id: workModeInput
					objectName: "ExternalServiceWorkMode"

					name: qsTr("How it is used")
					description: editor.workModeDescription(editor.workMode)
					model: workModeModel
					changeable: !editor.readOnly && editor.workModeCount > 1

					onCurrentIndexChanged: {
						let workMode = editor.choiceAt(workModeModel, workModeInput.currentIndex)
						if (workMode !== ""){
							editor.workMode = workMode
						}
					}
				}
			}

			GroupElementView {
				width: parent.width
				visible: editor.isDirect || editor.usesEndpoint

				TextInputElementView {
					id: endpointInput
					objectName: "ExternalServiceEndpoint"

					visible: editor.usesEndpoint
					name: qsTr("Address")
					description: editor.isDirect ? qsTr("Address of the requests. A changed address needs the API key again.") : qsTr("Page of the service")
					placeHolderText: editor.isDirect ? "https://example.com/v1/chat/completions" : "https://example.com"
					maximumLength: 500
					readOnly: editor.readOnly
				}

				TextInputElementView {
					id: apiKeyInput
					objectName: "ExternalServiceApiKey"

					visible: editor.isDirect
					name: qsTr("API key")
					description: editor.hasStoredKey ? qsTr("A key is stored. Leave the field empty to keep it.") : editor.service.credentialHint ? editor.service.credentialHint : qsTr("No key is stored.")
					placeHolderText: editor.hasStoredKey ? "********" : qsTr("Enter the key")
					echoMode: TextInput.Password
					maximumLength: 8192
					readOnly: editor.readOnly
				}

				ButtonElementView {
					objectName: "ExternalServiceRemoveApiKey"

					visible: editor.isDirect && editor.hasStoredKey && editor.canEdit
					name: qsTr("Stored API key")
					description: qsTr("Removed when the settings are saved")
					text: qsTr("Remove")
					buttonEnabled: !editor.readOnly

					onClicked: {
						editor.removeApiKey = true
						apiKeyInput.text = ""
					}
				}

				TextInputElementView {
					id: modelInput
					objectName: "ExternalServiceModel"

					visible: editor.usesModel
					name: qsTr("Model")
					description: internal.modelCount > 0 ? "" : qsTr("The check of the connection loads the list of the models")
					placeHolderText: qsTr("Name of the model")
					maximumLength: 500
					readOnly: editor.readOnly
				}

				ComboBoxElementView {
					id: modelsInput
					objectName: "ExternalServiceModels"

					visible: editor.usesModel && editor.checkSucceeded && internal.modelCount > 0
					name: qsTr("Models of the service")
					model: modelsModel
					changeable: !editor.readOnly

					onCurrentIndexChanged: {
						let model = editor.choiceAt(modelsModel, modelsInput.currentIndex)
						if (model !== ""){
							modelInput.text = model
						}
					}
				}

				ButtonElementView {
					id: checkButton
					objectName: "ExternalServiceCheck"

					visible: editor.isDirect && editor.canEdit
					name: qsTr("Connection")
					description: editor.checkText !== "" ? editor.checkText : qsTr("The check costs nothing")
					descriptionColor: editor.checkText === "" ? Style.inactiveTextColor : editor.checkSucceeded ? Style.successColor : Style.errorTextColor
					text: editor.checking ? qsTr("Checking...") : qsTr("Check")
					buttonEnabled: !editor.readOnly && !editor.checking

					onClicked: {
						editor.checkText = ""
						editor.checkRequested(editor.createService())
					}
				}
			}

			BaseText {
				objectName: "ExternalServiceError"
				width: parent.width
				visible: editor.errorText !== ""
				wrapMode: Text.WordWrap
				text: editor.errorText
				color: Style.errorTextColor
			}

			Row {
				visible: editor.canEdit
				spacing: Style.marginM

				Button {
					objectName: "ExternalServiceSave"

					variant: "primary"
					enabled: !editor.readOnly
					text: editor.saving ? qsTr("Saving...") : qsTr("Save")

					onClicked: {
						editor.errorText = ""
						editor.saveRequested(editor.createService())
					}
				}

				Button {
					objectName: "ExternalServiceRemove"

					visible: editor.service.isCustom === true && !editor.isNew
					enabled: !editor.readOnly
					text: qsTr("Delete service")

					onClicked: {
						editor.removeRequested()
					}
				}
			}
		}
	}

	CustomScrollbar {
		anchors.right: parent.right
		anchors.top: editorFlickable.top
		anchors.bottom: editorFlickable.bottom
		secondSize: Style.marginM
		targetItem: editorFlickable
	}
}


