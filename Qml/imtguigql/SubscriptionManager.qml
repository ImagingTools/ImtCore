import QtQuick 2.0
import Acf 1.0
import com.imtcore.imtqml 1.0
import QtWebSockets 1.2
import imtcontrols 1.0

WebSocket {
	id: container;

	active: true

	property TreeItemModel socketModel: TreeItemModel {}

	property var subscriptionModel: []

	property GqlModel __tokenHelper: GqlModel {}
	// Auth HTTP header name (QML-side constant; keep equal to server header id).
	readonly property string authenticationTokenHeaderId: "x-authentication-token"

	Component.onCompleted: {
		Events.subscribeEvent("RegisterSubscription", container.registerSubscriptionEvent);
		Events.subscribeEvent("UnregisterSubscription", container.unRegisterSubscription);
		Events.subscribeEvent("AccessTokenRefreshed", container.onAccessTokenRefreshed);
		Events.subscribeEvent("ServerConnectionRestored", container.onServerConnectionRestored);

		// Notify any SubscriptionClient instances that were created before this
		// manager.  Their initial RegisterSubscription events were lost because
		// this handler had not yet subscribed.  The clients listen for this
		// event and re-register themselves.
		Events.sendEvent("SubscriptionManagerReady", {});
	}

	Component.onDestruction: {
		Events.unSubscribeEvent("RegisterSubscription", container.registerSubscriptionEvent);
		Events.unSubscribeEvent("UnregisterSubscription", container.unRegisterSubscription);
		Events.unSubscribeEvent("AccessTokenRefreshed", container.onAccessTokenRefreshed);
		Events.unSubscribeEvent("ServerConnectionRestored", container.onServerConnectionRestored);
	}
	
	onUrlChanged: {
		console.log("WebSocket onUrlChanged", url)
	}

	// A connection can die without a word, for example behind a router: the socket stays open and nothing arrives any more.
	// The server sends "ka" every 5 seconds. On a slow connection it waits behind a big answer, so the limit is far above that.
	// Checks are counted and not the time: after a pause of the computer the messages have to arrive first
	property int silenceCheckInterval: 5000
	property int maxSilentChecks: 6
	property int silentChecks: 0
	// Set by the first "ka" of a connection: the silence of a server that sends none means nothing
	property bool isKeptAlive: false

	property Timer silenceTimer: Timer{
		interval: container.silenceCheckInterval
		repeat: true
		running: container.isKeptAlive && container.status === WebSocket.Open
		onTriggered: {
			container.silentChecks++
			if (container.silentChecks > container.maxSilentChecks){
				console.warn("SubscriptionManager: the server is silent, the connection is made again")
				// Opened again when it is closed: the closing may take seconds without an answer of the server
				container.active = false
			}
		}
	}

	onStatusChanged: {
		container.silentChecks = 0
		if (status != WebSocket.Open){
			container.isKeptAlive = false
		}

		if (status == WebSocket.Error){
			container.scheduleReconnect()
			console.error("SubscriptionManager ERROR", errorString)
		}
		else if (status == WebSocket.Open){
			timer.stop()
			container.reconnectAttempts = 0

			sendTextMessage("{ \"type\": \"connection_init\" }")

			registerSubscriptionToServer();
		}
		else if (status == WebSocket.Closing || status == WebSocket.Closed){
			if (status == WebSocket.Closed){
				container.scheduleReconnect()
			}

			// Nothing arrives from the closing on. Without a Closed in between a new connection would not start them again
			for (let index = 0; index < subscriptionModel.length; index++){
				container.markInterrupted(index)
				container.__setSubscriptionStatus(index, "unregistered")
				subscriptionModel[index]["subscriptionId"] = ""
			}
		}
	}

	function reconnect(){
		active = false;
		active = true;
	}

	// The server answers a start with silence, so a sent one is live; its notifications are lost until it is sent again.
	function markInterrupted(index){
		let status = subscriptionModel[index]["status"]
		if (status === "waiting" || status === "registered"){
			subscriptionModel[index]["interrupted"] = true
		}
	}

	// A lost connection is opened again at once, then after this pause while the server stays out of reach
	property int firstReconnectInterval: 100
	property int reconnectInterval: 4000
	// The attempts since the connection was open last
	property int reconnectAttempts: 0

	function scheduleReconnect(){
		if (timer.running){
			return
		}

		timer.interval = container.reconnectAttempts === 0 ? container.firstReconnectInterval : container.reconnectInterval
		container.reconnectAttempts++
		timer.start()
	}

	property Timer timer: Timer{
		interval: 4000;
		onTriggered: {
			// Opened again meanwhile, e.g. by a new address: the attempt under way is not broken off
			if (container.status === WebSocket.Open || container.status === WebSocket.Connecting){
				return
			}

			container.reconnect()
		}
	}

	// A subscription the server could not authorize for now is sent again after this pause, doubled up to the maximum
	property int authorizationRetryInterval: 5000
	property int authorizationRetryMaxInterval: 60000
	property int authorizationRetryDelay: authorizationRetryInterval

	property Timer authorizationRetryTimer: Timer{
		interval: container.authorizationRetryDelay
		onTriggered: {
			for (let index = 0; index < container.subscriptionModel.length; index++){
				if (container.subscriptionModel[index]["status"] === "retrying"){
					container.__setSubscriptionStatus(index, "unregistered")
				}
			}

			container.authorizationRetryDelay = Math.min(container.authorizationRetryDelay * 2, container.authorizationRetryMaxInterval)
			container.registerSubscriptionToServer()
		}
	}

	onTextMessageReceived:{
		container.silentChecks = 0
		socketModel.createFromJson(message)

		if (socketModel.getData("type") === "ka"){
			container.isKeptAlive = true
		}
		else if (socketModel.getData("type") === "connection_ack"){
			registerSubscriptionToServer()
		}
		else if (socketModel.getData("type") === "start_ack"){
			for (let index = 0; index < subscriptionModel.length; index++){
				if (subscriptionModel[index]["subscriptionId"] === socketModel.getData("id")){
					let subscription = subscriptionModel[index]["subscription"]
					container.__setSubscriptionStatus(index, "registered")
					subscription.state = "Registered"
					container.authorizationRetryDelay = container.authorizationRetryInterval
					if (container.subscriptionModel[index]["interrupted"]){
						container.subscriptionModel[index]["interrupted"] = false
						if (subscription && subscription.markStale !== undefined){
							subscription.markStale()
						}
					}
				}
			}
		}
		else if (socketModel.getData("type") === "error"){
			container.handleSubscriptionError(socketModel.getData("id"), message)
		}
		else if (socketModel.getData("type") === "data"){
			for (let index = 0; index < subscriptionModel.length; index++){
				if (subscriptionModel[index]["subscriptionId"] == socketModel.getData("id")){
					let subscription = subscriptionModel[index]["subscription"]
					if (!subscription || subscription === undefined){
						continue;
					}

					subscription.state = "Processing"
					let dataModelLocal = socketModel.getData("payload");

					if (subscription && dataModelLocal){
						subscription.copy(dataModelLocal)
						subscription.state = "Ready"
						// Deliver synchronously, before the next incoming message overwrites
						// this subscription's model. Relying on the (async) onStateChanged
						// signal coalesced back-to-back messages so only the last one of a
						// burst surfaced - see SubscriptionClient.deliverReady().
						if (subscription.deliverReady !== undefined){
							subscription.deliverReady()
						}
					}

					return;
				}
			}
		}
	}

	// The details of an error frame of the server: "code", the machine code of the refusal (not sent by an older server),
	// and "ended" for the end of an accepted subscription, which answers no start
	function getErrorExtensions(rawMessage){
		let frame = JSON.parse(rawMessage)
		let errors = frame["payload"]
		if (!errors || errors.length === 0 || !errors[0]["extensions"]){
			return {}
		}

		return errors[0]["extensions"]
	}

	function handleSubscriptionError(subscriptionId, rawMessage) {
		console.warn("SubscriptionManager: error for id", subscriptionId, rawMessage)

		// The code decides: an authorization unavailable for now is asked again later, changed permissions at once.
		// Not "unregistered" for a refusal: that one is re-sent with every new registration; a refused
		// subscription is re-submitted only by AccessTokenRefreshed or a reconnect. Unauthorized asks for a new token,
		// SessionForbidden for a session that is still open.
		let extensions = container.getErrorExtensions(rawMessage)
		let code = extensions["code"] ? extensions["code"] : ""
		let isSessionRefused = code === "Unauthorized" || code === "SessionForbidden"
		let isRegistrationNeeded = false
		let isTokenRefused = false
		for (let index = 0; index < subscriptionModel.length; index++){
			if (subscriptionModel[index]["subscriptionId"] == subscriptionId){
				if (extensions["ended"] === true){
					// The server has already removed this registration.
					subscriptionModel[index]["subscriptionId"] = ""
				}

				container.markInterrupted(index)
				let subscription = subscriptionModel[index]["subscription"]
				if (isSessionRefused && subscriptionModel[index]["startToken"] !== container.__tokenHelper.GetGlobalAccessToken()){
					// Refused for a token replaced meanwhile: started again with the current one
					container.__setSubscriptionStatus(index, "unregistered")
					isRegistrationNeeded = true
				}
				else if (isSessionRefused){
					container.__setSubscriptionStatus(index, "rejected")
					isTokenRefused = true
				}
				else if (code === "AuthorizationUnavailable"){
					container.__setSubscriptionStatus(index, "retrying")
					container.authorizationRetryTimer.start()
				}
				else if (code === "PermissionsChanged"){
					container.__setSubscriptionStatus(index, "unregistered")
					isRegistrationNeeded = true
				}
				else{
					container.__setSubscriptionStatus(index, "rejected")
				}

				if (subscription){
					subscription.state = "Error"
				}
			}
		}

		if (isRegistrationNeeded){
			container.registerSubscriptionToServer()
		}

		// The token expired, its session ended or is refused: only another token helps, and no request may come to ask for it
		if (isTokenRefused){
			Events.sendEvent(code === "Unauthorized" ? "AccessTokenUnauthorized" : "AccessTokenForbidden", {})
		}
	}

	// The session an access token was issued for, empty when it is no JWT
	function __getTokenSession(token){
		let parts = String(token).split(".")
		if (parts.length < 2){
			return ""
		}

		let payload = parts[1].replace(/-/g, "+").replace(/_/g, "/")
		while (payload.length % 4 !== 0){
			payload += "="
		}

		try {
			let claims = JSON.parse(Qt.atob(payload))
			return claims.sessionId ? claims.sessionId : ""
		}
		catch (e){
			return ""
		}
	}

	// Every change of the status goes through here: the subscription tells its editors whether its messages arrive
	function __setSubscriptionStatus(index, status){
		container.subscriptionModel[index]["status"] = status
		let subscription = container.subscriptionModel[index]["subscription"]
		if (!subscription || subscription.isRegistered === undefined){
			return
		}

		if (status === "registered"){
			subscription.registrationCount = subscription.registrationCount + 1
		}
		subscription.isRegistered = status === "registered"
	}

	function onAccessTokenRefreshed(parameters) {
		for (let index = 0; index < container.subscriptionModel.length; index++){
			container.__setSubscriptionStatus(index, "unregistered")
		}

		registerSubscriptionToServer()
	}

	// What was refused or could not be confirmed while the server behind this one was missing is started again at once:
	// the acknowledgement tells the clients to read what they have missed
	function onServerConnectionRestored(){
		container.authorizationRetryTimer.stop()
		container.authorizationRetryDelay = container.authorizationRetryInterval

		for (let index = 0; index < container.subscriptionModel.length; index++){
			let status = container.subscriptionModel[index]["status"]
			if (status === "rejected" || status === "retrying"){
				container.__setSubscriptionStatus(index, "unregistered")
			}
		}

		container.registerSubscriptionToServer()
	}

	// On logout only active or unconfirmed subscriptions need a stop on a direct connection.
	function __stopSubscription(index){
		let status = container.subscriptionModel[index]["status"]
		if (status === "registered" || status === "waiting"){
			container.unregisterSubscriptionOnServer(index)
		}
	}

	function unregisterSubscriptionOnServer(index){
		if (container.status != WebSocket.Open || container.subscriptionModel[index]["subscriptionId"] === ""){
			return;
		}

		let request = {}
		request["id"] = container.subscriptionModel[index]["subscriptionId"]
		request["headers"] = container.subscriptionModel[index]["headers"]
		request["type"] = "stop"
		let payload = {}
		request["payload"] = payload

		container.sendTextMessage(JSON.stringify(request))
	}

	function registerSubscriptionEvent(parameters){
		let query = parameters["Query"];
		let client = parameters["Client"];
		let headers = parameters["Headers"];

		registerSubscription(query, client, headers);
	}

	function clear(){
		// The connection outlives the user: its subscriptions end at the server now, not at its next check
		for (let index = 0; index < container.subscriptionModel.length; index++){
			container.__stopSubscription(index)
			container.__setSubscriptionStatus(index, "unregistered")
		}

		container.subscriptionModel = []
		// Auto-subscribe clients (e.g. PumaWsConnection) were wiped with the model;
		// ask them to re-register so connection status keeps working after logout.
		Events.sendEvent("SubscriptionManagerReady", {});
	}

	function registerSubscriptionToServer(){
		if (container.status != WebSocket.Open){
			return;
		}

		// A bridge can keep even a refused registration. Release all previous ids before restarting any of them.
		for (let index = 0; index < subscriptionModel.length; index++){
			if (subscriptionModel[index]["status"] === "unregistered"){
				container.unregisterSubscriptionOnServer(index)
			}
		}

		for (let index = 0; index < subscriptionModel.length; index++){
			if (subscriptionModel[index]["status"] === "unregistered"){
				// Each start has its own id on the wire. A cancelled start can end without ever getting a start_ack.
				subscriptionModel[index]["subscriptionId"] = UuidGenerator.generateUUID()
				let request = {}
				request["id"] = subscriptionModel[index]["subscriptionId"]

				let headers = subscriptionModel[index]["headers"]
				if (!headers){
					headers = {}
				}

				// Keep auth header in sync with the current global token.
				// - If a token is present: always overwrite (stale JWT caused refresh loops).
				// - If empty: remove header so pre-login / public subs (e.g. PumaWsConnection)
				//   can still register with an anonymous server context.
				// Do NOT block registration when token is empty.
				let subscription = subscriptionModel[index]["subscription"]
				let accessToken = subscription && subscription.isAnonymous === true ? "" : container.__tokenHelper.GetGlobalAccessToken()
				if (accessToken && accessToken !== ""){
					headers[container.authenticationTokenHeaderId] = accessToken
				}
				else if (headers[container.authenticationTokenHeaderId] !== undefined){
					delete headers[container.authenticationTokenHeaderId]
				}

				let productId = container.__tokenHelper.GetProductId()
				if (productId){
					headers["productId"] = productId
				}

				subscriptionModel[index]["headers"] = headers

				request["headers"] = headers
				request["type"] = "start"
				let payload = {}
				let query = subscriptionModel[index]["query"]
				payload["data"] = query.GetQuery()
				request["payload"] = payload

				container.__setSubscriptionStatus(index, "waiting")
				subscriptionModel[index]["startToken"] = accessToken

				// The session tells which token a refused start came with
				console.log("SubscriptionManager: start", request["id"], "session", container.__getTokenSession(accessToken))

				container.sendTextMessage(JSON.stringify(request))
			}
		}
	}

	function registerSubscription(query, subscriptionClient, headers){
		let commandId = query.GetCommandId()
		if (commandId === ""){
			console.error("Unable to register subscription with empty command-ID")
			return;
		}

		if (!subscriptionClient || subscriptionClient.subscriptionId === ""){
			console.error("Unable to register subscription with empty subscription-ID. Command-ID:", commandId)
			return;
		}

		for (let index = 0; index < subscriptionModel.length; index++){
			if (subscriptionModel[index]["subscription"] === subscriptionClient){
				return;
			}
		}

		subscriptionModel.push(
					{
						"commandId": commandId,
						"subscriptionId": "",
						"query": query,
						"status": "unregistered",
						"subscription": subscriptionClient,
						"headers": headers
					}
					)

		registerSubscriptionToServer()
	}

	function unRegisterSubscription(subscriptionClient){
		let index
		for (index = 0; index < subscriptionModel.length; index++){
			if (subscriptionModel[index]["subscription"] === subscriptionClient){
				container.__setSubscriptionStatus(index, "waiting")
				container.unregisterSubscriptionOnServer(index)
				subscriptionModel.splice(index, 1)

				return;
			}
		}
	}
}
