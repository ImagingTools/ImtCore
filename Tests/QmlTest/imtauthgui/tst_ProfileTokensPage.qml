import QtQuick 2.12
import QtTest 1.12
import com.imtcore.imtqml 1.0
import imtcontrols 1.0
import imtauthgui 1.0

/// The access tokens of the user: their states, the questions before they stop working and a refused new token
Item {
	id: root
	width: 1000
	height: 900

	Component {
		id: clientComp

		ProfileApiClient {
			id: client

			property var revokedIds: []
			property var deletedIds: []
			property var createdNames: []

			function getTokenList() {
				Qt.callLater(client.answerTokenList)
			}

			function answerTokenList() {
				let tokens = [
					{m_id: "t1", m_name: "Build", m_description: "", m_expiresAt: "", m_lastUsedAt: "", m_revoked: false},
					{m_id: "t2", m_name: "Old", m_description: "", m_expiresAt: "2020-01-01T00:00:00Z", m_lastUsedAt: "", m_revoked: false},
					{m_id: "t3", m_name: "Lost", m_description: "", m_expiresAt: "", m_lastUsedAt: "", m_revoked: true}
				]
				client.tokenListReceived({m_tokens: {count: tokens.length, get: function(index) { return {item: tokens[index]} }}})
			}

			function createToken(name, description, scopes, expiresAt) {
				client.createdNames = client.createdNames.concat([name])
			}

			function deleteToken(tokenId) {
				client.deletedIds = client.deletedIds.concat([tokenId])
			}

			function revokeToken(tokenId) {
				client.revokedIds = client.revokedIds.concat([tokenId])
			}
		}
	}

	Component {
		id: pageComp
		ProfileTokensPage {}
	}

	DialogManagerView {
		id: dialogView
		anchors.fill: parent
	}

	TestCase {
		name: "ProfileTokensPage"
		when: windowShown

		function initTestCase(){
			ModalDialogManager.activeView = dialogView
		}

		function cleanup(){
			while (ModalDialogManager.count > 0){
				ModalDialogManager.closeDialog()
			}
		}

		function createPage(){
			let client = createTemporaryObject(clientComp, root)
			let page = createTemporaryObject(pageComp, root, {"apiClient": client})
			tryVerify(function(){ return findChild(page, "TokenTable").itemCount === 3 })
			return page
		}

		function selectRow(page, index){
			findChild(page, "TokenTable").table.select(index)
		}

		function test_statesOfTheTokens(){
			let page = createPage()
			let rows = findChild(page, "TokenTable").model
			compare(rows.map(function(row){ return row.status }), ["Active", "Expired", "Revoked"])
			compare(rows[0].expires, "Never")
			compare(rows[0].lastUsed, "Never")
		}

		function test_revokeAsksFirst(){
			let page = createPage()
			let revokeButton = findChild(page, "RevokeButton")
			verify(!revokeButton.enabled)

			selectRow(page, 2)
			tryCompare(findChild(page, "DeleteButton"), "enabled", true)
			verify(!revokeButton.enabled)

			selectRow(page, 0)
			tryCompare(revokeButton, "enabled", true)
			revokeButton.clicked()
			tryCompare(ModalDialogManager, "count", 1)
			compare(page.apiClient.revokedIds, [])
			let dialog = ModalDialogManager.topItem
			tryVerify(function(){ return dialog.buttonIsEnabled(Enums.cancel) })
			dialog.finished(Enums.yes)
			compare(page.apiClient.revokedIds, ["t1"])
		}

		function test_refusedTokenKeepsTheTypedData(){
			let page = createPage()
			findChild(page, "NewTokenButton").clicked()
			tryVerify(function(){ return page.__newTokenDialog !== null && page.__newTokenDialog.contentItem !== null })
			let dialog = page.__newTokenDialog
			dialog.tokenName = "Nightly"
			dialog.finished(Enums.apply)
			compare(page.apiClient.createdNames, ["Nightly"])
			verify(dialog.isWaiting)

			page.apiClient.tokenOperationFailed("Refused")
			verify(!dialog.isWaiting)
			compare(findChild(dialogView, "TokenHint").text, "Refused")
			compare(ModalDialogManager.count, 1)

			page.apiClient.tokenCreated("secret")
			tryVerify(function(){ return findChild(dialogView, "TokenValueField") !== null })
			compare(ModalDialogManager.count, 1)
		}
	}
}
