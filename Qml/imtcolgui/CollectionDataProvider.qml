import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtcontrols 1.0
import imtguigql 1.0

QtObject {
	id: container;

	property string permissionPath: ""
	property TreeItemModel collectionModel: TreeItemModel {};
	property TreeItemModel notificationModel: TreeItemModel {};

	property string commandId;
	property string subscriptionCommandId;

	// Changes are followed once the collection was read: a provider nobody read, e.g. a cache touched on sign-out,
	// does not subscribe, also not for a user without the right to read the collection
	property bool __subscriptionWanted: false

	// Property indicating whether the model is already requested from server
	property bool completed: false;

	// Fields to get from server
	property var fields: [];
	// Fields to which text filter will be applied
	property var textFilteringInfoIds: []
	property var distinctSelectionFields: []

	property string orderType: "ASC";
	property string sortByField;

	property alias state: container.itemsInfoModel.state;

	property int offset: 0;
	property int count: -1;

	property CollectionFilter filter: CollectionFilter {}

	signal modelUpdated(var data);
	signal failed(string message);

	Component.onCompleted: {
		if(sortByField && orderType){
			filter.setSortingInfo(sortByField, orderType)
		}
	}

	Component.onDestruction: {
		if (collectionModel){
			collectionModel.destroy();
		}

		if (filter){
			filter.destroy();
		}
	}

	onTextFilteringInfoIdsChanged: {
		if(textFilteringInfoIds && typeof textFilteringInfoIds === 'object'){
			if(!filter.hasTextFilter() && textFilteringInfoIds.length === 0){
				return
			}

			filter.setFilteringInfoIds(textFilteringInfoIds)
		}
	}

	onDistinctSelectionFieldsChanged: {
		filter.m_distinctFields = distinctSelectionFields
	}

	onOrderTypeChanged: {
		if(sortByField && orderType){
			filter.setSortingInfo(sortByField, orderType)
		}
	}

	onSortByFieldChanged: {
		if(sortByField && orderType){
			filter.setSortingInfo(sortByField, orderType)
		}
	}

	function updateModel(offset){
		if(offset !== undefined && offset !== null && offset >= 0){
			container.offset = offset;
		}

		container.itemsInfoModel.send();
	}

	function clearModel(){
		collectionModel.clear();
	}

	// Forgets the collection and stops following it, e.g. on sign-out: the next user reads it again
	function reset(){
		container.clearModel()
		if (container.__subscriptionWanted){
			container.__subscriptionWanted = false
			container.subscriptionClient.unRegisterSubscription()
		}
	}

	function setCustomInputParams(inputParams){
		// override for derived implementations
	}

	function getData(objectId, value){
		for (let i = 0; i < container.collectionModel.getItemsCount(); i++){
			let objectCollectionId = container.collectionModel.getData("id", i);
			if (objectCollectionId === objectId){
				if (container.collectionModel.containsKey(value, i)){
					return container.collectionModel.getData(value, i);
				}

				break;
			}
		}

		return null;
	}

	function getHeaders(){
		return {};
	}

	property GqlRequestSender itemsInfoModel: GqlRequestSender {
		permissionPath: container.permissionPath
		dropOutdatedResponses: true
		requestType: 0; // Query
		gqlCommandId: container.commandId;

		function createQueryParams(query){
			var viewParams = Gql.GqlObject("viewParams");
			viewParams.InsertField("offset", container.offset);
			viewParams.InsertField("count", container.count);
			viewParams.InsertField("filterModel", container.filter);

			var inputParams = Gql.GqlObject("input");
			inputParams.InsertFieldObject(viewParams);
			container.setCustomInputParams(inputParams)

			query.AddParam(inputParams);

			var queryFields = Gql.GqlObject("items");
			for (let key of container.fields){
				queryFields.InsertField(key);
			}
			query.AddField(queryFields);
		}

		function getHeaders(){
			return container.getHeaders();
		}

		function onResult(data){
			if (!container.__subscriptionWanted){
				container.__subscriptionWanted = true
				if (container.subscriptionClient.ok){
					container.subscriptionClient.registerSubscription()
				}
			}

			container.collectionModel = data.getData("items");
			if(data.containsKey("notification")){
				container.notificationModel = data.getData("notification");
			}

			container.modelUpdated(data);
		}

		function onError(message, type){
			console.warn(message);
			container.failed(message)
		}
	}

	property SubscriptionClient subscriptionClient: SubscriptionClient {
		gqlCommandId: container.subscriptionCommandId;
		autoSubscribe: container.__subscriptionWanted

		onMessageReceived: {
			container.clearModel();
			container.itemsInfoModel.send();
		}

		onRefreshRequired: {
			container.clearModel();
			container.itemsInfoModel.send();
		}

		function getHeaders(){
			return container.getHeaders()
		}
	}
}
