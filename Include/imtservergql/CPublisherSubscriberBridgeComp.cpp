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
#include <imthttp/IProtocolEngine.h>
#include <imtservergql/imtservergql.h>


namespace imtservergql
{


// public methods

// reimplemented (imtgql::IGqlSubscriberController via CGqlPublisherCompBase)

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
				return true;
			}
		}
	}

	m_subscriptionManagerCompPtr->UnregisterSubscription(upstreamSubscriptionId, *this);
	errorMessage = QStringLiteral("Client subscription closed during upstream registration");
	return false;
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
	if (status != SS_REFUSED || !m_requestManagerCompPtr.IsValid()){
		return;
	}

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
	const QByteArray extensionsJson = QJsonDocument(extensions).toJson(QJsonDocument::Compact);

	QMutexLocker bridgeLocker(&m_bridgeMutex);

	// The clients were told the subscription is made: without this they wait for events that never come
	for (const ClientSubscription& client : m_upstreamToClientsMap.value(subscriptionId)){
		const auto it = m_clientEntries.constFind(client);
		if (it == m_clientEntries.cend()){
			continue;
		}

		const imthttp::IRequest& networkRequest = *it->requestPtr;
		const QByteArray body = QStringLiteral(R"({"id": "%1","type": "error","payload": [{"message": "The server behind this one refused the subscription","extensions": %2}]})")
					.arg(QString::fromUtf8(client.second), QString::fromUtf8(extensionsJson)).toUtf8();

		imthttp::ConstResponsePtr responsePtr(networkRequest.GetProtocolEngine().CreateResponse(
					networkRequest,
					imthttp::IProtocolEngine::SC_OPERATION_NOT_AVAILABLE,
					body,
					QByteArrayLiteral("text/html; charset=utf-8")).PopInterfacePtr());
		if (responsePtr.IsValid()){
			m_requestManagerCompPtr->SendResponse(networkRequest.GetRequestId(), responsePtr);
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


} // namespace imtservergql


