// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import imtbaseImtCollectionSdl 1.0
import imtauthServerTokensSdl 1.0
import imtauthgui 1.0
import imtguigql 1.0

/**
 * The servers of products over GraphQL. The list follows the registrations as they come.
 */
ServerInstanceApiClient {
	id: root

	function requestInstances(){
		root.__listInput.m_clientProductId = root.clientProductId
		root.__listRequest.send(root.__listInput)
	}

	function requestProductServer(){
		root.__receiverRequest.send()
	}

	function authorizeInstance(instanceId, scopes){
		root.__authorizeInput.m_id = instanceId
		root.__authorizeInput.m_scopes = scopes
		root.__authorizeRequest.send(root.__authorizeInput)
	}

	function updateInstanceScopes(instanceId, scopes){
		root.__scopesInput.m_id = instanceId
		root.__scopesInput.m_scopes = scopes
		root.__scopesRequest.send(root.__scopesInput)
	}

	function rejectInstance(instanceId){
		root.__rejectInput.m_id = instanceId
		root.__rejectRequest.send(root.__rejectInput)
	}

	function removeInstance(instanceId){
		root.__removeInput.m_id = instanceId
		root.__removeRequest.send(root.__removeInput)
	}

	property ServerInstanceListInput __listInput: ServerInstanceListInput {}
	property ServerInstanceScopesInput __authorizeInput: ServerInstanceScopesInput {}
	property ServerInstanceScopesInput __scopesInput: ServerInstanceScopesInput {}
	property InputId __rejectInput: InputId {}
	property InputId __removeInput: InputId {}

	property SubscriptionClient __changesSubscription: SubscriptionClient {
		gqlCommandId: "OnServerInstancesChanged"

		function getHeaders() { return {} }

		onMessageReceived: {
			root.requestInstances()
		}

		onRefreshRequired: {
			root.requestInstances()
		}
	}

	property GqlSdlRequestSender __listRequest: GqlSdlRequestSender {
		gqlCommandId: ImtauthServerTokensSdlCommandIds.s_getServerInstanceList
		// Reloaded at every poll of a server: the former lists are released
		releasePreviousResponse: true
		sdlObjectComp: Component {
			ServerInstanceList {
				onFinished: {
					root.instances = m_instances
				}
			}
		}

		function onError(message, type){
			root.operationFailed(message)
		}
	}

	property GqlSdlRequestSender __receiverRequest: GqlSdlRequestSender {
		gqlCommandId: ImtauthServerTokensSdlCommandIds.s_getServerTokenReceiver
		sdlObjectComp: Component {
			ServerTokenReceiver {
				onFinished: {
					root.productServer = {
						"groups": PermissionGroups.toFlatArray(m_groups)
					}
				}
			}
		}

		function onError(message, type){
			root.operationFailed(message)
		}
	}

	property GqlSdlRequestSender __authorizeRequest: GqlSdlRequestSender {
		gqlCommandId: ImtauthServerTokensSdlCommandIds.s_authorizeServerInstance
		requestType: 1
		sdlObjectComp: Component {
			ServerInstanceScopesPayload {
				onFinished: {
					root.requestInstances()
				}
			}
		}

		function onError(message, type){
			root.operationFailed(message)
		}
	}

	property GqlSdlRequestSender __scopesRequest: GqlSdlRequestSender {
		gqlCommandId: ImtauthServerTokensSdlCommandIds.s_updateServerInstanceScopes
		requestType: 1
		sdlObjectComp: Component {
			ServerInstanceScopesPayload {
				onFinished: {
					root.requestInstances()
				}
			}
		}

		function onError(message, type){
			root.operationFailed(message)
		}
	}

	property GqlSdlRequestSender __rejectRequest: GqlSdlRequestSender {
		gqlCommandId: ImtauthServerTokensSdlCommandIds.s_rejectServerInstance
		requestType: 1
		sdlObjectComp: Component {
			ServerInstanceChangePayload {
				onFinished: {
					root.requestInstances()
				}
			}
		}

		function onError(message, type){
			root.operationFailed(message)
		}
	}

	property GqlSdlRequestSender __removeRequest: GqlSdlRequestSender {
		gqlCommandId: ImtauthServerTokensSdlCommandIds.s_removeServerInstance
		requestType: 1
		sdlObjectComp: Component {
			ServerInstanceChangePayload {
				onFinished: {
					root.requestInstances()
				}
			}
		}

		function onError(message, type){
			root.operationFailed(message)
		}
	}
}
