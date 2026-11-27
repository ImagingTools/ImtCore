// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcontrols 1.0
import imtauthgui 1.0
import imtcolgui 1.0
import imtguigql 1.0
import imtauthConnectedProductCredentialsSdl 1.0
import Qt.labs.platform 1.1 as QLP

/**
 * The card of an installed product: its catalog entry, its installation, access credentials and files,
 * the tokens of its servers, the permission tree it published and its administration.
 * Passwords are never loaded with the card; they are written on save and disclosed to a superuser one by one.
 */
ViewBase {
	id: container

	anchors.fill: parent
	contentColor: Style.baseColor

	property var tokenApiClient: null

	// The ID of the saved product. Tokens, roles and the tree refer to it, so it stays once stored.
	property string storedProductId: ""

	// The installation data: site, access URL, project, connection state, credentials and files
	property bool showInstallation: false

	// The access credentials page of an installation
	property bool showCredentials: true

	// The administration page of a stored product
	property bool showAdministration: true

	// List command of the projects an installed product may belong to; empty hides the project
	property string projectsCommandId: ""
	property string projectsTitleField: "name"

	// [{id, title, login, password, hasPassword, note}]; password holds only a newly typed value
	property var credentials: []
	// [{id, fileName, mimeType, url}]
	property var attachments: []
	// credentialId -> disclosed password, cleared after revealTimeoutMs
	property var revealedPasswords: ({})
	readonly property int revealTimeoutMs: 30000
	readonly property bool canRevealPasswords: AuthorizationController.loggedUserIsSuperuser()

	onStoredProductIdChanged: {
		multiPageView.updatePages()
	}

	onVisibleChanged: {
		container.updateAdministeredProduct()
	}

	Component.onDestruction: {
		container.releaseAdministeredProduct()
	}

	// The administration works in the context of its product, the rest of the console in its own.
	function updateAdministeredProduct(){
		let isAdministering = container.visible
					&& multiPageView.currentIndex === multiPageView.getIndexById("Administration")
		if (isAdministering){
			AuthorizationController.administeredProductId = container.storedProductId
		}
		else{
			container.releaseAdministeredProduct()
		}
	}

	// Another opened product may be administered by now, its context stays
	function releaseAdministeredProduct(){
		if (AuthorizationController.administeredProductId === container.storedProductId){
			AuthorizationController.administeredProductId = ""
		}
	}

	function updateGui(){
		if (container.model){
			var creds = []
			if (container.model.m_credentials){
				for (var i = 0; i < container.model.m_credentials.count; i++){
					var item = container.model.m_credentials.get(i).item
					if (item){
						creds.push({
									id: String(item.m_id || ""),
									title: String(item.m_title || ""),
									login: String(item.m_login || ""),
									password: "",
									hasPassword: !!item.m_hasPassword,
									note: String(item.m_note || "")
								})
					}
				}
			}
			container.credentials = creds

			var files = []
			if (container.model.m_attachments){
				for (var j = 0; j < container.model.m_attachments.count; j++){
					var attachment = container.model.m_attachments.get(j).item
					if (attachment){
						files.push({
									id: String(attachment.m_id || ""),
									fileName: String(attachment.m_fileName || attachment.m_id || ""),
									mimeType: String(attachment.m_mimeType || ""),
									url: String(attachment.m_url || "")
								})
					}
				}
			}
			container.attachments = files
		}

		var generalPage = multiPageView.getPageById("General")
		if (generalPage){
			generalPage.updateGui()
		}
	}

	function updateModel(){
		var generalPage = multiPageView.getPageById("General")
		if (generalPage){
			generalPage.updateModel()
		}

		if (!container.model || !container.showInstallation){
			return
		}

		container.model.emplaceCredentials()
		for (var i = 0; i < container.credentials.length; i++){
			var cred = container.credentials[i]
			var credItem = container.model.createCredentialsArrayElement()
			credItem.m_id = cred.id
			credItem.m_title = cred.title
			credItem.m_login = cred.login
			credItem.m_note = cred.note
			if (cred.password !== ""){
				credItem.m_password = cred.password
			}
			container.model.m_credentials.addElement(credItem)
		}

		container.model.emplaceAttachments()
		for (var j = 0; j < container.attachments.length; j++){
			var attachmentItem = container.model.createAttachmentsArrayElement()
			attachmentItem.m_id = container.attachments[j].id
			attachmentItem.m_fileName = container.attachments[j].fileName
			attachmentItem.m_mimeType = container.attachments[j].mimeType
			container.model.m_attachments.addElement(attachmentItem)
		}
	}

	function setCredentialField(index, field, value){
		var creds = container.credentials.slice()
		if (index < 0 || index >= creds.length || creds[index][field] === value){
			return
		}
		creds[index] = Object.assign({}, creds[index])
		creds[index][field] = value
		container.credentials = creds
		container.doUpdateModel()
	}

	function addCredential(){
		var creds = container.credentials.slice()
		creds.push({id: "", title: qsTr("New access"), login: "", password: "", hasPassword: false, note: ""})
		container.credentials = creds
		container.doUpdateModel()
	}

	function removeCredential(index){
		var creds = container.credentials.slice()
		creds.splice(index, 1)
		container.credentials = creds
		container.doUpdateModel()
	}

	function revealPassword(credentialId){
		if (!container.model || credentialId === ""){
			return
		}

		revealInput.m_productId = container.model.m_id
		revealInput.m_credentialId = credentialId
		revealRequest.pendingCredentialId = credentialId
		revealRequest.send(revealInput)
	}

	function removeAttachment(index){
		var files = container.attachments.slice()
		files.splice(index, 1)
		container.attachments = files
		container.doUpdateModel()
	}

	function addUploadedAttachment(attachmentId, fileName){
		var files = container.attachments.slice()
		files.push({id: attachmentId, fileName: fileName, mimeType: "", url: "../../files/" + attachmentId})
		container.attachments = files
		container.doUpdateModel()
	}

	function uploadAttachment(fileObj, fileName, localPath){
		var send = function(data){
			var xhr = new XMLHttpRequest()
			xhr.open("POST", "../../files/" + encodeURIComponent(fileName))
			xhr.onreadystatechange = function(){
				if (xhr.readyState === XMLHttpRequest.DONE){
					if (xhr.status === 200){
						container.addUploadedAttachment(xhr.responseText.trim(), fileName)
					}
					else{
						PopupManager.addErrorMessage(qsTr("Failed to upload file: %1").arg(fileName), true)
					}
				}
			}
			xhr.send(data)
		}

		if (Qt.platform.os === "web"){
			var reader = new FileReader()
			reader.readAsArrayBuffer(fileObj)
			reader.onload = function(){ send(reader.result) }
			reader.onerror = function(){
				PopupManager.addErrorMessage(qsTr("Failed to read file: %1").arg(fileName), true)
			}
		}
		else{
			attachmentFileIO.source = localPath
			send(attachmentFileIO.read())
		}
	}

	RevealConnectedProductCredentialInput {
		id: revealInput
	}

	GqlSdlRequestSender {
		id: revealRequest

		property string pendingCredentialId: ""

		gqlCommandId: ImtauthConnectedProductCredentialsSdlCommandIds.s_revealConnectedProductCredential
		requestType: 1

		sdlObjectComp: Component {
			RevealConnectedProductCredentialPayload {
				onFinished: {
					var revealed = Object.assign({}, container.revealedPasswords)
					revealed[revealRequest.pendingCredentialId] = m_password ? String(m_password) : ""
					container.revealedPasswords = revealed
					revealTimer.restart()
				}
			}
		}

		function onError(message, type){
			PopupManager.addErrorMessage(message, true)
		}
	}

	Timer {
		id: revealTimer
		interval: container.revealTimeoutMs
		repeat: false
		onTriggered: container.revealedPasswords = ({})
	}

	FileIO {
		id: attachmentFileIO
	}

	QLP.FileDialog {
		id: attachFileDialog
		title: qsTr("Attach file")
		fileMode: QLP.FileDialog.OpenFile

		onAccepted: {
			if (Qt.platform.os === "web"){
				var fileObj = attachFileDialog.file
				container.uploadAttachment(fileObj, fileObj.name || "attachment", "")
			}
			else{
				var filePath = String(attachFileDialog.file)
				var parts = filePath.replace("file:///", "").split("/")
				container.uploadAttachment(null, parts.length > 0 ? parts[parts.length - 1] : "attachment", filePath)
			}
		}
	}

	MultiPageView {
		id: multiPageView
		objectName: "ConnectedProductPages"
		anchors.fill: parent
		panelWidth: Style.sizeHintXXS

		onCurrentIndexChanged: {
			container.updateAdministeredProduct()
		}

		function addPageOnce(pageId, name, pageComp, icon){
			if (multiPageView.getIndexById(pageId) < 0){
				multiPageView.addPage(pageId, name, pageComp, icon)
			}
		}

		function updatePages(){
			multiPageView.addPageOnce("General", qsTr("General"), generalPageComp, "Icons/Settings")
			if (container.showInstallation){
				if (container.showCredentials){
					multiPageView.addPageOnce("Credentials", qsTr("Access"), credentialsPageComp, "Icons/Lock")
				}
				multiPageView.addPageOnce("Attachments", qsTr("Files"), attachmentsPageComp, "Icons/Attachment")
			}
			if (container.storedProductId !== ""){
				multiPageView.addPageOnce("Tokens", qsTr("Tokens"), tokensPageComp, "Icons/Key")
				if (container.showAdministration){
					multiPageView.addPageOnce("Administration", qsTr("Administration"), administrationPageComp, "Icons/Account")
				}
			}
		}

		Component.onCompleted: {
			multiPageView.updatePages()
			multiPageView.currentIndex = 0
		}
	}

	Component {
		id: tokensPageComp

		ConnectedProductTokensPage {
			productId: container.storedProductId
			apiClient: container.tokenApiClient
		}
	}

	Component {
		id: administrationPageComp

		AdministrationView {
			productId: container.storedProductId
		}
	}


	Component {
		id: generalPageComp

		Flickable {
			id: generalPage
			anchors.fill: parent
			contentHeight: generalColumn.height + 2 * Style.marginXL
			boundsBehavior: Flickable.StopAtBounds
			clip: true

			function updateGui(){
				if (!container.model){
					return
				}

				productIdInput.text = container.model.m_productId ? container.model.m_productId : ""
				nameInput.text = container.model.m_name ? container.model.m_name : ""
				baseProductIdInput.text = container.model.m_baseProductId ? container.model.m_baseProductId : ""
				clientIdInput.text = container.model.m_clientId ? container.model.m_clientId : ""
				descriptionInput.text = container.model.m_description ? container.model.m_description : ""
				locationInput.text = container.model.m_location ? container.model.m_location : ""
				accessUrlInput.text = container.model.m_accessUrl ? container.model.m_accessUrl : ""
				projectInput.selectedId = container.model.m_projectId ? container.model.m_projectId : ""
				statusInput.text = container.model.m_status ? container.model.m_status : ""
				lastConnectedInput.text = container.model.m_lastConnectedAt ? container.model.m_lastConnectedAt : ""
			}

			function updateModel(){
				if (!container.model){
					return
				}

				container.model.m_productId = productIdInput.text
				container.model.m_description = descriptionInput.text
				if (!container.showInstallation){
					container.model.m_name = nameInput.text

					return
				}

				container.model.m_location = locationInput.text
				container.model.m_accessUrl = accessUrlInput.text
				container.model.m_projectId = projectInput.selectedId
			}

			Component.onCompleted: {
				generalPage.updateGui()
			}

			Column {
				id: generalColumn
				y: Style.marginXL
				anchors.horizontalCenter: parent.horizontalCenter
				width: Math.min(parent.width - 2 * Style.marginXL, Style.contentWidthMax)
				spacing: Style.marginXL

				GroupHeaderView {
					width: parent.width
					title: qsTr("General")
					groupView: generalGroup
				}

				GroupElementView {
					id: generalGroup
					width: parent.width

					TextInputElementView {
						id: productIdInput
						objectName: "ConnectedProductIdInput"
						name: container.showInstallation ? qsTr("Name") : qsTr("Product-ID")
						readOnly: container.storedProductId !== ""
						description: container.showInstallation
									 ? (container.storedProductId === "" ? qsTr("<ProductId>-<ClientId> of the installation. It cannot be changed after saving: tokens, roles and permissions refer to it") : qsTr("Tokens, roles and permissions refer to this name, so it cannot be changed"))
									 : (container.storedProductId === "" ? qsTr("The ID cannot be changed after saving: tokens, roles and permissions refer to it") : qsTr("Tokens, roles and permissions refer to this ID, so it cannot be changed"))
						placeHolderText: container.showInstallation ? qsTr("Enter <ProductId>-<ClientId>") : qsTr("Enter the ID of the product")
						onEditingFinished: {
							container.doUpdateModel()
						}
						KeyNavigation.tab: container.showInstallation ? descriptionInput : nameInput
					}

					TextInputElementView {
						id: nameInput
						objectName: "ConnectedProductNameInput"
						name: qsTr("Name")
						visible: !container.showInstallation
						placeHolderText: qsTr("Enter the name")
						onEditingFinished: {
							container.doUpdateModel()
						}
						KeyNavigation.tab: descriptionInput
						KeyNavigation.backtab: productIdInput
					}

					TextInputElementView {
						id: baseProductIdInput
						objectName: "ConnectedProductBaseProductIdInput"
						name: qsTr("Product-ID")
						visible: container.showInstallation
						readOnly: true
					}

					TextInputElementView {
						id: clientIdInput
						objectName: "ConnectedProductClientIdInput"
						name: qsTr("Client-ID")
						visible: container.showInstallation
						readOnly: true
					}

					TextInputElementView {
						id: descriptionInput
						objectName: "ConnectedProductDescriptionInput"
						name: qsTr("Description")
						placeHolderText: qsTr("Enter the description")
						onEditingFinished: {
							container.doUpdateModel()
						}
						KeyNavigation.tab: locationInput
						KeyNavigation.backtab: container.showInstallation ? productIdInput : nameInput
					}
				}

				GroupHeaderView {
					width: parent.width
					visible: container.showInstallation
					title: qsTr("Installation")
					groupView: installationGroup
				}

				GroupElementView {
					id: installationGroup
					width: parent.width
					visible: container.showInstallation

					TextInputElementView {
						id: locationInput
						objectName: "ConnectedProductLocationInput"
						name: qsTr("Installation site")
						placeHolderText: qsTr("Customer, address, premises")
						onEditingFinished: {
							container.doUpdateModel()
						}
						KeyNavigation.tab: accessUrlInput
						KeyNavigation.backtab: descriptionInput
					}

					TextInputElementView {
						id: accessUrlInput
						objectName: "ConnectedProductAccessUrlInput"
						name: qsTr("Access URL")
						placeHolderText: "https://"
						onEditingFinished: {
							container.doUpdateModel()
						}
						KeyNavigation.backtab: locationInput
					}

					CollectionComboBoxElementView {
						id: projectInput
						objectName: "ConnectedProductProjectInput"
						name: qsTr("Project")
						visible: container.projectsCommandId !== ""
						commandId: container.projectsCommandId
						titleField: container.projectsTitleField
						onEdited: {
							container.doUpdateModel()
						}
					}
				}

				GroupHeaderView {
					width: parent.width
					visible: container.showInstallation
					title: qsTr("Connection")
					groupView: connectionGroup
				}

				GroupElementView {
					id: connectionGroup
					width: parent.width
					visible: container.showInstallation

					TextInputElementView {
						id: statusInput
						objectName: "ConnectedProductStatusInput"
						name: qsTr("State")
						readOnly: true
					}

					TextInputElementView {
						id: lastConnectedInput
						objectName: "ConnectedProductLastConnectedInput"
						name: qsTr("Last connected")
						readOnly: true
					}
				}
			}
		}
	}

	Component {
		id: credentialsPageComp

		Flickable {
			anchors.fill: parent
			anchors.margins: Style.marginXL
			contentHeight: credentialsColumn.height
			boundsBehavior: Flickable.StopAtBounds
			clip: true

			Column {
				id: credentialsColumn
				anchors.horizontalCenter: parent.horizontalCenter
				width: Math.min(parent.width, Style.contentWidthMax)
				spacing: Style.spacingL

				Row {
					spacing: Style.spacingM

					Text {
						anchors.verticalCenter: parent.verticalCenter
						text: qsTr("Access credentials")
						font.pixelSize: Style.fontSizeL
						font.bold: true
						color: Style.textColor
					}

					Button {
						objectName: "AddCredentialButton"
						text: qsTr("Add")
						onClicked: container.addCredential()
					}
				}

				Repeater {
					model: container.credentials

					Rectangle {
						id: credentialCard

						readonly property string revealedPassword: container.revealedPasswords[modelData.id] !== undefined
																	? container.revealedPasswords[modelData.id] : ""

						width: credentialsColumn.width
						height: credentialFields.height + Style.paddingM * 2
						radius: Style.radiusM
						color: Style.alternateBaseColor
						border.width: 1
						border.color: Style.borderColor

						Column {
							id: credentialFields
							x: Style.paddingM
							y: Style.paddingM
							width: parent.width - Style.paddingM * 2
							spacing: Style.spacingS

							CustomTextField {
								objectName: "CredentialTitleInput"
								width: parent.width
								height: Style.controlHeightM
								text: modelData.title
								placeHolderText: qsTr("Title, e.g. Administrator")
								onEditingFinished: container.setCredentialField(index, "title", text)
							}

							CustomTextField {
								objectName: "CredentialLoginInput"
								width: parent.width
								height: Style.controlHeightM
								text: modelData.login
								placeHolderText: qsTr("Login")
								onEditingFinished: container.setCredentialField(index, "login", text)
							}

							Row {
								width: parent.width
								spacing: Style.spacingS

								CustomTextField {
									objectName: "CredentialPasswordInput"
									width: parent.width - (revealButton.visible ? revealButton.width + Style.spacingS : 0)
									height: Style.controlHeightM
									echoMode: TextInput.Password
									text: modelData.password
									placeHolderText: modelData.hasPassword ? qsTr("Password is set; type to replace") : qsTr("Password")
									onEditingFinished: container.setCredentialField(index, "password", text)
								}

								Button {
									id: revealButton
									objectName: "RevealPasswordButton"
									visible: container.canRevealPasswords && modelData.hasPassword && modelData.id !== "" && container.storedProductId !== ""
									text: qsTr("Show")
									onClicked: container.revealPassword(modelData.id)
								}
							}

							Text {
								visible: credentialCard.revealedPassword !== ""
								text: qsTr("Password: %1").arg(credentialCard.revealedPassword)
								font.pixelSize: Style.fontSizeM
								color: Style.textColor
							}

							CustomTextField {
								objectName: "CredentialNoteInput"
								width: parent.width
								height: Style.controlHeightM
								text: modelData.note
								placeHolderText: qsTr("Note")
								onEditingFinished: container.setCredentialField(index, "note", text)
							}

							Button {
								objectName: "RemoveCredentialButton"
								text: qsTr("Remove")
								onClicked: container.removeCredential(index)
							}
						}
					}
				}
			}
		}
	}

	Component {
		id: attachmentsPageComp

		Flickable {
			anchors.fill: parent
			anchors.margins: Style.marginXL
			contentHeight: attachmentsColumn.height
			boundsBehavior: Flickable.StopAtBounds
			clip: true

			Column {
				id: attachmentsColumn
				anchors.horizontalCenter: parent.horizontalCenter
				width: Math.min(parent.width, Style.contentWidthMax)
				spacing: Style.spacingM

				Row {
					spacing: Style.spacingM

					Text {
						anchors.verticalCenter: parent.verticalCenter
						text: qsTr("Additional files")
						font.pixelSize: Style.fontSizeL
						font.bold: true
						color: Style.textColor
					}

					Button {
						objectName: "AttachFileButton"
						text: qsTr("Attach")
						onClicked: attachFileDialog.open()
					}
				}

				Text {
					visible: container.attachments.length === 0
					text: qsTr("No files attached")
					font.pixelSize: Style.fontSizeM
					color: Style.inactiveTextColor
				}

				Repeater {
					model: container.attachments

					Row {
						spacing: Style.spacingM

						Text {
							anchors.verticalCenter: parent.verticalCenter
							text: modelData.fileName
							font.pixelSize: Style.fontSizeM
							font.underline: true
							color: Style.linkColor

							MouseArea {
								anchors.fill: parent
								cursorShape: Qt.PointingHandCursor
								onClicked: Qt.openUrlExternally(modelData.url)
							}
						}

						Button {
							objectName: "RemoveAttachmentButton"
							text: qsTr("Remove")
							onClicked: container.removeAttachment(index)
						}
					}
				}
			}
		}
	}
}