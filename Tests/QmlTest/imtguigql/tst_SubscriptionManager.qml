import QtQuick 2.12
import QtTest 1.12
import QtWebSockets 1.2
import imtcontrols 1.0
import imtguigql 1.0
import com.imtcore.imtqml 1.0

TestCase {
	id: testCase

	name: "SubscriptionManager"

	// Plays the server side the way the ImtCore server does: connection_ack, and start_ack after a start it accepts.
	WebSocketServer {
		id: server

		property var connection: null
		property var receivedTypes: []
		property var stoppedIds: []
		property var startIds: []
		// The codes the next starts are refused with, one each
		property var refusalCodes: []
		// The access tokens the starts came with
		property var startTokens: []
		// The starts are left unanswered: the test answers them
		property bool holdStarts: false
		// Raised by every test; a connection of an earlier test still delivering its frames is ignored
		property int generation: 0

		listen: true
		port: 0

		onClientConnected: {
			server.connection = webSocket
			let generation = server.generation
			webSocket.onTextMessageReceived.connect(function(message){
				if (generation !== server.generation){
					return
				}

				let request = JSON.parse(message)
				let types = server.receivedTypes
				types.push(request.type)
				server.receivedTypes = types

				if (request.type === "stop"){
					let stopped = server.stoppedIds
					stopped.push(request.id)
					server.stoppedIds = stopped
				}

				if (request.type === "start"){
					server.startIds.push(request.id)
					let tokens = server.startTokens
					tokens.push(request.headers ? request.headers["x-authentication-token"] : undefined)
					server.startTokens = tokens
				}

				if (request.type === "start" && server.holdStarts){
					return
				}

				if (request.type === "connection_init"){
					webSocket.sendTextMessage(JSON.stringify({"type": "connection_ack"}))
				}
				else if (request.type === "start" && server.refusalCodes.length > 0){
					let codes = server.refusalCodes
					let code = codes.shift()
					server.refusalCodes = codes
					server.sendError(request.id, code)
				}
				else if (request.type === "start"){
					webSocket.sendTextMessage(JSON.stringify({"type": "start_ack", "id": request.id}))
				}
			})
		}

		function sendError(subscriptionId, code){
			server.connection.sendTextMessage(JSON.stringify({"type": "error", "id": subscriptionId,
				"payload": [{"message": "Refused", "extensions": {"type": "Warning", "code": code}}]}))
		}

		// The server ends an accepted subscription
		function sendEnd(subscriptionId, code){
			server.connection.sendTextMessage(JSON.stringify({"type": "error", "id": subscriptionId,
				"payload": [{"message": "Ended", "extensions": {"type": "Warning", "code": code, "ended": true}}]}))
		}

		function startCount(){
			let count = 0
			for (let i = 0; i < server.receivedTypes.length; ++i){
				if (server.receivedTypes[i] === "start"){
					count++
				}
			}

			return count
		}
	}

	Component {
		id: managerComp

		SubscriptionManager {
		}
	}

	Component {
		id: clientComp

		SubscriptionClient {
			property int refreshCount: 0
			property int messageCount: 0

			autoSubscribe: false
			gqlCommandId: "OnTestChanged"

			onMessageReceived: {
				messageCount++
			}

			onRefreshRequired: {
				refreshCount++
			}
		}
	}

	// Plays the AuthorizationController: counts the requests for a new access token or session, and refreshes when asked to
	QtObject {
		id: authorization

		property int unauthorizedCount: 0
		property int forbiddenCount: 0
		property var manager: null

		function onForbidden(parameters){
			authorization.forbiddenCount++
		}

		function onUnauthorized(parameters){
			authorization.unauthorizedCount++
			if (authorization.manager){
				authorization.manager.onAccessTokenRefreshed({})
			}
		}
	}

	function init(){
		server.generation++
		server.connection = null
		server.receivedTypes = []
		server.stoppedIds = []
		server.startIds = []
		server.refusalCodes = []
		server.startTokens = []
		server.holdStarts = false
		authorization.unauthorizedCount = 0
		authorization.forbiddenCount = 0
		authorization.manager = null
		Events.subscribeEvent("AccessTokenUnauthorized", authorization.onUnauthorized)
		Events.subscribeEvent("AccessTokenForbidden", authorization.onForbidden)
	}

	function cleanup(){
		Events.unSubscribeEvent("AccessTokenUnauthorized", authorization.onUnauthorized)
		Events.unSubscribeEvent("AccessTokenForbidden", authorization.onForbidden)
		tokenModel.SetGlobalAccessToken("")
	}

	GqlModel {
		id: tokenModel
	}

	// A connected manager with one subscription the server has received.
	function connect(){
		let manager = createTemporaryObject(managerComp, testCase, {"url": server.url})
		let client = createTemporaryObject(clientComp, testCase)
		client.registerSubscription()

		tryCompare(manager, "status", WebSocket.Open, 5000)

		let context = {"manager": manager, "client": client}
		waitStarted(context, 1)

		return context
	}

	// The server got the start number `count` and the client has handled its start_ack:
	// a refresh it causes has happened, so the count of refreshes can be compared right after.
	function waitStarted(context, count){
		tryVerify(function(){ return server.startCount() === count }, 10000, "Start " + count + " reaches the server")
		tryVerify(function(){
			let model = context.manager.subscriptionModel
			for (let i = 0; i < model.length; ++i){
				if (model[i]["subscription"] === context.client){
					return model[i]["status"] === "registered"
				}
			}

			return false
		}, 5000, "Start " + count + " is acknowledged on the client")
	}

	function dropConnection(context){
		server.connection.active = false
		tryCompare(context.manager, "status", WebSocket.Closed, 5000)
	}

	function sendNotification(context){
		server.connection.sendTextMessage(JSON.stringify({"type": "data", "id": server.startIds[server.startIds.length - 1],
			"payload": {"data": {"OnTestChanged": {"id": "item"}}}}))
	}

	function test_messagesReachAVisibleClient(){
		let context = connect()

		sendNotification(context)

		tryCompare(context.client, "messageCount", 1, 5000)
		compare(context.client.refreshCount, 0)
	}

	function test_hiddenClientGetsOneRefreshWhenShown(){
		let context = connect()
		context.client.deliveryEnabled = false

		sendNotification(context)
		sendNotification(context)
		wait(200)
		compare(context.client.messageCount, 0, "Nothing is delivered while hidden")
		compare(context.client.refreshCount, 0)

		context.client.deliveryEnabled = true

		compare(context.client.refreshCount, 1, "One refresh replaces the dropped messages")
		compare(context.client.messageCount, 0)

		context.client.deliveryEnabled = false
		context.client.deliveryEnabled = true
		compare(context.client.refreshCount, 1, "Nothing was missed the second time")
	}

	function test_reconnectWhileHiddenRefreshesWhenShown(){
		let context = connect()
		context.client.deliveryEnabled = false

		dropConnection(context)
		waitStarted(context, 2)
		compare(context.client.refreshCount, 0, "Not while hidden")

		context.client.deliveryEnabled = true
		compare(context.client.refreshCount, 1)
	}

	function test_firstRegistrationIsNotAResume(){
		let context = connect()

		wait(100)
		compare(context.client.refreshCount, 0)
	}

	function test_reconnectResumesTheSubscription(){
		let context = connect()

		dropConnection(context)
		compare(context.client.refreshCount, 0, "Not while the connection is down")

		// the manager reconnects on its own after its retry interval
		tryCompare(context.manager, "status", WebSocket.Open, 10000)
		waitStarted(context, 2)
		compare(context.client.refreshCount, 1)
	}

	function countReceived(type){
		return server.receivedTypes.filter(function(received){ return received === type }).length
	}

	function sendKeepAlive(){
		server.connection.sendTextMessage(JSON.stringify({"type": "ka"}))
	}

	function test_keepAliveMessagesKeepTheConnection(){
		let context = connect()
		context.manager.silenceCheckInterval = 50
		for (let i = 0; i < 12; i++){
			sendKeepAlive()
			wait(100)
		}
		compare(context.manager.isKeptAlive, true)
		compare(countReceived("connection_init"), 1)
		compare(context.manager.status, WebSocket.Open)
	}

	// A server that never sends "ka" is not dead when it is silent
	function test_silenceOfAServerWithoutKeepAliveIsNoLoss(){
		let context = connect()
		context.manager.silenceCheckInterval = 20
		wait(20 * (context.manager.maxSilentChecks + 10))
		compare(countReceived("connection_init"), 1)
		compare(context.manager.status, WebSocket.Open)
	}

	// The socket does not tell that the connection is dead: it is made again, and the client reads what it has missed
	function test_silentConnectionIsMadeAgain(){
		let context = connect()
		sendKeepAlive()
		tryCompare(context.manager, "isKeptAlive", true)
		context.manager.silenceCheckInterval = 50
		tryVerify(function(){ return countReceived("connection_init") === 2 }, 10000)
		waitStarted(context, 2)
		compare(context.manager.isKeptAlive, false)
		compare(context.client.refreshCount, 1)
	}

	function test_everyReconnectResumes(){
		let context = connect()

		dropConnection(context)
		waitStarted(context, 2)
		dropConnection(context)
		waitStarted(context, 3)

		compare(context.client.refreshCount, 2)
	}

	function test_errorThenRegistrationIsAResume(){
		let context = connect()

		server.connection.sendTextMessage(JSON.stringify({"type": "error", "id": server.startIds[0]}))
		tryCompare(context.client, "state", "Error", 5000)

		// a refreshed token starts the failed subscription again
		context.manager.onAccessTokenRefreshed({})

		waitStarted(context, 2)
		compare(context.client.refreshCount, 1)
	}

	function test_tokenRefreshIsNotAResume(){
		let context = connect()

		// stop + start on a live connection: nothing is missed in between
		context.manager.onAccessTokenRefreshed({})

		waitStarted(context, 2)
		compare(context.client.refreshCount, 0)
	}

	function test_unavailableAuthorizationIsAskedAgain(){
		let context = connect()
		context.manager.authorizationRetryInterval = 100
		context.manager.authorizationRetryDelay = 100

		// Unavailable again at the next registration: it goes on asking, it does not give up
		server.refusalCodes = ["AuthorizationUnavailable", "AuthorizationUnavailable"]
		server.sendError(server.startIds[0], "AuthorizationUnavailable")
		tryCompare(context.client, "state", "Error", 5000)

		tryVerify(function(){ return server.startCount() === 4 }, 5000, "Asked again after each unavailable answer")
		wait(500)
		compare(server.startCount(), 4, "Not asked again once the server stays silent after a start")
	}

	// The server behind the server is back: nobody waits for the next retry, and the missed messages are read
	function test_restoredConnectionStartsRefusedSubscriptionsAgain_data(){
		return [
			{"tag": "refused by the server behind", "code": "Forbidden"},
			{"tag": "not confirmed meanwhile", "code": "AuthorizationUnavailable"}
		]
	}

	function test_restoredConnectionStartsRefusedSubscriptionsAgain(data){
		let context = connect()
		server.sendError(server.startIds[0], data.code)
		tryCompare(context.client, "state", "Error", 5000)

		Events.sendEvent("ServerConnectionRestored")
		waitStarted(context, 2)
		compare(context.client.refreshCount, 1)
		compare(server.stoppedIds.length, 1, "Not registered twice")
	}

	function test_changedPermissionsSubscribeAgainAtOnce(){
		let context = connect()

		server.sendError(server.startIds[0], "PermissionsChanged")

		waitStarted(context, 2)
		compare(context.client.refreshCount, 1, "What happened meanwhile is read again")
	}

	function test_refusalIsFinal_data(){
		return [
			{"tag": "forbidden", "code": "Forbidden"},
			{"tag": "unauthorized", "code": "Unauthorized"},
			{"tag": "no code", "code": ""}
		]
	}

	function test_refusalIsFinal(data){
		let context = connect()
		context.manager.authorizationRetryInterval = 100
		context.manager.authorizationRetryDelay = 100

		server.sendError(server.startIds[0], data.code)
		tryCompare(context.client, "state", "Error", 5000)

		wait(700)
		compare(server.startCount(), 1, "A refused subscription waits for a new token or a reconnect")
	}

	// The access token expired: the server refuses a new start of it and ends a subscription whose session ended.
	// A request of the page would ask for a new token on its 401; a subscription has to ask by itself, or it stays dead.
	function test_unauthorizedAsksForANewToken_data(){
		return [
			{"tag": "registration refused", "phase": "registration", "starts": 2},
			{"tag": "established subscription ended", "phase": "established", "starts": 2},
			{"tag": "registration after a reconnect", "phase": "reconnect", "starts": 3}
		]
	}

	function test_unauthorizedAsksForANewToken(data){
		let manager = createTemporaryObject(managerComp, testCase, {"url": server.url})
		let client = createTemporaryObject(clientComp, testCase)
		let context = {"manager": manager, "client": client}
		authorization.manager = manager

		if (data.phase === "registration"){
			server.refusalCodes = ["Unauthorized"]
			client.registerSubscription()
		}
		else{
			client.registerSubscription()
			tryCompare(manager, "status", WebSocket.Open, 5000)
			waitStarted(context, 1)

			if (data.phase === "established"){
				server.sendError(server.startIds[0], "Unauthorized")
			}
			else{
				server.refusalCodes = ["Unauthorized"]
				dropConnection(context)
			}
		}

		tryCompare(authorization, "unauthorizedCount", 1, 10000, "The subscription asks for a new access token")
		waitStarted(context, data.starts)
		compare(authorization.unauthorizedCount, 1, "Asked once")
	}

	// An organization switch replaced the token while a start with the old one was under way (#1361)
	function test_unauthorizedForAReplacedTokenStartsAgainWithTheCurrentOne(){
		tokenModel.SetGlobalAccessToken("old-token")
		let context = connect()
		compare(server.startTokens[0], "old-token")

		tokenModel.SetGlobalAccessToken("new-token")
		server.sendError(server.startIds[0], "Unauthorized")

		waitStarted(context, 2)
		compare(server.startTokens[1], "new-token", "Started again with the current token")
		compare(authorization.unauthorizedCount, 0, "The current token was not refused")
	}

	// The channel is open to everybody: the state of the session does not touch it
	function test_anonymousSubscriptionIsStartedWithoutTheToken(){
		tokenModel.SetGlobalAccessToken("token")
		let manager = createTemporaryObject(managerComp, testCase, {"url": server.url})
		let client = createTemporaryObject(clientComp, testCase, {"isAnonymous": true})
		client.registerSubscription()
		waitStarted({"manager": manager, "client": client}, 1)
		compare(server.startTokens[0], undefined)
	}

	// A bridge retains its local registration when the server behind it refuses the start.
	function test_tokenRefreshReleasesRefusedBridgeRegistration_data(){
		return [
			{"tag": "rejected", "code": "Unauthorized"},
			{"tag": "retrying", "code": "AuthorizationUnavailable"}
		]
	}

	function test_tokenRefreshReleasesRefusedBridgeRegistration(data){
		tokenModel.SetGlobalAccessToken("old-token")
		let context = connect()
		server.sendError(server.startIds[0], data.code)
		tryCompare(context.client, "state", "Error", 5000)

		tokenModel.SetGlobalAccessToken("new-token")
		context.manager.onAccessTokenRefreshed({})
		waitStarted(context, 2)
		compare(server.receivedTypes.slice(-2), ["stop", "start"])
		compare(server.stoppedIds, [server.startIds[0]])
		compare(server.startTokens[1], "new-token")
	}

	// A delayed start cancelled by a stop gets a complete frame but never a start_ack.
	function test_cancelledStartDoesNotHideTheEndOfItsReplacement(){
		let context = connect()
		server.holdStarts = true
		context.manager.onAccessTokenRefreshed({})
		tryVerify(function(){ return server.startCount() === 2 })
		server.connection.sendTextMessage(JSON.stringify({"type": "complete", "id": server.startIds[0]}))

		context.manager.onAccessTokenRefreshed({})
		tryVerify(function(){ return server.startCount() === 3 })
		compare(server.stoppedIds, server.startIds.slice(0, 2))
		verify(server.startIds[1] !== server.startIds[2])
		server.connection.sendTextMessage(JSON.stringify({"type": "complete", "id": server.startIds[1]}))
		server.connection.sendTextMessage(JSON.stringify({"type": "start_ack", "id": server.startIds[2]}))
		waitStarted(context, 3)

		server.sendEnd(server.startIds[2], "SessionForbidden")
		tryCompare(authorization, "forbiddenCount", 1, 5000)
		verify(!context.client.isRegistered)
	}

	// The refusal of a start sent with the old token arrives after the start with the new one was sent
	function test_unauthorizedOfAnEarlierStartIsIgnored(){
		tokenModel.SetGlobalAccessToken("old-token")
		let context = connect()

		server.holdStarts = true
		context.manager.onAccessTokenRefreshed({})
		tokenModel.SetGlobalAccessToken("new-token")
		context.manager.onAccessTokenRefreshed({})
		tryVerify(function(){ return server.startCount() === 3 }, 5000, "Both starts reach the server")

		server.sendError(server.startIds[1], "Unauthorized")
		server.connection.sendTextMessage(JSON.stringify({"type": "start_ack", "id": server.startIds[2]}))

		waitStarted(context, 3)
		compare(authorization.unauthorizedCount, 0, "The later start decides")
		verify(context.client.state !== "Error")
	}

	function test_otherRefusalsDoNotAskForANewToken_data(){
		return [
			{"tag": "forbidden", "code": "Forbidden"},
			{"tag": "authorization unavailable", "code": "AuthorizationUnavailable"},
			{"tag": "permissions changed", "code": "PermissionsChanged"}
		]
	}

	function test_otherRefusalsDoNotAskForANewToken(data){
		let context = connect()

		server.sendError(server.startIds[0], data.code)
		// A changed permission is started again at once, so its error state may already be over
		tryVerify(function(){ return context.client.state === "Error" || server.startCount() > 1 }, 5000, "The refusal reached the client")

		wait(300)
		compare(authorization.unauthorizedCount, 0)
		compare(authorization.forbiddenCount, 0, "The session is open")
	}

	// The organization of the session was closed or the user disabled: the page is told at once, not with its next request
	function test_aRefusedSessionIsTold(){
		tokenModel.SetGlobalAccessToken("closed-token")
		let context = connect()

		server.sendError(server.startIds[0], "SessionForbidden")
		tryCompare(authorization, "forbiddenCount", 1, 5000)
		compare(authorization.unauthorizedCount, 0)
		wait(300)
		compare(server.startCount(), 1, "Not started again with the refused session")

		// Another session took over meanwhile: the late refusal of the former one tells nothing about it
		tokenModel.SetGlobalAccessToken("new-token")
		context.manager.onAccessTokenRefreshed({})
		waitStarted(context, 2)
		tokenModel.SetGlobalAccessToken("newer-token")
		server.sendError(server.startIds[1], "SessionForbidden")
		waitStarted(context, 3)
		compare(server.startTokens[2], "newer-token")
		compare(authorization.forbiddenCount, 1)
	}

	// The end of the former registration arrives after the start with the new session: that session is not the refused one
	function test_theLateEndOfTheFormerSessionIsNotTold(){
		tokenModel.SetGlobalAccessToken("closed-token")
		let context = connect()

		tokenModel.SetGlobalAccessToken("new-token")
		context.manager.onAccessTokenRefreshed({})
		server.sendEnd(server.startIds[0], "SessionForbidden")
		waitStarted(context, 2)

		wait(300)
		compare(authorization.forbiddenCount, 0)
		compare(server.startCount(), 2)
		verify(context.client.isRegistered)
	}

	// The server ends the running subscription of a closed session
	function test_theEndOfTheCurrentSessionIsTold(){
		tokenModel.SetGlobalAccessToken("closed-token")
		let context = connect()

		server.sendEnd(server.startIds[0], "SessionForbidden")
		tryCompare(authorization, "forbiddenCount", 1, 5000)
		verify(!context.client.isRegistered)

		// Nothing is left to stop at the server
		context.manager.clear()
		wait(300)
		compare(server.stoppedIds, [])
	}

	// A sign-out clears the manager; the connection stays open for the next user, the subscriptions of this one must not
	function test_clearStopsTheSubscriptionsAtTheServer(){
		let context = connect()
		let subscriptionId = server.startIds[0]

		context.manager.clear()

		tryCompare(server, "stoppedIds", [subscriptionId], 5000)
		compare(context.manager.subscriptionModel.length, 0)
	}

	// A manual client is not registered again by the manager, it must not report a subscription the manager dropped
	function test_clearEndsTheRegistrationOfTheClient(){
		let context = connect()
		verify(context.client.isRegistered)

		context.manager.clear()

		verify(!context.client.isRegistered)
	}

	function test_clearDoesNotStopARefusedSubscription(){
		let context = connect()
		server.sendError(server.startIds[0], "Forbidden")
		tryCompare(context.client, "state", "Error", 5000)

		context.manager.clear()

		wait(300)
		compare(server.stoppedIds.length, 0, "The server holds nothing of it")
	}

	function test_subscriptionRegisteredWhileDisconnectedIsNotAResume(){
		let manager = createTemporaryObject(managerComp, testCase, {"url": server.url, "active": false})
		let client = createTemporaryObject(clientComp, testCase)
		client.registerSubscription()

		manager.active = true

		waitStarted({"manager": manager, "client": client}, 1)
		compare(client.refreshCount, 0, "It was never live before, so nothing was missed")
	}

	// A dropped connection is opened again at once: the application does not show it as lost
	function test_droppedConnectionIsOpenedAgainAtOnce(){
		let context = connect()
		context.manager.reconnectInterval = 60000

		dropConnection(context)
		let dropped = Date.now()

		tryCompare(context.manager, "status", WebSocket.Open, 1500, "Not after the pause for an unreachable server")
		verify(Date.now() - dropped < 1500, "Opened again in " + (Date.now() - dropped) + " ms")
		waitStarted(context, 2)
	}

	// A server out of reach is not asked again and again: after the first attempt the pause holds
	function test_unreachableServerIsAskedAfterThePause(){
		let context = connect()
		let manager = context.manager

		server.listen = false
		dropConnection(context)

		verify(manager.timer.running, "An attempt is planned")
		compare(manager.timer.interval, manager.firstReconnectInterval, "The first one at once")

		// The first attempt is under way or failed: the next one waits
		tryVerify(function(){ return manager.reconnectAttempts >= 2 }, 10000)
		compare(manager.timer.interval, manager.reconnectInterval, "Then after the pause")

		server.listen = true
	}
}
