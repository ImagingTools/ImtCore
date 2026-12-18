// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import com.imtcore.imtqml 1.0
import imtbaseImtCollectionSdl 1.0
import imtbaseDocumentSharesSdl 1.0
import imtauthContractsSdl 1.0
import imtauthgui 1.0
import imtguigql 1.0

/**
 * The documents the organizations share under their contracts, over GraphQL.
 *
 * One sender per request: its answer goes to its own callback, so a late answer never takes the place of a newer one.
 */
DocumentSharesApiClient {
	id: root

	property string permissionPath: ""

	groupsSelectorComp: Component {
		GqlBasedItemSelectElementView {
			collectionId: "Groups"
			label: qsTr("Groups")
			addButtonText: qsTr("Add Group")
		}
	}

	function fetchSharePage(direction, contractId, request, callback) {
		root.__send(ImtbaseDocumentSharesSdlCommandIds.s_getOrganizationDocumentShares, 0, root.__getSharesInputComp,
					{"direction": direction, "contractId": contractId || "", "text": request.text || "",
						"offset": request.offset || 0, "count": request.count >= 0 ? request.count : 1},
					function(data, errorText) {
						callback(data ? {"shares": data.shares || [], "totalCount": data.totalCount || 0} : null, errorText)
					}, qsTr("Could not load the documents"))
	}

	function updateShares(shareIds, accessLevel, validUntil, message, callback) {
		root.__send(ImtbaseDocumentSharesSdlCommandIds.s_updateDocumentShares, 1, root.__updateSharesInputComp,
					{"shareIds": shareIds, "accessLevel": accessLevel, "validUntil": validUntil || "", "message": message || ""},
					root.__changeCallback(callback), qsTr("The documents could not be changed"))
	}

	function setSharesStatus(shareIds, status, callback) {
		root.__send(ImtbaseDocumentSharesSdlCommandIds.s_setDocumentSharesStatus, 1, root.__setStatusInputComp,
					{"shareIds": shareIds, "status": status}, root.__changeCallback(callback), qsTr("The documents could not be changed"))
	}

	function removeShares(shareIds, callback) {
		root.__send(ImtbaseDocumentSharesSdlCommandIds.s_removeOrganizationDocumentShares, 1, root.__removeSharesInputComp,
					{"shareIds": shareIds}, root.__changeCallback(callback), qsTr("The shares could not be revoked"))
	}

	function setShareDistribution(shareIds, distributionMode, groupIds, callback) {
		root.__send(ImtbaseDocumentSharesSdlCommandIds.s_setDocumentShareDistribution, 1, root.__setDistributionInputComp,
					{"shareIds": shareIds, "distributionMode": distributionMode, "groupIds": groupIds || []},
					root.__changeCallback(callback), qsTr("The documents could not be changed"))
	}

	function setContractDistribution(tenantId, contractId, distributionMode, groupIds, callback) {
		root.__send(ImtauthContractsSdlCommandIds.s_setContractDocumentDistribution, 1, root.__contractDistributionInputComp,
					{"tenantId": tenantId, "contractId": contractId, "distributionMode": distributionMode || "", "groupIds": groupIds || []},
					root.__changeCallback(callback), qsTr("The decision could not be stored"))
	}

	function fetchObjectTypeId(collectionId, objectId, callback) {
		root.__send(ImtbaseImtCollectionSdlCommandIds.s_getObjectTypeId, 0, root.__getObjectTypeIdInputComp,
					{"collectionId": collectionId, "objectId": objectId},
					function(data, errorText) {
						let typeId = data && data.typeId ? String(data.typeId) : ""
						callback(typeId, typeId !== "" ? "" : (errorText !== "" ? errorText : qsTr("The document could not be opened")))
					}, qsTr("The document could not be opened"))
	}

	// A change answered with success false and no message failed as well
	function __changeCallback(callback) {
		return function(data, errorText) {
			if (data && data.success === false && errorText === "") {
				callback(qsTr("The change was refused"))
				return
			}

			callback(errorText)
		}
	}

	// A query (0) or a mutation (1); the callback gets the answer, or null with the error text
	function __send(command, requestType, inputComp, values, callback, failureText) {
		let sender = root.__requestComp.createObject(root, {"gqlCommandId": command, "requestType": requestType,
														 "callback": callback, "failureText": failureText})
		if (!sender) {
			callback(null, failureText)
			return
		}

		let input = inputComp.createObject(root)
		input.fromObject(values)
		sender.send(input)
		input.destroy()
	}

	property Component __requestComp: Component {
		GqlSdlRequestSender {
			id: request

			permissionPath: root.permissionPath

			property var callback: null
			property string failureText: ""

			function complete(data, errorText) {
				let done = request.callback
				if (!done) {
					return
				}

				request.callback = null
				request.destroy()
				done(data, errorText)
			}

			function onResult(data) {
				if (!data || data.errorMessage) {
					request.complete(null, data && data.errorMessage ? String(data.errorMessage) : request.failureText)
					return
				}

				request.complete(data, "")
			}

			function onError(message, type) {
				request.complete(null, message || request.failureText)
			}

			onFinished: {
				if (status < 0) {
					request.complete(null, request.failureText)
				}
			}
		}
	}

	property Component __getSharesInputComp: Component { GetOrganizationDocumentSharesInput {} }
	property Component __updateSharesInputComp: Component { UpdateDocumentSharesInput {} }
	property Component __setStatusInputComp: Component { SetDocumentSharesStatusInput {} }
	property Component __removeSharesInputComp: Component { RemoveOrganizationDocumentSharesInput {} }
	property Component __setDistributionInputComp: Component { SetDocumentShareDistributionInput {} }
	property Component __contractDistributionInputComp: Component { SetContractDocumentDistributionInput {} }
	property Component __getObjectTypeIdInputComp: Component { GetObjectTypeIdInput {} }
}
