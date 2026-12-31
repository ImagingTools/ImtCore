// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtclientgql/CSubscriptionManagerComp.h>


// Qt includes
#include <QtCore/QDebug>
#include <QtCore/QFutureWatcher>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QMessageAuthenticationCode>
#include <QtCore/QMetaObject>
#include <QtCore/QThread>
#include <QtCore/QUuid>
#include <QtNetwork/QNetworkRequest>
#include <QtCore/QUrl>

// ImtCore includes
#include <imtbase/imtbase.h>
#include <imthttp/CWebSocketRequest.h>
#include <imtgql/CGqlResponse.h>
#include <imtservergql/imtservergql.h>


namespace imtclientgql
{


namespace
{


void RemoveHeader(QJsonObject& headersObject, const QByteArray& headerKey)
{
	for (const QString& headerId : headersObject.keys()){
		if (headerId.compare(QString(headerKey), Qt::CaseInsensitive) == 0){
			headersObject.remove(headerId);
		}
	}
}


/**
	The token of this server names the product only: the rights of a request come from the token of its user.
	The same headers a client sent here are dropped: they are not this server's to forward.
*/
void InsertServerToken(const QByteArray& serverToken, QJsonObject& headersObject)
{
	RemoveHeader(headersObject, imtbase::s_serverTokenHeaderId);

	if (!serverToken.isEmpty()){
		headersObject[QString(imtbase::s_serverTokenHeaderId)] = QString(serverToken);
	}
}


/**
	A server acting on its own is named by its token alone: the token of the user of a request and the product named for it stay here.
*/
void InsertServerPrincipal(const QByteArray& serverToken, QJsonObject& headersObject)
{
	RemoveHeader(headersObject, imtbase::s_authenticationTokenHeaderId);
	RemoveHeader(headersObject, imtbase::s_productIdHeaderId);

	if (!serverToken.isEmpty()){
		headersObject[QString(imtbase::s_authenticationTokenHeaderId)] = QString(serverToken);
	}
}


/**
	The product and the language the request was resolved for, as the HTTP client sends them: a web client served by a
	product server sends no product, the server knows it.
*/
void InsertContextHeaders(const imtgql::IGqlContext& context, QJsonObject& headersObject)
{
	const QByteArray productId = context.GetProductId();
	if (!productId.isEmpty()){
		RemoveHeader(headersObject, imtbase::s_productIdHeaderId);

		headersObject[QString(imtbase::s_productIdHeaderId)] = QString(productId);
	}

	const QByteArray languageId = context.GetLanguageId();
	if (!languageId.isEmpty()){
		headersObject[QString(imtbase::s_languageIdHeaderId)] = QString(languageId);
	}
}


} // namespace


// public methods

CSubscriptionManagerComp::CSubscriptionManagerComp()
	:m_accessTokenObserver(*this),
	m_serverCredentialObserver(*this)
{
}


// reimplemented (imtgql::IGqlSubscriptionManager)

QByteArray CSubscriptionManagerComp::RegisterSubscription(
			const imtgql::IGqlRequest& subscriptionRequest,
			IGqlSubscriptionClient& subscriptionClient)
{
	if (!m_connectionStatusProviderCompPtr.IsValid()){
		return QByteArray();
	}

	auto requestImplPtr = dynamic_cast<const imtgql::CGqlRequest*>(&subscriptionRequest);
	if (requestImplPtr == nullptr){
		SendWarningMessage(0, "Unexpected subscription request");

		return QByteArray();
	}

	QByteArray clientId = requestImplPtr->GetHeader("clientid");

	QMutexLocker locker(&m_registeredClientsMutex);

	const auto createRegistration = [&subscriptionClient]() {
		auto registrationPtr = std::make_shared<ClientRegistration>();
		registrationPtr->clientPtr = &subscriptionClient;

		return registrationPtr;
	};

	for (auto it = m_registeredClients.begin(); it != m_registeredClients.end(); ++it){
		if (it->m_clientId == clientId && it->m_request.IsEqual(subscriptionRequest)){
			const QByteArray subscriptionId = it.key();
			for (const auto& registrationPtr : it->m_clients){
				if (registrationPtr->clientPtr == &subscriptionClient){
					++registrationPtr->referenceCount;
					return subscriptionId;
				}
			}

			const std::shared_ptr<ClientRegistration> registrationPtr = createRegistration();
			it->m_clients.append(registrationPtr);
			const IGqlSubscriptionClient::SubscriptionStatus status = it->m_status;

			locker.unlock();

			// The subscription is shared and under way: the new client learns where it stands
			QMutexLocker dispatchLocker(&registrationPtr->dispatchMutex);
			if (registrationPtr->isRegistered){
				subscriptionClient.OnSubscriptionStatusChanged(subscriptionId, status, QString());
			}

			return subscriptionId;
		}
	}

	QByteArray subscriptionId = QUuid::createUuid().toString(QUuid::WithoutBraces).toLocal8Bit();

	SubscriptionHelper subscriptionHelper;
	subscriptionHelper.m_request = *requestImplPtr;
	subscriptionHelper.m_clientId = clientId;
	subscriptionHelper.m_status = IGqlSubscriptionClient::SS_IN_REGISTRATION;
	subscriptionHelper.m_clients.append(createRegistration());
	m_registeredClients.insert(subscriptionId, subscriptionHelper);

	if (!SubscriptionRegister(*requestImplPtr, subscriptionId)){
		m_registeredClients.remove(subscriptionId);

		return QByteArray();
	}

	const bool isConnected = m_connectionStatusProviderCompPtr->GetConnectionStatus() == imtcom::IConnectionStatusProvider::CS_CONNECTED;
	m_registeredClients[subscriptionId].m_isRegistrationSent = isConnected;
	locker.unlock();

	if (isConnected){
		UpdateCustomerSubscriptionStatuses(subscriptionId);
	}

	return subscriptionId;
}


bool CSubscriptionManagerComp::UnregisterSubscription(
			const QByteArray& subscriptionId,
			const imtclientgql::IGqlSubscriptionClient& subscriptionClient)
{
	std::shared_ptr<ClientRegistration> registrationPtr;

	{
		QMutexLocker locker(&m_registeredClientsMutex);

		const auto foundIt = m_registeredClients.find(subscriptionId);
		if (foundIt == m_registeredClients.end()){
			return false;
		}

		for (int index = 0; index < foundIt->m_clients.size(); index++){
			if (foundIt->m_clients.at(index)->clientPtr == &subscriptionClient){
				if (--foundIt->m_clients.at(index)->referenceCount > 0){
					return true;
				}

				registrationPtr = foundIt->m_clients.takeAt(index);

				break;
			}
		}

		if (foundIt->m_clients.isEmpty()){
			// The server knows the subscription once it is sent over the connection, unless it refused it.
			// Not for the subscriptions routed to the clients of this server (RequestManager): their WebSocket client
			// does not handle a stop, and one sent to a client gone offline would only be reported as an error.
			// Sent under the lock, like every frame of a subscription: it cannot overtake a "start" of ReregisterSubscriptions().
			const bool isKnownToServer = m_subscriptionSenderCompPtr.IsValid()
						&& foundIt->m_isRegistrationSent
						&& foundIt->m_status != IGqlSubscriptionClient::SS_REFUSED;
			if (isKnownToServer){
				SubscriptionUnregister(foundIt->m_request, subscriptionId);
			}

			m_registeredClients.erase(foundIt);
		}
	}

	if (registrationPtr == nullptr){
		return false;
	}

	// Dropping the registration stops new callbacks; taking dispatchMutex waits out one
	// already running. The registry lock must be released first: dispatch takes
	// dispatchMutex and may then re-enter this method, so the reverse order would invert
	// the hierarchy.
	QMutexLocker dispatchLocker(&registrationPtr->dispatchMutex);
	registrationPtr->isRegistered = false;

	return true;
}


IGqlSubscriptionClient::SubscriptionStatus CSubscriptionManagerComp::GetSubscriptionStatus(const QByteArray& subscriptionId) const
{
	QMutexLocker locker(&m_registeredClientsMutex);

	const auto foundIt = m_registeredClients.constFind(subscriptionId);

	return foundIt != m_registeredClients.constEnd() ? foundIt->m_status : IGqlSubscriptionClient::SS_UNKNOWN;
}


// reimplemented (imod::CSingleModelObserverBase)

void CSubscriptionManagerComp::OnUpdate(const istd::IChangeable::ChangeSet& changeSet)
{
	if (!m_connectionStatusProviderCompPtr.IsValid()){
		return;
	}

	QMutexLocker locker(&m_registeredClientsMutex);

	QByteArray clientId = changeSet.GetChangeInfo("ClientId").toByteArray();
	QByteArrayList subscriptionIds = m_registeredClients.keys();

	for (const QByteArray& subscriptionId : subscriptionIds){
		if (changeSet.Contains(imtcom::IConnectionStatusProvider::CF_CONNECTED)){
			if (m_registeredClients[subscriptionId].m_clientId == clientId){
				m_registeredClients[subscriptionId].m_isRegistrationSent = SubscriptionRegister(m_registeredClients[subscriptionId].m_request, subscriptionId);
				m_registeredClients[subscriptionId].m_status = IGqlSubscriptionClient::SS_IN_REGISTRATION;
			}
		}
		else{
			if (m_registeredClients[subscriptionId].m_clientId == clientId){
				m_registeredClients[subscriptionId].m_status = IGqlSubscriptionClient::SS_IN_REGISTRATION;
				m_registeredClients[subscriptionId].m_isRegistrationSent = false;
			}
		}
	}

	locker.unlock();

	for (const QByteArray& subscriptionId : subscriptionIds){
		UpdateCustomerSubscriptionStatuses(subscriptionId);
	}
}


// reimplemented (imthttp::IRequestServlet)

bool CSubscriptionManagerComp::IsCommandSupported(const QByteArray& /*commandId*/) const
{
	return true;
}


imthttp::ConstResponsePtr CSubscriptionManagerComp::ProcessRequest(const imthttp::IRequest& request, const QByteArray& subCommandId) const
{
	QMutexLocker locker(&m_registeredClientsMutex);

	QByteArray commandId = subCommandId.isEmpty() ? request.GetCommandId() : subCommandId;

	auto webSocketRequest = dynamic_cast<const imthttp::CWebSocketRequest*>(&request);
	if (webSocketRequest != nullptr){
		QByteArray message = webSocketRequest->GetBody();

		QJsonParseError jsonError;
		QJsonDocument jsonDocument = QJsonDocument::fromJson(message, &jsonError);
		if (jsonDocument.isNull()){
			QByteArray errorMessage = QStringLiteral("Unable to convert message to JSON: '%1'").arg(jsonError.errorString()).toUtf8();
			qDebug() << errorMessage;

			locker.unlock();
			return CreateErrorResponse(errorMessage, request);
		}

		QJsonObject rootObject = jsonDocument.object();

		switch (webSocketRequest->GetMethodType())
		{
		case imthttp::CWebSocketRequest::MT_CONNECTION_ACK:
			for (auto it = m_registeredClients.begin(); it != m_registeredClients.end(); ++it){
				if (it->m_status == IGqlSubscriptionClient::SS_IN_REGISTRATION && !it->m_isRegistrationSent){
					it->m_isRegistrationSent = SubscriptionRegister(it->m_request, it.key());
				}
			}
		break;

		case imthttp::CWebSocketRequest::MT_COMPLETE:
			break;

		case imthttp::CWebSocketRequest::MT_START_ACK:{
			QByteArray subscriptionId = rootObject.value("id").toString().toLocal8Bit();
			const auto foundIt = m_registeredClients.find(subscriptionId);
			if (foundIt != m_registeredClients.end()){
				foundIt->m_status = IGqlSubscriptionClient::SS_REGISTERED;
				foundIt->m_isRegistrationSent = true;
				foundIt->m_isRefusalReported = false;
				foundIt->m_isRefusedForCredentials = false;

				// Dispatched outside the lock, like MT_DATA below.
				locker.unlock();
				UpdateCustomerSubscriptionStatuses(subscriptionId, message);
				locker.relock();
			}
		}
		break;

		case imthttp::CWebSocketRequest::MT_DATA:{
			QByteArray subscriptionId = rootObject.value("id").toString().toLocal8Bit();
			if (!rootObject.contains("payload")){
				break;
			}

			const auto foundIt = m_registeredClients.constFind(subscriptionId);
			if (foundIt != m_registeredClients.constEnd()){
				// Copied: a callback may re-enter this component and mutate the list. The
				// shared_ptrs keep the copy valid even if the registry entry goes away.
				const auto clients = foundIt->m_clients;

				QJsonObject payloadObject = rootObject.value("payload").toObject().value("data").toObject();

				QJsonDocument document;
				document.setObject(payloadObject);

				QByteArray payload = document.toJson(QJsonDocument::Compact);

				locker.unlock();
				for (const auto& registrationPtr : clients){
					// Held across the callback so UnregisterSubscription() blocks until it
					// returns. The copy can name a client unregistered since it was taken.
					QMutexLocker dispatchLocker(&registrationPtr->dispatchMutex);
					if (!registrationPtr->isRegistered || registrationPtr->clientPtr == nullptr){
						continue;
					}

					registrationPtr->clientPtr->OnResponseReceived(subscriptionId, payload);
				}
				locker.relock();
			}
		}
		break;

		case imthttp::CWebSocketRequest::MT_QUERY_DATA:{
			const QString key = QString::fromUtf8(webSocketRequest->GetQueryId());
			// Envelope is {"type":"query_data","id":"...","payload":{...GQL JSON...}}.
			// ParseModelResponse expects the GraphQL body only.
			QByteArray body = webSocketRequest->GetBody();
			{
				const QJsonDocument envelope = QJsonDocument::fromJson(body);
				if (envelope.isObject()){
					const QJsonValue payloadVal = envelope.object().value(QStringLiteral("payload"));
					if (payloadVal.isObject()){
						body = QJsonDocument(payloadVal.toObject()).toJson(QJsonDocument::Compact);
					}
					else if (payloadVal.isString()){
						body = payloadVal.toString().toUtf8();
					}
				}
			}
			locker.unlock();
			CompletePending(key, body, false);
		}
		break;

		case imthttp::CWebSocketRequest::MT_ERROR:
		{
			const QString key = QString::fromUtf8(webSocketRequest->GetQueryId());
			QByteArray body = webSocketRequest->GetBody();
			const QByteArray subscriptionId = rootObject.value("id").toString().toUtf8();
			const auto foundIt = m_registeredClients.find(subscriptionId);
			if (foundIt != m_registeredClients.end()){
				foundIt->m_status = IGqlSubscriptionClient::SS_REFUSED;
				const QJsonArray errors = rootObject.value("payload").toArray();
				const QByteArray code = errors.isEmpty() ? QByteArray() : errors.first().toObject().value("extensions").toObject().value("code").toString().toUtf8();
				foundIt->m_isRefusedForCredentials = code == imtservergql::s_subscriptionUnauthorizedCode;
				const QByteArray commandId = foundIt->m_request.GetCommandId();
				const bool isOwnSubscription = IsServerPrincipal(foundIt->m_request.GetRequestContext());
				const bool isReported = foundIt->m_isRefusalReported;
				foundIt->m_isRefusalReported = true;

				locker.unlock();
				if (!isReported){
					SendErrorMessage(0, QStringLiteral("The server refused the subscription '%1': %2").arg(QString::fromUtf8(commandId), QString::fromUtf8(body)), QStringLiteral("CSubscriptionManagerComp"));
				}
				UpdateCustomerSubscriptionStatuses(subscriptionId, QString::fromUtf8(body));

				// A subscription of this server itself: its token may be revoked
				if (isOwnSubscription && code != imtservergql::s_subscriptionPermissionsChangedCode && m_serverCredentialCompPtr.IsValid()){
					m_serverCredentialCompPtr->CheckAuthorization();
				}

				// Ended for a change of the access, as the web client does: started again at once, a refusal then waits for the retry
				if (code == imtservergql::s_subscriptionPermissionsChangedCode){
					RetryRefusedSubscriptions(subscriptionId);
				}
				else{
					ScheduleRefusedRetry();
				}

				return imthttp::ConstResponsePtr();
			}
			{
				const QJsonDocument envelope = QJsonDocument::fromJson(body);
				if (envelope.isObject()){
					const QJsonValue payloadVal = envelope.object().value(QStringLiteral("payload"));
					if (payloadVal.isObject()){
						body = QJsonDocument(payloadVal.toObject()).toJson(QJsonDocument::Compact);
					}
					else if (payloadVal.isString()){
						body = payloadVal.toString().toUtf8();
					}
					else if (payloadVal.isArray()){
						body = QJsonDocument(payloadVal.toArray()).toJson(QJsonDocument::Compact);
					}
				}
			}
			locker.unlock();
			// Deliver the body so async callers can parse GraphQL errors.
			CompletePending(key, body, true);
		}
			break;

		default:
			{
				QByteArray errorMessage = QStringLiteral("Method type not correct: %1").arg(webSocketRequest->GetMethodType()).toUtf8();

				return CreateErrorResponse(errorMessage, request);
			}
		break;
		}
	}
	else{
		QByteArray errorMessage = "Error request";

		return CreateErrorResponse(errorMessage, request);
	}

	return imthttp::ConstResponsePtr();
}


// reimplemented (IAsyncGqlClient)

QFuture<CSubscriptionManagerComp::GqlResult> CSubscriptionManagerComp::SendRequest(
			GqlRequestPtr requestPtr,
			imtbase::IUrlParam* /*urlParamPtr*/) const
{
	auto promisePtr = std::make_shared<QPromise<GqlResult>>();
	promisePtr->start();
	QFuture<GqlResult> future = promisePtr->future();

	auto FailFast = [promisePtr](ErrorCategory category, const QString& message) {
		promisePtr->addResult(GqlResult{GqlResponsePtr(), category, message});
		promisePtr->finish();
	};

	if (!requestPtr.IsValid()){
		FailFast(EC_INVALID_REQUEST, "Invalid request");
		return future;
	}

	if (!m_engineCompPtr.IsValid()){
		FailFast(EC_INTERNAL, "Protocol engine is not available");
		return future;
	}

	const QString key = QUuid::createUuid().toString(QUuid::WithoutBraces);

	QJsonObject dataObject;
	dataObject["type"] = "query";
	dataObject["id"] = key;
	QJsonObject payloadObject;
	payloadObject["data"] = QString(requestPtr->GetQuery());
	dataObject["payload"] = payloadObject;
	QJsonObject headersObject;
	const imtgql::IGqlContext* contextPtr = requestPtr->GetRequestContext();
	if (contextPtr != nullptr){
		imtgql::IGqlContext::Headers headers = contextPtr->GetHeaders();
		for (const QByteArray& headerId: headers.keys()){
			if (headerId != "accept-encoding" && headerId != imtbase::s_authenticationTokenHeaderId){
				headersObject[headerId] = QString(headers.value(headerId));
			}
		}

		InsertContextHeaders(*contextPtr, headersObject);
	}
	InsertServerToken(GetServerToken(), headersObject);
	if (IsServerPrincipal(contextPtr)){
		InsertServerPrincipal(GetServerToken(), headersObject);
	}
	dataObject["headers"] = headersObject;

	const QByteArray queryData = QJsonDocument(dataObject).toJson(QJsonDocument::Compact);
	imthttp::ConstRequestPtr constRequestPtr(
				m_engineCompPtr->CreateRequestForSend(*this, 0, queryData, "").PopInterfacePtr());

	{
		QMutexLocker lock(&m_pendingAsyncMutex);
		PendingAsync pending;
		pending.promisePtr = promisePtr;
		pending.requestPtr = requestPtr;
		m_pendingAsync.insert(key, pending);
	}

	// QFuture::cancel drops the pending entry so a late response is ignored.
	// The watcher must live on this component's thread (needs its event loop);
	// SendRequest may be called from a worker thread, so arm it via the same
	// invokeMethod pattern as the timeout below.
	{
		auto* self = const_cast<CSubscriptionManagerComp*>(this);
		const auto armCancelWatcher = [self, key, future]() {
			auto* watcherPtr = new QFutureWatcher<GqlResult>(self);
			QObject::connect(watcherPtr, &QFutureWatcherBase::canceled, self, [self, key]() {
				self->FailPending(key, EC_NONE, QString());
			});
			QObject::connect(watcherPtr, &QFutureWatcherBase::finished, watcherPtr, &QObject::deleteLater);
			watcherPtr->setFuture(future);
		};
		if (QThread::currentThread() == self->thread()){
			armCancelWatcher();
		}
		else{
			QMetaObject::invokeMethod(self, armCancelWatcher, Qt::QueuedConnection);
		}
	}

	if (!SendRequestInternal(*requestPtr, constRequestPtr)){
		FailPending(key, EC_NETWORK,
					QStringLiteral("Request could not be sent: '%1'").arg(requestPtr->GetCommandId()));
		return future;
	}

	// Timeout without nested loop for async callers. Arm the QTimer on this
	// component's thread only — QTimer::singleShot(ctx) constructs a temporary
	// QObject parented to ctx; doing that from a CWorkerThread while ctx lives
	// on the app thread triggers:
	//   QObject: Cannot create children for a parent that is in a different thread
	if (m_requestTimeoutMs > 0){
		const int timeoutMs = m_requestTimeoutMs;
		auto* self = const_cast<CSubscriptionManagerComp*>(this);
		const auto armTimeout = [self, key, timeoutMs]() {
			QTimer::singleShot(timeoutMs, self, [self, key]() {
				QMutexLocker lock(&self->m_pendingAsyncMutex);
				if (!self->m_pendingAsync.contains(key)){
					return;
				}
				lock.unlock();
				self->FailPending(key, EC_TIMEOUT, "Request timed out");
			});
		};
		if (QThread::currentThread() == self->thread()){
			armTimeout();
		}
		else{
			QMetaObject::invokeMethod(self, armTimeout, Qt::QueuedConnection);
		}
	}

	return future;
}


// protected methods

bool CSubscriptionManagerComp::SubscriptionRegister(const imtgql::CGqlRequest& subscriptionRequest, const QByteArray& subscriptionId) const
{
	if (!m_engineCompPtr.IsValid()){
		Q_ASSERT(0);

		return false;
	}

	QString authToken;

	QByteArray endpoint;
	QUrl url(endpoint);
	QString host = url.host();

	QJsonObject authorization;
	authorization["Authorization"] = authToken;
	authorization["host"] = host;

	QJsonObject extensions;
	extensions["authorization"] = authorization;

	QJsonObject payload;
	payload["data"] = QString(subscriptionRequest.GetQuery());
	payload["extensions"] = extensions;

	QJsonObject registerSubscription;
	registerSubscription["id"] = QString(subscriptionId);
	registerSubscription["type"] = "start";
	registerSubscription["payload"] = payload;

	QJsonObject headersObject;
	const imtgql::IGqlContext* contextPtr = subscriptionRequest.GetRequestContext();
	if (contextPtr != nullptr){
		imtgql::IGqlContext::Headers headers = contextPtr->GetHeaders();
		for (const QByteArray& headerId : headers.keys()){
			if (headerId != "accept-encoding"){
				headersObject[headerId] = QString(headers.value(headerId));
			}
		}

		InsertContextHeaders(*contextPtr, headersObject);
	}
	InsertServerToken(GetServerToken(), headersObject);

	// The request context is a clone taken when the subscription was created, so
	// its token is the one that was current back then. The server authenticates
	// every registration, so a re-registration after a refresh has to present the
	// token that is current now, not the captured one.
	if (IsServerPrincipal(contextPtr)){
		InsertServerPrincipal(GetServerToken(), headersObject);
	}
	else if (m_accessTokenProviderCompPtr.IsValid()){
		const QByteArray accessToken = m_accessTokenProviderCompPtr->GetToken(QByteArray());
		const QString authenticationTokenHeaderId(imtbase::s_authenticationTokenHeaderId);
		if (accessToken.isEmpty()){
			headersObject.remove(authenticationTokenHeaderId);
		}
		else{
			headersObject[authenticationTokenHeaderId] = QString(accessToken);
		}
	}

	registerSubscription["headers"] = headersObject;

	QByteArray queryData = QJsonDocument(registerSubscription).toJson(QJsonDocument::Compact);

	imthttp::ConstRequestPtr requestPtr(m_engineCompPtr->CreateRequestForSend(*this, 0, queryData, "").PopInterfacePtr());

	return SendRequestInternal(subscriptionRequest, requestPtr);
}


bool CSubscriptionManagerComp::SubscriptionUnregister(const imtgql::CGqlRequest& subscriptionRequest, const QByteArray& subscriptionId) const
{
	if (!m_engineCompPtr.IsValid()){
		Q_ASSERT(0);

		return false;
	}

	QJsonObject unregisterSubscription;
	unregisterSubscription["id"] = QString(subscriptionId);
	unregisterSubscription["type"] = "stop";
	unregisterSubscription["payload"] = QJsonObject();

	QJsonObject headersObject;
	const imtgql::IGqlContext* contextPtr = subscriptionRequest.GetRequestContext();
	if (contextPtr != nullptr){
		imtgql::IGqlContext::Headers headers = contextPtr->GetHeaders();
		for (const QByteArray& headerId : headers.keys()){
			if (headerId != "accept-encoding"){
				headersObject[headerId] = QString(headers.value(headerId));
			}
		}
	}
	if (IsServerPrincipal(contextPtr)){
		InsertServerPrincipal(GetServerToken(), headersObject);
	}

	unregisterSubscription["headers"] = headersObject;

	QByteArray queryData = QJsonDocument(unregisterSubscription).toJson(QJsonDocument::Compact);

	imthttp::ConstRequestPtr requestPtr(m_engineCompPtr->CreateRequestForSend(*this, 0, queryData, "").PopInterfacePtr());

	return SendRequestInternal(subscriptionRequest, requestPtr);
}


bool CSubscriptionManagerComp::SendRequestInternal(const imtgql::IGqlRequest& request, imthttp::ConstRequestPtr& requestPtr) const
{
	bool retVal = false;
	QByteArray clientId;

	auto requestImplPtr = dynamic_cast<const imtgql::CGqlRequest*>(&request);
	if (requestImplPtr != nullptr){
		clientId = requestImplPtr->GetHeader("clientid");
	}

	if (m_subscriptionSenderCompPtr.IsValid()){
		QByteArray data = requestPtr->GetBody();
		retVal = m_subscriptionSenderCompPtr->SendData(data);
	}
	else if (m_requestManagerCompPtr.IsValid()){
		if (clientId.isEmpty()){
			SendErrorMessage(
				0,
				QStringLiteral("Outbound WebSocket request has empty clientid — cannot route to recipient"),
				"SubscriptionManager");
			return false;
		}
		retVal = m_requestManagerCompPtr->SendRequest(clientId, requestPtr);
		if (!retVal){
			SendErrorMessage(
				0,
				QStringLiteral("No WebSocket sender registered for clientid '%1' (client offline or id mismatch)")
				.arg(clientId),
				"SubscriptionManager");
		}
	}

	return retVal;
}


// reimplemented (icomp::CComponentBase)

void CSubscriptionManagerComp::OnComponentCreated()
{
	BaseClass::OnComponentCreated();

	if (m_requestTimeoutMsAttrPtr.IsValid() && *m_requestTimeoutMsAttrPtr > 0){
		m_requestTimeoutMs = *m_requestTimeoutMsAttrPtr;
	}

	if (m_connectionStatusProviderModelCompPtr.IsValid()){
		m_connectionStatusProviderModelCompPtr->AttachObserver(this);
	}

	if (m_accessTokenProviderModelCompPtr.IsValid()){
		m_accessTokenProviderModelCompPtr->AttachObserver(&m_accessTokenObserver);
	}

	if (m_serverCredentialModelCompPtr.IsValid()){
		m_serverCredentialModelCompPtr->AttachObserver(&m_serverCredentialObserver);
	}
}


void CSubscriptionManagerComp::OnComponentDestroyed()
{
	// Not later, in the destructor of the observer: the references and the subscriptions, which OnUpdate() uses, are gone then. A change that
	// another thread is notifying is waited for
	m_serverCredentialObserver.EnsureModelDetached();
	m_accessTokenObserver.EnsureModelDetached();
	EnsureModelDetached();

	BaseClass::OnComponentDestroyed();
}


QByteArray CSubscriptionManagerComp::GetServerToken() const
{
	return m_serverCredentialCompPtr.IsValid() ? m_serverCredentialCompPtr->GetServerToken() : QByteArray();
}


bool CSubscriptionManagerComp::IsServerPrincipal(const imtgql::IGqlContext* contextPtr) const
{
	if (!*m_forwardUserTokenAttrPtr){
		return true;
	}

	return contextPtr != nullptr && contextPtr->GetPrincipalKind() == imtgql::IGqlContext::PK_SERVICE;
}


void CSubscriptionManagerComp::ScheduleRefusedRetry() const
{
	if (m_isRefusedRetryScheduled.exchange(true)){
		return;
	}

	QMetaObject::invokeMethod(const_cast<CSubscriptionManagerComp*>(this), [this](){
		QTimer::singleShot(std::chrono::seconds{*m_refusedRetryIntervalSecAttrPtr}, const_cast<CSubscriptionManagerComp*>(this), [this](){
			m_isRefusedRetryScheduled = false;

			RetryRefusedSubscriptions();
		});
	}, Qt::QueuedConnection);
}


void CSubscriptionManagerComp::RetryRefusedSubscriptions(const QByteArray& subscriptionId) const
{
	QMutexLocker locker(&m_registeredClientsMutex);
	for (auto it = m_registeredClients.begin(); it != m_registeredClients.end(); ++it){
		if (!subscriptionId.isEmpty() && it.key() != subscriptionId){
			continue;
		}

		if (it->m_status == IGqlSubscriptionClient::SS_REFUSED && !it->m_isRefusedForCredentials){
			it->m_status = IGqlSubscriptionClient::SS_IN_REGISTRATION;
			it->m_isRegistrationSent = SubscriptionRegister(it->m_request, it.key());
		}
	}
}


void CSubscriptionManagerComp::ReregisterSubscriptions() const
{
	QMutexLocker locker(&m_registeredClientsMutex);
	for (auto it = m_registeredClients.begin(); it != m_registeredClients.end(); ++it){
		// Queue both frames while holding the registry lock so a final stop cannot
		// overtake the new start and leave an untracked subscription on the server.
		SubscriptionUnregister(it->m_request, it.key());
		// The new "start" is under way, as in RetryRefusedSubscriptions(): a subscription refused before is known to
		// the server again, and the last client that leaves before the answer stops it (UnregisterSubscription)
		it->m_status = IGqlSubscriptionClient::SS_IN_REGISTRATION;
		it->m_isRegistrationSent = SubscriptionRegister(it->m_request, it.key());
	}
}


// public methods of the embedded class AccessTokenObserver

CSubscriptionManagerComp::AccessTokenObserver::AccessTokenObserver(CSubscriptionManagerComp& parent)
	:m_parent(parent)
{
}


// protected methods of the embedded class AccessTokenObserver

// reimplemented (imod::CSingleModelObserverBase)

void CSubscriptionManagerComp::AccessTokenObserver::OnUpdate(const istd::IChangeable::ChangeSet& /*changeSet*/)
{
	m_parent.ReregisterSubscriptions();
}


// private methods

void CSubscriptionManagerComp::UpdateCustomerSubscriptionStatuses(const QByteArray& subscriptionId, const QString& message) const
{
	QList<std::shared_ptr<ClientRegistration>> clients;
	IGqlSubscriptionClient::SubscriptionStatus status = IGqlSubscriptionClient::SS_UNKNOWN;

	{
		QMutexLocker lock(&m_registeredClientsMutex);
		const auto foundIt = m_registeredClients.constFind(subscriptionId);
		if (foundIt == m_registeredClients.constEnd()){
			return;
		}

		clients = foundIt->m_clients;
		status = foundIt->m_status;
	}

	// Dispatched outside the lock: callbacks run arbitrary code, and holding
	// m_registeredClientsMutex across them would serialise every subscription in the
	// component behind each one. Callers must not hold it across this call.
	for (const auto& registrationPtr : clients){
		QMutexLocker dispatchLocker(&registrationPtr->dispatchMutex);
		if (!registrationPtr->isRegistered || registrationPtr->clientPtr == nullptr){
			continue;
		}

		registrationPtr->clientPtr->OnSubscriptionStatusChanged(subscriptionId, status, message);
	}
}


imthttp::ConstResponsePtr CSubscriptionManagerComp::CreateErrorResponse(const QByteArray& errorMessage, const imthttp::IRequest& request) const
{
	QByteArray requestBody = request.GetBody();
	QJsonDocument document = QJsonDocument::fromJson(requestBody);
	QJsonObject object = document.object();

	const imthttp::IProtocolEngine& engine = request.GetProtocolEngine();

	QString body = QStringLiteral(R"({"id": "%1","type": "error","payload": [ {"message": "%2", "extensions": { "type": "Warning" }} ]})")
		.arg(object["id"].toString())
		.arg(errorMessage);

	QByteArray responseTypeId("text/html; charset=utf-8");
	imthttp::ConstResponsePtr responsePtr(
		engine.CreateResponse(
			request,
			imthttp::IProtocolEngine::SC_OPERATION_NOT_AVAILABLE,
			body.toUtf8(),
			responseTypeId).PopInterfacePtr());

	SendErrorMessage(0, QString(errorMessage));

	return responsePtr;
}


void CSubscriptionManagerComp::CompletePending(const QString& key, const QByteArray& body, bool isError) const
{
	PendingAsync pending;
	{
		QMutexLocker lock(&m_pendingAsyncMutex);
		if (!m_pendingAsync.contains(key)){
			return;
		}
		pending = m_pendingAsync.take(key);
	}

	if (pending.promisePtr->future().isFinished()){
		return;
	}

	auto* responseRawPtr = new imtgql::CGqlResponse(pending.requestPtr);
	responseRawPtr->SetResponseData(body);
	IAsyncGqlClient::GqlResponsePtr responsePtr;
	responsePtr.SetPtr(responseRawPtr);

	// query_data is delivered on the WebSocket socket thread (CWebSocketThread).
	// Completing the promise there could run continuations which re-enter the
	// same socket while m_isProcessingMessage is true. Always hop to this
	// component's thread first.
	//
	// Taking the map entry above is the single atomic terminalization point:
	// a racing FailPending (cancel watcher / timeout) finds no entry and does
	// nothing, so this path must always finish the future. Cancellation may
	// also occur after take() but before this lambda runs, so it re-checks the
	// canceled flag and finishes without a result — otherwise
	// cancel(); waitForFinished() callers would block forever.
	auto deliver = [pending, responsePtr, isError]() mutable {
		if (pending.promisePtr->future().isFinished()){
			return;
		}
		if (pending.promisePtr->isCanceled()){
			pending.promisePtr->finish();
			return;
		}
		// isError: still deliver body (may contain GraphQL errors).
		Q_UNUSED(isError);
		pending.promisePtr->addResult(GqlResult{responsePtr, EC_NONE, QString()});
		pending.promisePtr->finish();
	};

	CSubscriptionManagerComp* self = const_cast<CSubscriptionManagerComp*>(this);
	const bool queued = QMetaObject::invokeMethod(self, deliver, Qt::QueuedConnection);

	if (!queued){
		deliver();
	}
}


void CSubscriptionManagerComp::FailPending(
			const QString& key,
			ErrorCategory category,
			const QString& message) const
{
	PendingAsync pending;
	{
		QMutexLocker lock(&m_pendingAsyncMutex);
		if (!m_pendingAsync.contains(key)){
			return;
		}
		pending = m_pendingAsync.take(key);
	}

	if (pending.promisePtr->future().isFinished()){
		return;
	}

	// Same atomic terminalization as CompletePending: the entry was taken above,
	// so this path must finish the future. Re-check cancellation in the queued
	// lambda so a cancel racing with e.g. a timeout still finishes without a result.
	auto deliver = [pending, category, message]() mutable {
		if (pending.promisePtr->future().isFinished()){
			return;
		}
		const bool cancelled = pending.promisePtr->isCanceled();
		if (!cancelled){
			pending.promisePtr->addResult(GqlResult{GqlResponsePtr(), category, message});
		}
		pending.promisePtr->finish();
	};

	CSubscriptionManagerComp* self = const_cast<CSubscriptionManagerComp*>(this);
	const bool queued = QMetaObject::invokeMethod(self, deliver, Qt::QueuedConnection);

	if (!queued){
		deliver();
	}
}


} // namespace imtclientgql
