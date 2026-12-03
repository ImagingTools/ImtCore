// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtservergql/CPublisherSubscriberBridgeComp.h>


// Qt includes
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

// ImtCore includes
#include <imtgql/CGqlRequest.h>
#include <imtgql/IGqlContext.h>
#include <imtrest/IProtocolEngine.h>


namespace imtservergql
{


// public methods

// reimplemented (imtgql::IGqlSubscriberController via CGqlPublisherCompBase)

bool CPublisherSubscriberBridgeComp::RegisterSubscription(
			const QByteArray& subscriptionId,
			const imtgql::CGqlRequest& gqlRequest,
			const imtrest::IRequest& networkRequest,
			QString& errorMessage)
{
	if (!m_subscriptionManagerCompPtr.IsValid()){
		errorMessage = QStringLiteral("Subscription manager is not configured");
		return false;
	}

	const ClientSubscription clientSubscription(GetConnectionId(networkRequest), subscriptionId);
	const imtrest::IRequest* networkRequestPtr = &networkRequest;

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
				m_clientToUpstreamMap.insert(clientSubscription, upstreamSubscriptionId);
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
		upstreamSubscriptionId = m_clientToUpstreamMap.take(clientSubscription);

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
			registrations = m_clientToUpstreamMap.values();
			m_clientToUpstreamMap.clear();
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

	QMutexLocker bridgeLocker(&m_bridgeMutex);
	QMutexLocker locker(&m_mutex);
	const QList<ClientSubscription> clients = m_upstreamToClientsMap.value(subscriptionId);
	bridgeLocker.unlock();
	for (const ClientSubscription& client : clients){
		for (const RequestNetworks& entry : m_registeredSubscribers){
			for (const imtrest::IRequest* requestPtr : entry.networkRequests.value(client.second)){
				if (requestPtr != nullptr && GetConnectionId(*requestPtr) == client.first){
					PushDataToSubscriber(client.second, commandId.isEmpty() ? entry.gqlRequest.GetCommandId() : commandId, payload, *requestPtr);
				}
			}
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
	const QString code = errors.isEmpty() ? QString() : errors.first().toObject().value("extensions").toObject().value("code").toString();
	if (!code.isEmpty()){
		extensions["code"] = code;
	}
	const QByteArray extensionsJson = QJsonDocument(extensions).toJson(QJsonDocument::Compact);

	QMutexLocker bridgeLocker(&m_bridgeMutex);
	QMutexLocker locker(&m_mutex);
	const QList<ClientSubscription> clients = m_upstreamToClientsMap.value(subscriptionId);
	bridgeLocker.unlock();

	// The clients were told the subscription is made: without this they wait for events that never come
	for (const ClientSubscription& client : clients){
		for (const RequestNetworks& entry : m_registeredSubscribers){
			const QList<const imtrest::IRequest*> requests = entry.networkRequests.value(client.second);
			for (const imtrest::IRequest* networkRequestPtr : requests){
				Q_ASSERT(networkRequestPtr != nullptr);
				if (networkRequestPtr == nullptr || GetConnectionId(*networkRequestPtr) != client.first){
					continue;
				}

				const QByteArray body = QStringLiteral(R"({"id": "%1","type": "error","payload": [{"message": "The server behind this one refused the subscription","extensions": %2}]})")
							.arg(QString::fromUtf8(client.second), QString::fromUtf8(extensionsJson)).toUtf8();

				imtrest::ConstResponsePtr responsePtr(networkRequestPtr->GetProtocolEngine().CreateResponse(
							*networkRequestPtr,
							imtrest::IProtocolEngine::SC_OPERATION_NOT_AVAILABLE,
							body,
							QByteArrayLiteral("text/html; charset=utf-8")).PopInterfacePtr());
				if (responsePtr.IsValid()){
					m_requestManagerCompPtr->SendResponse(networkRequestPtr->GetRequestId(), responsePtr);
				}
			}

		}
	}
}


} // namespace imtservergql


