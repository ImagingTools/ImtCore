// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtservergql/CPublisherSubscriberBridgeComp.h>


// Qt includes
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

// ACF includes
#include <istd/CChangeNotifier.h>

// ImtCore includes
#include <imtbase/IObjectCollection.h>
#include <imtgql/CGqlRequest.h>
#include <imtgql/IGqlContext.h>
#include <imtservergql/imtservergql.h>


namespace imtservergql
{


// public methods

// reimplemented (imtgql::IGqlSubscriberController via CGqlPublisherCompBase)

bool CPublisherSubscriberBridgeComp::IsStartConfirmedLater(const imtgql::CGqlRequest& /*gqlRequest*/) const
{
	return true;
}


bool CPublisherSubscriberBridgeComp::RegisterSubscription(
			const QByteArray& subscriptionId,
			const imtgql::CGqlRequest& gqlRequest,
			const imthttp::IRequest& networkRequest,
			QString& errorMessage)
{
	if (!m_subscriptionManagerCompPtr.IsValid()){
		errorMessage = QStringLiteral("Subscription manager is not configured");
		return false;
	}

	const ClientSubscription clientSubscription(GetConnectionId(networkRequest), subscriptionId);
	const imthttp::IRequest* networkRequestPtr = &networkRequest;

	// Register the client subscription locally (stores gqlRequest with context and networkRequest)
	if (!BaseClass::RegisterSubscription(subscriptionId, gqlRequest, networkRequest, errorMessage)){
		return false;
	}

	// Build the upstream subscription request using the client's gqlRequest
	// which already contains the user's IGqlContext (token, userId, tenantId)
	imtgql::CGqlRequest upstreamRequest(imtgql::IGqlRequest::RT_SUBSCRIPTION, gqlRequest.GetCommandId());
	upstreamRequest.SetParams(gqlRequest.GetParams());

	imtgql::CGqlFieldObject subscriptionField;
	subscriptionField.InsertField("id");
	upstreamRequest.AddField("data", subscriptionField);

	// Copy the GQL context from the client's request to the upstream request
	const imtgql::IGqlContext* contextPtr = gqlRequest.GetRequestContext();
	if (contextPtr != nullptr){
		istd::IChangeableUniquePtr clonedPtr = contextPtr->CloneMe();
		if (clonedPtr.IsValid()){
			imtgql::IGqlContextUniquePtr castedPtr;
			castedPtr.MoveCastedPtr(std::move(clonedPtr));
			upstreamRequest.SetGqlContext(imtgql::IGqlContextSharedPtr::CreateFromUnique(std::move(castedPtr)));
		}
	}

	// Register with the upstream subscription manager (forwards to remote server with user context)
	QByteArray upstreamSubscriptionId = m_subscriptionManagerCompPtr->RegisterSubscription(upstreamRequest, *this);
	if (upstreamSubscriptionId.isEmpty()){
		BaseClass::UnregisterSubscription(clientSubscription.first, subscriptionId);
		errorMessage = QStringLiteral("Failed to register upstream subscription");
		return false;
	}

	bool isEntered = false;
	{
		QMutexLocker bridgeLocker(&m_bridgeMutex);
		QMutexLocker subscribersLocker(&m_mutex);
		for (const RequestNetworks& entry : m_registeredSubscribers){
			if (entry.networkRequests.value(subscriptionId).contains(networkRequestPtr)){
				ClientEntry clientEntry;
				clientEntry.upstreamSubscriptionId = upstreamSubscriptionId;
				clientEntry.commandId = gqlRequest.GetCommandId();
				clientEntry.userId = contextPtr != nullptr ? contextPtr->GetUserId() : QByteArray();
				clientEntry.requestPtr = networkRequestPtr;
				m_clientEntries.insert(clientSubscription, clientEntry);
				m_upstreamToClientsMap[upstreamSubscriptionId].append(clientSubscription);
				isEntered = true;
				break;
			}
		}
	}

	if (!isEntered){
		m_subscriptionManagerCompPtr->UnregisterSubscription(upstreamSubscriptionId, *this);
		errorMessage = QStringLiteral("Client subscription closed during upstream registration");
		return false;
	}

	// The upstream subscription can be shared or answered already: its status was told before the client was entered.
	// Asked without the lock, which the manager must not wait for; an answer coming meanwhile finds the client entered
	const SubscriptionStatus upstreamStatus = m_subscriptionManagerCompPtr->GetSubscriptionStatus(upstreamSubscriptionId);
	if (upstreamStatus == SS_REGISTERED || upstreamStatus == SS_REFUSED){
		QMutexLocker bridgeLocker(&m_bridgeMutex);
		const auto it = m_clientEntries.find(clientSubscription);
		if (it != m_clientEntries.end() && it->requestPtr == networkRequestPtr && it->toldStatus == SS_IN_REGISTRATION){
			if (upstreamStatus == SS_REGISTERED){
				ConfirmStart(subscriptionId, *it);
			}
			else{
				RefuseSubscription(subscriptionId, *it, QString());
			}
		}
	}

	return true;
}


bool CPublisherSubscriberBridgeComp::UnregisterSubscription(const QByteArray& connectionId, const QByteArray& subscriptionId)
{
	QByteArray upstreamSubscriptionId;
	bool isUnregistered;

	{
		QMutexLocker locker(&m_bridgeMutex);
		isUnregistered = BaseClass::UnregisterSubscription(connectionId, subscriptionId);
		const ClientSubscription clientSubscription(connectionId, subscriptionId);
		upstreamSubscriptionId = m_clientEntries.take(clientSubscription).upstreamSubscriptionId;

		const auto it = m_upstreamToClientsMap.find(upstreamSubscriptionId);
		if (it != m_upstreamToClientsMap.end()){
			it->removeAll(clientSubscription);
			if (it->isEmpty()){
				m_upstreamToClientsMap.erase(it);
			}
		}
	}

	if (m_subscriptionManagerCompPtr.IsValid() && !upstreamSubscriptionId.isEmpty()){
		m_subscriptionManagerCompPtr->UnregisterSubscription(upstreamSubscriptionId, *this);
	}

	return isUnregistered;
}


// protected methods

// reimplemented (icomp::CComponentBase)

void CPublisherSubscriberBridgeComp::OnComponentCreated()
{
	BaseClass::OnComponentCreated();
}


void CPublisherSubscriberBridgeComp::OnComponentDestroyed()
{
	if (m_subscriptionManagerCompPtr.IsValid()){
		QList<QByteArray> registrations;
		{
			QMutexLocker locker(&m_bridgeMutex);
			for (const ClientEntry& clientEntry : std::as_const(m_clientEntries)){
				registrations.append(clientEntry.upstreamSubscriptionId);
			}
			m_clientEntries.clear();
			m_upstreamToClientsMap.clear();
		}
		for (const QByteArray& upstreamSubscriptionId : registrations){
			m_subscriptionManagerCompPtr->UnregisterSubscription(upstreamSubscriptionId, *this);
		}
	}

	BaseClass::OnComponentDestroyed();
}


// reimplemented (imtclientgql::IGqlSubscriptionClient)

void CPublisherSubscriberBridgeComp::OnResponseReceived(
			const QByteArray& subscriptionId,
			const QByteArray& subscriptionData)
{
	// Extract the inner payload to avoid double-wrapping
	QByteArray payload = subscriptionData;
	QByteArray commandId;
	QJsonDocument jsonDoc = QJsonDocument::fromJson(subscriptionData);
	if (jsonDoc.isObject()){
		QJsonObject jsonObject = jsonDoc.object();
		// Find the first object-valued key in the JSON and use it as commandId
		for (const QString& key : jsonObject.keys()){
			QJsonValue innerValue = jsonObject.value(key);
			if (innerValue.isObject()){
				QJsonDocument innerDoc;
				innerDoc.setObject(innerValue.toObject());
				payload = innerDoc.toJson(QJsonDocument::Compact);

				commandId = key.toUtf8();
				break;
			}
		}
	}

	NotifyAccessChanged(subscriptionId, commandId);

	// Kept to the end: a request cannot be destroyed meanwhile
	QMutexLocker bridgeLocker(&m_bridgeMutex);
	for (const ClientSubscription& client : m_upstreamToClientsMap.value(subscriptionId)){
		const auto it = m_clientEntries.constFind(client);
		if (it != m_clientEntries.cend()){
			PushDataToSubscriber(client.second, commandId.isEmpty() ? it->commandId : commandId, payload, *it->requestPtr);
		}
	}
}


void CPublisherSubscriberBridgeComp::OnSubscriptionStatusChanged(
			const QByteArray& subscriptionId,
			const SubscriptionStatus& status,
			const QString& message)
{
	if (status != SS_REGISTERED && status != SS_REFUSED){
		return;
	}

	QMutexLocker bridgeLocker(&m_bridgeMutex);

	for (const ClientSubscription& client : m_upstreamToClientsMap.value(subscriptionId)){
		const auto it = m_clientEntries.find(client);
		if (it == m_clientEntries.end()){
			continue;
		}

		if (status == SS_REFUSED){
			RefuseSubscription(client.second, *it, message);
		}
		else if (it->toldStatus != SS_REGISTERED){
			// Also after a refusal: the server behind took the subscription again, e.g. with renewed credentials of this server
			ConfirmStart(client.second, *it);
		}
	}
}


// private methods

void CPublisherSubscriberBridgeComp::NotifyAccessChanged(const QByteArray& upstreamSubscriptionId, const QByteArray& commandId)
{
	if (m_accessCommandIdsAttrPtr.FindValue(commandId) < 0){
		return;
	}

	QSet<QByteArray> userIds;
	{
		QMutexLocker bridgeLocker(&m_bridgeMutex);
		for (const ClientSubscription& client : m_upstreamToClientsMap.value(upstreamSubscriptionId)){
			const QByteArray userId = m_clientEntries.value(client).userId;
			if (!userId.isEmpty()){
				userIds.insert(userId);
			}
		}
	}

	for (const QByteArray& userId : userIds){
		istd::IChangeable::ChangeSet changeSet(imtbase::IObjectCollection::CF_OBJECT_DATA_CHANGED);
		changeSet.SetChangeInfo(imtbase::IObjectCollection::CN_OBJECT_DATA_CHANGED, userId);
		istd::CChangeNotifier changeNotifier(this, &changeSet);
	}
}


void CPublisherSubscriberBridgeComp::ConfirmStart(const QByteArray& subscriptionId, ClientEntry& clientEntry) const
{
	clientEntry.toldStatus = SS_REGISTERED;

	const imthttp::CWebSocketRequest* webSocketRequestPtr = dynamic_cast<const imthttp::CWebSocketRequest*>(clientEntry.requestPtr);
	if (webSocketRequestPtr == nullptr || !webSocketRequestPtr->IsStartConfirmationExpected()){
		return;
	}

	SendToClient(clientEntry, imthttp::IProtocolEngine::SC_OK,
				QStringLiteral(R"({"type": "start_ack","id": "%1"})").arg(QString::fromUtf8(subscriptionId)).toUtf8());
}


void CPublisherSubscriberBridgeComp::RefuseSubscription(const QByteArray& subscriptionId, ClientEntry& clientEntry, const QString& message) const
{
	clientEntry.toldStatus = SS_REFUSED;

	// The reason of the server behind goes on: the client tells a retry from a refusal by it
	QJsonObject extensions;
	extensions["type"] = QStringLiteral("Warning");
	const QJsonArray errors = QJsonDocument::fromJson(message.toUtf8()).object().value("payload").toArray();
	QString code = errors.isEmpty() ? QString() : errors.first().toObject().value("extensions").toObject().value("code").toString();
	// The session refused there is the one of this server, not the one of the client
	if (code == QString::fromUtf8(s_subscriptionSessionForbiddenCode)){
		code = QString::fromUtf8(s_subscriptionForbiddenCode);
	}
	if (!code.isEmpty()){
		extensions["code"] = code;
	}

	// Without this the client waits for events that never come
	SendToClient(clientEntry, imthttp::IProtocolEngine::SC_OPERATION_NOT_AVAILABLE,
				QStringLiteral(R"({"id": "%1","type": "error","payload": [{"message": "The server behind this one refused the subscription","extensions": %2}]})")
							.arg(QString::fromUtf8(subscriptionId), QString::fromUtf8(QJsonDocument(extensions).toJson(QJsonDocument::Compact))).toUtf8());
}


void CPublisherSubscriberBridgeComp::SendToClient(
			const ClientEntry& clientEntry,
			imthttp::IProtocolEngine::StatusCode statusCode,
			const QByteArray& body) const
{
	if (!m_requestManagerCompPtr.IsValid()){
		return;
	}

	const imthttp::IRequest& networkRequest = *clientEntry.requestPtr;
	imthttp::ConstResponsePtr responsePtr(networkRequest.GetProtocolEngine().CreateResponse(
				networkRequest,
				statusCode,
				body,
				QByteArrayLiteral("text/html; charset=utf-8")).PopInterfacePtr());
	if (responsePtr.IsValid()){
		m_requestManagerCompPtr->SendResponse(networkRequest.GetRequestId(), responsePtr);
	}
}


} // namespace imtservergql


