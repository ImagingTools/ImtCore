// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.15
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcontrols 1.0
import imtauthgui 1.0

/**
 * ProfileTokensPage
 *
 * Access Tokens tab of the ProfileView — lists the user's Personal Access Tokens
 * and hosts the "New Token" dialog (with the permission-scopes tree).
 *
 * Transport-free: token list / create / delete / revoke and the scopes provider
 * all come from the injected `apiClient` (ProfileApiClient contract). Previously
 * this UI lived in imtgui/Params/PatTokenParamEditor.qml inside application Settings.
 */
ViewBase {
	id: tokensPage

	anchors.fill: parent
	commandsPanelVisible: false
	contentColor: Style.baseColor

	property var apiClient: null
	// PersonalAccessTokenList model (opaque), the rows of the table
	property var tokenList: null
	// The selected token; null for none
	property var __selectedToken: null
	// The open dialog of a new token, it tells a refusal of the server itself
	property var __newTokenDialog: null
	property string __createdToken: ""

	// Same onCompleted + onApiClientChanged race as ProfileView — load once.
	property bool __tokenListLoadDone: false

	Component.onCompleted: {
		tokensPage.__ensureTokenListLoad()
	}

	// See ProfileView's onApiClientChanged for why this is needed: apiClient is
	// injected through several Loader layers and may not be settled yet when
	// Component.onCompleted above runs.
	onApiClientChanged: {
		if (!tokensPage.apiClient) {
			tokensPage.__tokenListLoadDone = false
			return
		}
		tokensPage.__ensureTokenListLoad()
	}

	function __ensureTokenListLoad() {
		if (!tokensPage.apiClient)
			return
		if (tokensPage.__tokenListLoadDone)
			return
		tokensPage.__tokenListLoadDone = true
		tokensPage.apiClient.getTokenList()
	}

	Connections {
		target: tokensPage.apiClient ? tokensPage.apiClient : null
		function onTokenListReceived(tokens) {
			tokensPage.tokenList = tokens
			tokensPage.__updateRows()
		}
		function onTokenCreated(token) {
			if (tokensPage.__newTokenDialog)
				tokensPage.__newTokenDialog.finished(Enums.ok)
			// Opened after the dialog of the new token is closed
			tokensPage.__createdToken = token
			Qt.callLater(tokensPage.__showCreatedToken)
		}
		function onTokenDeleted(message) {
			banner.show(qsTr("The token was deleted"), false)
		}
		function onTokenRevoked(message) {
			banner.show(qsTr("The token was revoked"), false)
		}
		function onTokenOperationFailed(message) {
			let text = message || qsTr("Unable to complete the request.")
			if (tokensPage.__newTokenDialog)
				tokensPage.__newTokenDialog.showRefusal(text)
			else
				banner.show(text, true)
		}
	}

	function __showCreatedToken() {
		ModalDialogManager.openDialog(tokenCreatedDialogComp, {"token": tokensPage.__createdToken})
		tokensPage.__createdToken = ""
	}

	function __tokenStatus(token) {
		if (token.m_revoked)
			return qsTr("Revoked")
		if (token.m_expiresAt && new Date(token.m_expiresAt) < new Date())
			return qsTr("Expired")
		return qsTr("Active")
	}

	function __updateRows() {
		let rows = []
		for (let i = 0; i < tokensPage.__tokenCount; i++) {
			let token = tokensPage.tokenList.m_tokens.get(i).item
			rows.push({
				id: token.m_id,
				name: token.m_name,
				description: token.m_description || "",
				expires: token.m_expiresAt ? Functions.dateText(token.m_expiresAt) : qsTr("Never"),
				lastUsed: token.m_lastUsedAt ? Functions.dateTimeText(token.m_lastUsedAt) : qsTr("Never"),
				status: tokensPage.__tokenStatus(token)
			})
		}
		tokenTable.model = rows
	}

	function __updateSelection() {
		let selectedIds = tokenTable.selectionManager.selectedIds
		tokensPage.__selectedToken = null
		for (let i = 0; i < tokensPage.__tokenCount && selectedIds.length === 1; i++) {
			let token = tokensPage.tokenList.m_tokens.get(i).item
			if (token.m_id === selectedIds[0])
				tokensPage.__selectedToken = token
		}
	}

	function __confirmRevoke() {
		let tokenId = tokensPage.__selectedToken.m_id
		ModalDialogManager.showConfirmationDialog(
			qsTr("Revoke the token?"),
			qsTr("Scripts and integrations that use \"%1\" lose the access at once. This cannot be undone.").arg(tokensPage.__selectedToken.m_name),
			function(result) {
				if (result === Enums.yes && tokensPage.apiClient)
					tokensPage.apiClient.revokeToken(tokenId)
			}, true
		)
	}

	function __confirmDelete() {
		let tokenId = tokensPage.__selectedToken.m_id
		ModalDialogManager.showConfirmationDialog(
			qsTr("Delete the token?"),
			qsTr("\"%1\" is removed from the list. Scripts and integrations that still use it lose the access at once. This cannot be undone.").arg(tokensPage.__selectedToken.m_name),
			function(result) {
				if (result === Enums.yes && tokensPage.apiClient)
					tokensPage.apiClient.deleteToken(tokenId)
			}, true
		)
	}

	readonly property int __tokenCount: tokensPage.tokenList && tokensPage.tokenList.m_tokens ? tokensPage.tokenList.m_tokens.count : 0

	ProfileNoticeBanner {
		id: banner
		anchors.top: parent.top
		anchors.left: parent.left
		anchors.right: parent.right
		anchors.margins: Style.marginXL
	}

	CustomScrollbar {
		id: scrollbar
		z: parent.z + 1
		anchors.right: parent.right
		anchors.top: flickable.top
		anchors.bottom: flickable.bottom
		secondSize: Style.marginM
		targetItem: flickable
	}

	Flickable {
		id: flickable
		anchors.top: banner.visible ? banner.bottom : parent.top
		anchors.left: parent.left
		anchors.right: parent.right
		anchors.bottom: parent.bottom
		anchors.margins: Style.marginXL
		anchors.topMargin: banner.visible ? Style.marginM : Style.marginXL
		contentWidth: width
		contentHeight: bodyColumn.height + Style.marginXL
		boundsBehavior: Flickable.StopAtBounds
		clip: true

		Column {
			id: bodyColumn
			width: parent.width
			spacing: Style.marginXL

			// --- Header ---
			Column {
				width: parent.width
				spacing: Style.marginXS

				Text {
					text: qsTr("Access tokens")
					font.family: Style.fontFamilyBold
					font.pixelSize: Style.fontSizeXL
					font.bold: true
					color: Style.textColor
				}

				Row {
					width: parent.width
					spacing: Style.marginM

					Text {
						anchors.verticalCenter: parent.verticalCenter
						width: parent.width - tokenCommands.width - parent.spacing
						text: qsTr("Tokens let scripts and integrations authenticate as you.")
						font.pixelSize: Style.fontSizeM
						font.family: Style.fontFamily
						color: Style.textColor
						wrapMode: Text.WordWrap
					}

					Row {
						id: tokenCommands
						anchors.verticalCenter: parent.verticalCenter
						spacing: Style.marginM

						Button {
							visible: tokenTable.visible
							enabled: tokensPage.__selectedToken !== null && !tokensPage.__selectedToken.m_revoked
							text: qsTr("Revoke")
							onClicked: {
								tokensPage.__confirmRevoke()
							}
						}

						Button {
							visible: tokenTable.visible
							enabled: tokensPage.__selectedToken !== null
							text: qsTr("Delete")
							onClicked: {
								tokensPage.__confirmDelete()
							}
						}

						Button {
							text: qsTr("New Token")
							decorator: Component {
								ButtonDecorator {
									widthDefault: Style.buttonWidthXXL
								}
							}
							onClicked: {
								ModalDialogManager.openDialog(addTokenDialogComp, {})
							}
						}
					}
				}
			}

			// --- Token list ---
			SimpleCollectionTable {
				id: tokenTable
				objectName: "TokenTable"
				width: parent.width
				height: tokenTable.contentHeight + Style.marginM + Style.marginL
				visible: tokensPage.__tokenCount > 0
				filterEnabled: false
				horizontalMargin: 0
				columnIds: ["name", "description", "expires", "lastUsed", "status"]
				columnNames: [qsTr("Name"), qsTr("Description"), qsTr("Expires"), qsTr("Last used"), qsTr("Status")]
				columnWidthPercents: [26, 26, 14, 20, 14]

				Component.onCompleted: {
					tokenTable.table.isMultiSelect = false
				}

				Connections {
					target: tokenTable.selectionManager
					function onSelectionChanged() {
						tokensPage.__updateSelection()
					}
				}
			}

			// --- Empty state ---
			Text {
				width: parent.width
				visible: tokensPage.tokenList !== null && !tokenTable.visible
				text: qsTr("You don't have any access tokens yet. Create one to let a script or integration authenticate as you.")
				color: Style.inactiveTextColor
				font.family: Style.fontFamily
				font.pixelSize: Style.fontSizeM
				wrapMode: Text.WordWrap
			}
		}
	}

	// Token created — show the freshly generated secret once.
	Component {
		id: tokenCreatedDialogComp
		Dialog {
			id: tokenCreatedDialog
			title: qsTr("Token Created Successfully")
			canMove: false
			width: Style.sizeHintL
			backgroundColor: Style.baseColor

			Component.onCompleted: {
				addButton(Enums.ok, qsTr("OK"), true)
			}

			property string token
			contentComp: Component {
				Item {
					width: tokenCreatedDialog.width
					height: tokenContent.height + 2 * Style.marginL
					Column {
						id: tokenContent
						anchors.horizontalCenter: parent.horizontalCenter
						anchors.top: parent.top
						anchors.topMargin: Style.marginL
						width: parent.width - 2 * Style.marginL
						spacing: Style.marginL

						BaseText {
							width: parent.width
							wrapMode: Text.WordWrap
							text: qsTr("Copy the token now and keep it in a safe place. It is not shown again.")
						}

						CustomTextField {
							id: tokenInput
							objectName: "TokenValueField"
							width: parent.width
							readOnly: true
							text: tokenCreatedDialog.token
							height: Style.controlHeightM
							focus: true

							property bool copied: false
							ToolButton {
								objectName: "CopyTokenButton"
								z: parent.z + 1
								anchors.verticalCenter: parent.verticalCenter
								anchors.right: parent.right
								anchors.rightMargin: Style.marginL
								width: Style.buttonWidthM
								height: width
								enabled: !tokenInput.copied
								iconSource: tokenInput.copied ?
												"qrc:/" + Style.getIconPath("Icons/Ok", Icon.State.On, Icon.Mode.Normal) :
												"qrc:/" + Style.getIconPath("Icons/Copy", Icon.State.On, Icon.Mode.Normal)
								tooltipText: tokenInput.copied ? qsTr("The token is copied") : qsTr("Copy the token")
								onClicked: {
									if (!tokenInput.copied) {
										tokenInput.selectAll()
										tokenInput.copy()
										tokenInput.copied = true
									}
								}
							}
						}
					}
				}
			}
		}
	}

	// New Personal Access Token — metadata + permission scopes.
	Component {
		id: addTokenDialogComp

		Dialog {
			id: addDialog
			title: qsTr("New Personal Access Token")
			width: Math.max(Style.sizeHintXXL, Math.min(ModalDialogManager.activeView.width - 2 * Style.marginXXL, Style.sizeHintXXL + Style.sizeHintBXS))
			height: Math.max(Style.sizeHintM, Math.min(ModalDialogManager.activeView.height - 2 * Style.marginXXL, Style.sizeHintXXXL))
			backgroundColor: Style.baseColor
			// Open until the server has created the token: a refusal does not cost the typed data
			notClosingButtons: Enums.apply
			property bool isWaiting: false

			property string tokenName: ""
			property string tokenDescription: ""
			property int expirationDays: 30
			property var selectedScopes: []

			function computeExpiresAtIso() {
				if (addDialog.expirationDays <= 0)
					return ""
				var d = new Date()
				d.setDate(d.getDate() + addDialog.expirationDays)
				return d.toISOString()
			}

			Component.onCompleted: {
				clearButtons()
				addButton(Enums.apply, qsTr("Generate Token"), false)
				addButton(Enums.cancel, qsTr("Cancel"), true)
				tokensPage.__newTokenDialog = addDialog
			}

			Component.onDestruction: {
				tokensPage.__newTokenDialog = null
			}

			function showRefusal(message) {
				addDialog.isWaiting = false
				addDialog.contentItem.showRefusal(message)
			}

			onFinished: {
				if (buttonId !== Enums.apply || addDialog.isWaiting || !tokensPage.apiClient)
					return

				addDialog.isWaiting = true
				tokensPage.apiClient.createToken(tokenName.trim(), tokenDescription, selectedScopes, computeExpiresAtIso())
			}

			contentComp: Component {
				Item {
					id: contentItem
					width: addDialog.width
					height: addDialog.height - Style.controlHeightL - Style.controlHeightM - 2 * Style.marginL

					function checkAddButtonEnabled() {
						var hasName = nameInputElementView.text.trim() !== ""
						var hasExpiration = expirationCb.currentIndex >= 0
						var checkedIds = scopesPermissionsView.getCheckedIds()
						var hasScopes = checkedIds.length > 0
						addDialog.selectedScopes = checkedIds
						addDialog.setButtonEnabled(Enums.apply, hasName && hasExpiration && hasScopes)

						validationHint.isRefusal = false
						if (!hasName)
							validationHint.text = qsTr("Enter a token name to continue")
						else if (!hasScopes)
							validationHint.text = qsTr("Select at least one permission")
						else
							validationHint.text = ""
					}

					function showRefusal(message) {
						validationHint.isRefusal = true
						validationHint.text = message
					}

					property bool scopesLoading: true
					property bool scopesEmpty: false

					Connections {
						target: tokensPage.apiClient ? tokensPage.apiClient.permissionsProvider : null
						function onUserPermissionsReceived() {
							var userPermissions = tokensPage.apiClient.permissionsProvider.userPermissions
							scopesPermissionsView.rebuildFromFlatArray(userPermissions)
							contentItem.scopesEmpty = !userPermissions || userPermissions.length === 0
							contentItem.scopesLoading = false
						}
						function onRequestFailed(message, tenantId) {
							contentItem.scopesEmpty = true
							contentItem.scopesLoading = false
						}
					}

					Component.onCompleted: {
						nameInputElementView.forceActiveFocus()
						contentItem.scopesLoading = true
						if (tokensPage.apiClient && tokensPage.apiClient.permissionsProvider)
							tokensPage.apiClient.permissionsProvider.requestUserPermissions()
					}

					// --- Top section: token metadata (compact horizontal grid) ---
					Item {
						id: formSection
						anchors.left: parent.left
						anchors.right: parent.right
						anchors.top: parent.top
						anchors.leftMargin: Style.marginXL
						anchors.rightMargin: Style.marginXL
						anchors.topMargin: Style.marginL
						height: formRow.height + descriptionRow.height + Style.marginM

						// Row 1: Name + Expiration side by side
						Row {
							id: formRow
							anchors.left: parent.left
							anchors.right: parent.right
							anchors.top: parent.top
							spacing: Style.marginXL

							Column {
								width: (formRow.width - Style.marginXL) * 0.6
								spacing: Style.marginXS

								Text {
									text: qsTr("Token Name")
									font.pixelSize: Style.fontSizeS
									color: Style.inactiveTextColor
								}
								CustomTextField {
									id: nameInputElementView
									objectName: "TokenNameInput"
									width: parent.width
									height: Style.controlHeightM
									placeHolderText: qsTr("e.g. CI/CD Pipeline, API Client...")
									text: addDialog.tokenName
									onTextChanged: {
										addDialog.tokenName = nameInputElementView.text
										contentItem.checkAddButtonEnabled()
									}
									RegularExpressionValidator {
										id: notEmptyRegexp
										regularExpression: /^(?!\s*$).+/
									}
								}
							}

							Column {
								width: (formRow.width - Style.marginXL) * 0.4
								spacing: Style.marginXS

								Text {
									text: qsTr("Expiration")
									font.pixelSize: Style.fontSizeS
									color: Style.inactiveTextColor
								}
								ComboBox {
									id: expirationCb
									width: parent.width
									height: Style.controlHeightM
									model: expirationModel
									TreeItemModel {
										id: expirationModel
										Component.onCompleted: {
											var index = expirationModel.insertNewItem()
											expirationModel.setData("id", "7", index)
											expirationModel.setData("name", qsTr("7 Days"), index)

											index = expirationModel.insertNewItem()
											expirationModel.setData("id", "30", index)
											expirationModel.setData("name", qsTr("30 Days"), index)

											index = expirationModel.insertNewItem()
											expirationModel.setData("id", "60", index)
											expirationModel.setData("name", qsTr("60 Days"), index)

											index = expirationModel.insertNewItem()
											expirationModel.setData("id", "90", index)
											expirationModel.setData("name", qsTr("90 Days"), index)

											index = expirationModel.insertNewItem()
											expirationModel.setData("id", "unlimited", index)
											expirationModel.setData("name", qsTr("No Expiration"), index)
										}
									}

									function updateExpirationDays() {
										var id = expirationModel.getData("id", currentIndex)
										if (id === "unlimited" || id === "" || id === undefined || id === null)
											addDialog.expirationDays = 0
										else
											addDialog.expirationDays = Number(id)
									}

									onCurrentIndexChanged: {
										updateExpirationDays()
										contentItem.checkAddButtonEnabled()
									}

									Component.onCompleted: {
										currentIndex = 4
										updateExpirationDays()
									}
								}
							}
						}

						// Row 2: Description (full width)
						Column {
							id: descriptionRow
							anchors.left: parent.left
							anchors.right: parent.right
							anchors.top: formRow.bottom
							anchors.topMargin: Style.marginM
							spacing: Style.marginXS

							Text {
								text: qsTr("Description (optional)")
								font.pixelSize: Style.fontSizeS
								color: Style.inactiveTextColor
							}
							CustomTextField {
								objectName: "TokenDescriptionInput"
								width: parent.width
								height: Style.controlHeightM
								placeHolderText: qsTr("What will this token be used for?")
								id: descriptionInput
								text: addDialog.tokenDescription
								onTextChanged: {
									addDialog.tokenDescription = descriptionInput.text
								}
							}
						}
					}

					BaseText {
						id: validationHint
						objectName: "TokenHint"
						// The server refused the token; otherwise the text tells what is still missing
						property bool isRefusal: false
						anchors.left: parent.left
						anchors.right: parent.right
						anchors.top: formSection.bottom
						anchors.leftMargin: Style.marginXL
						anchors.rightMargin: Style.marginXL
						anchors.topMargin: Style.marginS
						font.pixelSize: Style.fontSizeS
						color: validationHint.isRefusal ? Style.errorTextColor : Style.inactiveTextColor
						wrapMode: Text.WordWrap
						text: qsTr("Enter a token name to continue")
						height: text !== "" ? implicitHeight : 0
						visible: text !== ""
					}

					// --- Bottom section: Permissions tree (takes all remaining space) ---
					Item {
						id: scopesSection
						anchors.left: parent.left
						anchors.right: parent.right
						anchors.top: validationHint.visible ? validationHint.bottom : formSection.bottom
						anchors.bottom: parent.bottom
						anchors.leftMargin: Style.marginXL
						anchors.rightMargin: Style.marginXL
						anchors.topMargin: Style.marginL
						anchors.bottomMargin: Style.marginS

						Row {
							id: scopesHeader
							anchors.left: parent.left
							anchors.right: parent.right
							anchors.top: parent.top
							spacing: Style.marginS

							BaseText {
								text: qsTr("Select Permissions")
								font.pixelSize: Style.fontSizeL
								font.bold: true
								anchors.verticalCenter: parent.verticalCenter
							}
							BaseText {
								text: qsTr("— grant only the access this token needs")
								font.pixelSize: Style.fontSizeS
								color: Style.inactiveTextColor
								anchors.verticalCenter: parent.verticalCenter
								visible: !contentItem.scopesLoading && !contentItem.scopesEmpty
							}
						}

						Rectangle {
							id: scopesArea
							anchors.left: parent.left
							anchors.right: parent.right
							anchors.top: scopesHeader.bottom
							anchors.topMargin: Style.marginS
							anchors.bottom: parent.bottom
							color: Style.baseColor
							border.width: 1
							border.color: Style.borderColor
							radius: Style.radiusM
							clip: true

							PermissionsTableView {
								id: scopesPermissionsView
								anchors.fill: parent
								anchors.leftMargin: Style.marginM
								anchors.rightMargin: Style.marginM
								anchors.topMargin: Style.marginXS
								anchors.bottomMargin: Style.marginS
								controlPanelTopMargin: Style.marginS
								treeTopMargin: Style.marginXS
								treeBottomMargin: Style.marginS
								readOnly: false
								showControlPanel: true
								visible: !contentItem.scopesLoading && !contentItem.scopesEmpty
								onSelectionChanged: contentItem.checkAddButtonEnabled()
							}

							Loading {
								anchors.centerIn: parent
								width: Style.itemSizeL
								height: Style.itemSizeL
								indicatorSize: Style.iconSizeXL
								color: "transparent"
								background.color: "transparent"
								visible: contentItem.scopesLoading
							}

							BaseText {
								anchors.centerIn: parent
								width: parent.width - 2 * Style.marginXL
								horizontalAlignment: Text.AlignHCenter
								wrapMode: Text.WordWrap
								text: qsTr("No permissions available to assign to this token.")
								font.pixelSize: Style.fontSizeM
								color: Style.inactiveTextColor
								visible: !contentItem.scopesLoading && contentItem.scopesEmpty
							}
						}
					}

					Loading {
						anchors.fill: parent
						visible: addDialog.isWaiting
						background.opacity: 0
					}
				}
			}
		}
	}
}
