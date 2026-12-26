// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtservergql/CGqlPublisherCompBase.h>


// Qt includes
#include <QtCore/QSet>

// ACF includes
#include<istd/TDelPtr.h>

// ImtCore includes
#include<imthttp/IProtocolEngine.h>
#include<imthttp/ITransport.h>
#include<imthttp/CWebSocketRequest.h>
#include <imtservergql/imtservergql.h>


namespace imtservergql
{


// public methods

// reimplemented (imtgql::IGqlSubscriberController)

bool CGqlPublisherCompBase::IsRequestSupported(const imtgql::CGqlRequest& gqlRequest) const
{
	const imtgql::CGqlFieldObject& fieldsPtr = gqlRequest.GetFields();
	if (fieldsPtr.GetFieldIds().isEmpty()){
		return false;
	}

	QByteArray commandId = gqlRequest.GetCommandId();

	return m_commandIdsAttrPtr.FindValue(commandId) != -1;
}


bool CGqlPublisherCompBase::IsOpenFor(SubscriberKind subscriberKind, const imtgql::CGqlRequest& /*gqlRequest*/) const
{
	// What a publisher sends a user is its own business: it filters the events by the subscriber
	return subscriberKind == SK_USER;
}


bool CGqlPublisherCompBase::IsStartConfirmedLater(const imtgql::CGqlRequest& /*gqlRequest*/) const
{
	return false;
}


bool CGqlPublisherCompBase::RegisterSubscription(
			const QByteArray& subscriptionId,
			const imtgql::CGqlRequest& gqlRequest,
			const imthttp::IRequest& networkRequest,
			QString& errorMessage)
{
	Q_ASSERT(IsRequestSupported(gqlRequest));

	if (!IsRequestSupported(gqlRequest)){
		errorMessage = QStringLiteral("Request with command-ID: '%1 'is not supported").arg(gqlRequest.GetCommandId());
		SendErrorMessage(0, errorMessage, "CGqlPublisherCompBase");

		return false;
	}

	if (m_readPermissionsAttrPtr.GetCount() > 0){
		const imtgql::IGqlContext* contextPtr = gqlRequest.GetRequestContext();
		const imtauth::IUserInfo* userInfoPtr = contextPtr != nullptr ? contextPtr->GetUserInfo() : nullptr;
		// The servers of products without tokens subscribe without signing in
		bool isAllowed = userInfoPtr == nullptr && m_serverTokenReceiverCompPtr.IsValid() && !m_serverTokenReceiverCompPtr->IsEnabled();
		if (userInfoPtr != nullptr){
			isAllowed = userInfoPtr->IsAdmin();
			if (!isAllowed){
				QByteArrayList declaredPermissions;
				for (int index = 0; index < m_readPermissionsAttrPtr.GetCount(); ++index){
					declaredPermissions.append(m_readPermissionsAttrPtr[index]);
				}
				const QByteArrayList applicablePermissions = imtauth::SelectApplicablePermissions(
							declaredPermissions, !contextPtr->GetTenantId().isEmpty());
				QByteArrayList heldPermissions = imtauth::CollectHeldPermissions(
							GetUserPermissions(*contextPtr), contextPtr->GetOrganizationPermissions(), applicablePermissions);
				if (contextPtr->HasPermissionBoundary()){
					const QByteArrayList boundary = contextPtr->GetPermissionBoundary();
					heldPermissions.removeIf([&boundary](const QByteArray& permission){
						return !imtauth::IsPermissionPathDeclared(boundary, permission);
					});
				}
				for (const QByteArray& permission : applicablePermissions){
					if (imtauth::HasPermission(heldPermissions, permission)){
						isAllowed = true;
						break;
					}
				}
			}
		}
		if (!isAllowed){
			errorMessage = QStringLiteral("The subscription '%1' is not allowed").arg(QString::fromUtf8(gqlRequest.GetCommandId()));
			return false;
		}
	}

	const imthttp::CWebSocketRequest* constWebSocketRequest = dynamic_cast<const imthttp::CWebSocketRequest*>(&networkRequest);
	imthttp::CWebSocketRequest* webSocketRequest = dynamic_cast<imthttp::CWebSocketRequest*>(const_cast<imthttp::CWebSocketRequest*>(constWebSocketRequest));
	if (webSocketRequest == nullptr){
		errorMessage = QStringLiteral("Internal error");
		SendErrorMessage(0, errorMessage, "CGqlPublisherCompBase");

		return false;
	}

	QMutexLocker locker(&m_mutex);

	// Duplicate check
	const QByteArray connectionId = GetConnectionId(networkRequest);
	Q_ASSERT(!connectionId.isEmpty());
	RequestNetworks* matchingEntryPtr = nullptr;
	for (RequestNetworks& entry : m_registeredSubscribers) {
		if (matchingEntryPtr == nullptr && entry.gqlRequest.IsEqual(gqlRequest)){
			matchingEntryPtr = &entry;
		}

		const QList<const imthttp::IRequest*> requests = entry.networkRequests.value(subscriptionId);
		for (const imthttp::IRequest* requestPtr : requests) {
			Q_ASSERT(requestPtr != nullptr);
			if (requestPtr == nullptr) {
				continue;
			}

			const QByteArray entryConnectionId = GetConnectionId(*requestPtr);
			Q_ASSERT(!entryConnectionId.isEmpty());
			if (entryConnectionId == connectionId) {
				errorMessage = QStringLiteral("Subscription ID already in use.");
				return false;
			}
		}
	}

	if (matchingEntryPtr != nullptr){
		matchingEntryPtr->networkRequests[subscriptionId].append(&networkRequest);
	}
	else{
		RequestNetworks newEntry;
		newEntry.gqlRequest.CopyFrom(gqlRequest);
		newEntry.networkRequests.insert(subscriptionId, QList<const imthttp::IRequest*>() << &networkRequest);

		m_registeredSubscribers.append(newEntry);
	}

	webSocketRequest->RegisterRequestEventHandler(this);

	return true;
}


bool CGqlPublisherCompBase::UnregisterSubscription(const QByteArray& connectionId, const QByteArray& subscriptionId)
{
	Q_ASSERT(!connectionId.isEmpty());

	QMutexLocker locker(&m_mutex);

	for (int i = 0; i < m_registeredSubscribers.size(); ++i) {
		RequestNetworks& entry = m_registeredSubscribers[i];
		const auto found = entry.networkRequests.find(subscriptionId);
		if (found == entry.networkRequests.end()) {
			continue;
		}

		QList<const imthttp::IRequest*>& requests = found.value();
		for (int j = 0; j < requests.size(); ++j) {
			Q_ASSERT(requests[j] != nullptr);
			if (requests[j] == nullptr) {
				continue;
			}

			const QByteArray entryConnectionId = GetConnectionId(*requests[j]);
			Q_ASSERT(!entryConnectionId.isEmpty());
			if (entryConnectionId != connectionId) {
				continue;
			}

			requests.removeAt(j);
			if (requests.isEmpty()) {
				entry.networkRequests.erase(found);
			}
			if (entry.networkRequests.isEmpty()) {
				m_registeredSubscribers.removeAt(i);
			}

			return true;
		}
	}

	return false;
}


// reimplemented (imthttp::IRequestEventHandler)

void CGqlPublisherCompBase::OnRequestDestroyed(imthttp::IRequest* request)
{
	imthttp::CWebSocketRequest* webSocketRequestPtr = dynamic_cast<imthttp::CWebSocketRequest*>(request);
	if (webSocketRequestPtr != nullptr){
		const QByteArray connectionId = webSocketRequestPtr->GetConnectionId();
		Q_ASSERT(!connectionId.isEmpty());

		UnregisterSubscription(connectionId, webSocketRequestPtr->GetQueryId());
	}
}


// protected methods

QByteArray CGqlPublisherCompBase::GetConnectionId(const imthttp::IRequest& networkRequest)
{
	const imthttp::CWebSocketRequest* webSocketRequestPtr = dynamic_cast<const imthttp::CWebSocketRequest*>(&networkRequest);
	const QByteArray connectionId = webSocketRequestPtr != nullptr ? webSocketRequestPtr->GetConnectionId() : QByteArray();
	Q_ASSERT(!connectionId.isEmpty());

	return connectionId;
}


bool CGqlPublisherCompBase::PushDataToSubscriber(
			const QByteArray& subscriptionId,
			const QByteArray& commandId,
			const QByteArray& data,
			const imthttp::IRequest& networkRequest,
			const bool useAwsStyle) const
{
	if (!m_requestManagerCompPtr.IsValid()){
		Q_ASSERT_X(false, "Attribute 'RequestManager' was not set", "CGqlPublisherCompBase");
		return false;
	}

	const auto* wsRequest = dynamic_cast<const imthttp::CWebSocketRequest*>(&networkRequest);
	const bool isSubscribe = wsRequest && (wsRequest->GetMethodType() == imthttp::CWebSocketRequest::MT_SUBSCRIBE);

	QString typeId = "data";
	if (!useAwsStyle || isSubscribe){
		typeId = "next";
	}

	QByteArray body = QStringLiteral(R"({"type": "%1","id": "%2","payload": {"data": {"%3": %4}}})")
			.arg(typeId)
			.arg(subscriptionId)
			.arg(commandId)
			.arg(data).toUtf8();

	QByteArray reponseTypeId = QByteArrayLiteral("application/json; charset=utf-8");
	const imthttp::IProtocolEngine& engine = networkRequest.GetProtocolEngine();

	imthttp::ConstResponsePtr responsePtr(engine.CreateResponse(networkRequest, imthttp::IProtocolEngine::SC_OK, body, reponseTypeId).PopInterfacePtr());
	if (!responsePtr.IsValid()){
		SendErrorMessage(0, QStringLiteral("Unable to send response to subscriber. Error: Response is invalid"), "CGqlPublisherCompBase");
		return false;
	}

	bool retVal = m_requestManagerCompPtr->SendResponse(networkRequest.GetRequestId(), responsePtr);
	if (!retVal){
		QString message = QStringLiteral("Unable to send response to subscriber. Data: '%1'").arg(data);
		SendErrorMessage(0, message, "CGqlPublisherCompBase");
	}

	return retVal;
}


QByteArrayList CGqlPublisherCompBase::GetSubscriberUserIds(const QByteArray& commandId, std::function<bool(const imtgql::CGqlRequest&)> predicate) const
{
	QByteArrayList retVal;
	QSet<QByteArray> seen;

	QMutexLocker locker(&m_mutex);

	for (const RequestNetworks& entry : std::as_const(m_registeredSubscribers)){
		if (entry.gqlRequest.GetCommandId() != commandId || (predicate && !predicate(entry.gqlRequest))){
			continue;
		}

		const imtgql::IGqlContext* contextPtr = entry.gqlRequest.GetRequestContext();
		const QByteArray userId = (contextPtr != nullptr) ? contextPtr->GetUserId() : QByteArray();
		if (!userId.isEmpty() && !seen.contains(userId)){
			seen.insert(userId);
			retVal.append(userId);
		}
	}

	return retVal;
}


bool CGqlPublisherCompBase::PublishData(const QByteArray& commandId, const QByteArray& data) const
{
	return PublishDataFiltered(commandId, data, nullptr);
}


bool CGqlPublisherCompBase::PublishDataFiltered(
	const QByteArray& commandId,
	const QByteArray& data,
	std::function<bool(const imtgql::CGqlRequest&)> predicate) const
{
	PublishSelectedData(commandId, [&data, &predicate](const imtgql::CGqlRequest& gqlRequest){
		return (!predicate || predicate(gqlRequest)) ? QByteArrayList({data}) : QByteArrayList();
	});

	return true;
}


void CGqlPublisherCompBase::PublishSelectedData(const QByteArray& commandId, const std::function<QByteArrayList(const imtgql::CGqlRequest&)>& selector) const
{
	// The push MUST run while holding m_mutex, not after releasing it. Each stored
	// const imthttp::IRequest* is a raw pointer to a CWebSocketRequest that the thread of its connection
	// deletes the instant that socket disconnects (or the server is destroyed); CWebSocketRequest's dtor
	// calls OnRequestDestroyed() -> UnregisterSubscription(), which removes the entry under THIS same
	// m_mutex before the object's memory is freed. A previous version copied the raw pointers into a
	// local list, released the lock "to keep the server responsive", and dereferenced them afterwards -
	// a socket disconnect on another thread could then free a request in that gap, so *req became a
	// use-after-free (reproduced live: server crash under concurrent load / many workers, with the last
	// flushed log line being the WebSocket lifetime guard in CWebSocketServletComp). Publishing under
	// the lock closes that window: the dtor's UnregisterSubscription blocks on m_mutex until this push
	// completes, so every request stays alive for the whole call. This is deadlock-free - the actual
	// send in PushDataToSubscriber is a non-blocking emit() over a Qt::QueuedConnection to the socket
	// thread (CWebSocketSender), never a blocking cross-thread wait - and it matches how the sibling
	// CPublisherSubscriberBridgeComp already publishes (push while holding the same mutex).
	QMutexLocker locker(&m_mutex);

	for (const auto& entry : m_registeredSubscribers) {
		if (entry.gqlRequest.GetCommandId() != commandId) {
			continue;
		}

		const QByteArrayList messages = selector(entry.gqlRequest);
		if (messages.isEmpty()) {
			continue;
		}

		for (auto it = entry.networkRequests.constBegin(); it != entry.networkRequests.constEnd(); ++it) {
			for (const imthttp::IRequest* networkRequestPtr : it.value()) {
				Q_ASSERT(networkRequestPtr != nullptr);
				if (networkRequestPtr == nullptr){
						continue;
				}

				for (const QByteArray& data : messages) {
					if (!PushDataToSubscriber(it.key(), commandId, data, *networkRequestPtr)){
						QString message = QStringLiteral("Unable to notify subscriber about the changes. Subscription-ID: '%1', '%2'").arg(commandId, data);
						SendErrorMessage(0, message, "CGqlPublisherCompBase");
					}
				}
			}
		}
	}
}


} // namespace imtservergql
