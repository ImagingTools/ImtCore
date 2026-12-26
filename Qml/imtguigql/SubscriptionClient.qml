import QtQuick 2.0
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtcontrols 1.0


GqlModel {
	id: container;
	property string subscriptionId: UuidGenerator.generateUUID();
	property string gqlCommandId;
	property string state;

	// When true (default), the subscription is registered automatically as
	// soon as the client is ready.  Set to false for subscriptions that
	// should only be registered after an external trigger (e.g. login).
	property bool autoSubscribe: true

	// The channel is open to everybody and is registered without the access token: a session that ends or cannot be checked
	// does not end it, e.g. for the state of the server that checks the sessions
	property bool isAnonymous: false

	property bool ok: subscriptionId !== "" && gqlCommandId !== "";

	property BaseClass sdlInputObject: null
	property Component sdlInputObjectComp: null;

	// The server delivers the messages only after it acknowledged the start; SubscriptionManager keeps these.
	// A message sent before the acknowledgement is lost, so each acknowledgement is counted.
	property bool isRegistered: false
	property int registrationCount: 0

	signal messageReceived(var data);

	// Messages were missed (connection lost, or delivery disabled): re-read the state instead.
	signal refreshRequired();

	// Messages are delivered only while true, e.g. bound to the visibility of the GUI they update.
	// Messages arriving meanwhile are dropped; refreshRequired() follows once delivery is enabled again.
	property bool deliveryEnabled: true
	// A message was dropped because the delivery is disabled; data is null when messages were missed without knowing them
	signal messageSkipped(var data)
	property bool __missedMessages: false

	onDeliveryEnabledChanged: {
		if (deliveryEnabled && __missedMessages){
			__missedMessages = false
			refreshRequired()
		}
	}

	// The data may be stale: a refresh now, or once delivery is enabled.
	function markStale(){
		if (deliveryEnabled){
			refreshRequired()
		}
		else{
			__missedMessages = true
			messageSkipped(null)
		}
	}

	onOkChanged: {
		if (ok && autoSubscribe){
			registerSubscription();
		}
	}

	Component.onCompleted: {
		// If SubscriptionManager is created after this client, the initial
		// RegisterSubscription event is lost.  Listen for the manager's
		// ready signal and re-register.
		Events.subscribeEvent("SubscriptionManagerReady", container.__onManagerReady);
	}

	Component.onDestruction: {
		Events.unSubscribeEvent("SubscriptionManagerReady", container.__onManagerReady);
		unRegisterSubscription();
	}

	function __onManagerReady(){
		if (ok && autoSubscribe){
			registerSubscription();
		}
	}

	// Delivery is driven synchronously by SubscriptionManager (which calls deliverReady()
	// right after copying each payload) rather than from this deferred onStateChanged. The
	// state signal is delivered asynchronously, so when several subscription messages arrive
	// back-to-back the next message overwrote this model before the previous message's
	// deferred handler ran - only the last message of a burst was ever surfaced (observed
	// live: after an agent reconnect only one of two open services' status updates reached
	// the GUI). Synchronous delivery per message fixes that; onStateChanged no longer emits.

	// Fire messageReceived for the data currently held by this subscription.
	function deliverReady(){
		if (!container.deliveryEnabled){
			container.__missedMessages = true
			container.messageSkipped(container.__messageData())
			return
		}

		let data = container.__messageData()
		if (data){
			container.messageReceived(data);
		}
	}

	function __messageData(){
		if (!container.containsKey("data")){
			return null
		}

		let dataModelLocal = container.getData("data")

		return dataModelLocal.containsKey(gqlCommandId) ? dataModelLocal.getData(gqlCommandId) : dataModelLocal
	}

	function getGqlQuery(){
		var query = Gql.GqlRequest("subscription", gqlCommandId);
		var inputParams = Gql.GqlObject("input");
		if (sdlInputObject != null){
			inputParams.fromObject(sdlInputObject)
			query.AddParam(inputParams);
		}
		else if (sdlInputObjectComp != null){
			let inputObject = sdlInputObjectComp.createObject(container);
			inputParams.fromObject(inputObject)
			query.AddParam(inputParams);

			inputObject.destroy()
		}
		else {
			createQueryParams(query, inputParams)
		}
		var queryFields = Gql.GqlObject("notification");
		queryFields.InsertField("id");
		query.AddField(queryFields);

		return query;
	}

	function createQueryParams(query, inputParams){
		query.AddParam(inputParams);
	}

	function registerSubscription(){
		let query = getGqlQuery();

		Events.sendEvent("RegisterSubscription", {"Query": query, "Client": container, "Headers": container.getHeaders()});
	}

	function unRegisterSubscription(){
		Events.sendEvent("UnregisterSubscription", container);
	}

	function getHeaders(){
		return {};
	}
}
