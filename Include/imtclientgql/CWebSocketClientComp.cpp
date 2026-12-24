// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtclientgql/CWebSocketClientComp.h>


// Qt includes
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QMessageAuthenticationCode>
#include <QtCore/QUrl>
#include <QtCore/QFile>
#include <QtCore/QThread>
#include <QtCore/QUuid>

#if QT_VERSION >= QT_VERSION_CHECK(6, 4, 0)
#include <QtWebSockets/QWebSocketHandshakeOptions>
#endif

// ACF includes
#include <istd/TDelPtr.h>
#include <iprm/IEnableableParam.h>
#include <iprm/TParamsPtr.h>

// ImtCore includes
#include <imtbase/imtbase.h>
#include <imtclientgql/imtclientgql.h>
#include <imtgql/CGqlResponse.h>
#include <imtgql/CGqlRequest.h>
#include <imthttp/CWebSocketRequest.h>
#include <imthttp/CHttpRequest.h>
#include <imthttp/CHttpResponse.h>



namespace imtclientgql
{


// public methods

CWebSocketClientComp::CWebSocketClientComp()
{
	m_lastSocketError = QAbstractSocket::SocketError::UnknownSocketError;
	m_connectionId = QUuid::createUuid().toByteArray(QUuid::WithoutBraces);
}


// reimplemented (imtclientgql::IGqlClient)

QByteArray CWebSocketClientComp::BuildRequestEnvelope(const GqlRequestPtr& requestPtr, QString& key) const
{
	key = QUuid::createUuid().toString(QUuid::WithoutBraces);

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
			headersObject[headerId] = QString(headers.value(headerId));
		}

		const QByteArray languageId = contextPtr->GetLanguageId();
		if (!languageId.isEmpty()){
			headersObject[imtbase::s_languageIdHeaderId] = QString(languageId);
		}
	}
	dataObject["headers"] = headersObject;

	const QString clientId = GetClientId();
	if (!clientId.isEmpty()){
		dataObject["clientid"] = clientId;
	}

	return QJsonDocument(dataObject).toJson(QJsonDocument::Compact);
}


IGqlClient::GqlResult CWebSocketClientComp::SendRequest(GqlRequestPtr requestPtr, imtbase::IUrlParam* /*urlParamPtr*/) const
{
	if (!requestPtr.IsValid()){
		return {{}, EC_INVALID_REQUEST, QStringLiteral("Request is invalid")};
	}
	QString key;
	QByteArray data = BuildRequestEnvelope(requestPtr, key);

	if (m_webSocket.state() != QAbstractSocket::ConnectedState || m_webSocket.sendTextMessage(data) < 0){
		return {{}, EC_NETWORK, QStringLiteral("WebSocket request could not be sent")};
	}
	NetworkOperation networkOperation(100, this);

	GqlResponsePtr retVal;

	// 300 * 100ms = 30s. The server may legitimately take a few seconds to answer a
	// request that arrives while it is mid-processing another exchange on the same
	// connection (e.g. a deferred server->client sync push queued right after this
	// client's own request) — 10s used to be tight enough to time out under that kind
	// of transient, non-error latency.
	for (int i = 0; i < 300; i++){
		networkOperation.timer.start();
		networkOperation.connectionLoop.exec(QEventLoop::ExcludeUserInputEvents);
		QCoreApplication::processEvents();
		QWriteLocker writeLock(&m_queryDataMapLock);
		if (m_queryDataMap.contains(key)){
			const QueryData queryData = m_queryDataMap.take(key);
			if (queryData.httpStatus >= 400){
				// The same result as over HTTP (see CApiClientComp)
				const QString message = QJsonDocument::fromJson(queryData.body).object()
							.value(QStringLiteral("errors")).toArray().at(0).toObject()
							.value(QStringLiteral("message")).toString();
				const bool isAccessDenied = (queryData.httpStatus == 401) || (queryData.httpStatus == 403);

				return {
							{},
							isAccessDenied ? EC_ACCESS_DENIED : EC_NETWORK,
							message.isEmpty() ? QStringLiteral("HTTP status %1").arg(queryData.httpStatus) : message,
							queryData.httpStatus};
			}

			imtgql::CGqlResponse* responsePtr = new imtgql::CGqlResponse(requestPtr);
			responsePtr->SetResponseData(queryData.body);
			retVal.SetPtr(responsePtr);

			return {retVal, EC_NONE, {}};
		}
	}

	return {{}, EC_TIMEOUT, QStringLiteral("WebSocket request timed out")};
}


bool CWebSocketClientComp::SendRequestNoWait(GqlRequestPtr requestPtr, imtbase::IUrlParam* /*urlParamPtr*/) const
{
	QString key;
	const QByteArray data = BuildRequestEnvelope(requestPtr, key);

	// No NetworkOperation / wait loop: the caller does not need a response, only that the
	// message was handed to the socket - avoids blocking this component's thread for up to
	// SendRequest()'s 30s budget for requests whose result is never actually consumed.
	m_webSocket.sendTextMessage(data);

	return true;
}


// reimplemented (imthttp::ITransport)

bool CWebSocketClientComp::SendData(const QByteArray& data) const
{
	// Keep frames ordered with those queued by callers on other threads.
	QMetaObject::invokeMethod(const_cast<CWebSocketClientComp*>(this), [this, data](){ m_webSocket.sendTextMessage(data); }, Qt::QueuedConnection);

	return true;
}


// reimplemented (imthttp::IResponseDispatcher)

bool CWebSocketClientComp::SendResponse(const QByteArray& /*requestId*/, imthttp::ConstResponsePtr& response) const
{
	QByteArray body = response->GetData();

	const imthttp::CHttpResponse* httpResponsePtr = dynamic_cast<const imthttp::CHttpResponse*>(response.GetPtr());
	if (httpResponsePtr != nullptr && !body.isEmpty()){
		imthttp::IResponse::Headers headers = response->GetHeaders();
		body = QStringLiteral(R"({"type": "query_data","id": "%1","payload": %2})")
				   .arg(headers.value("id"), body).toUtf8();
	}

	return SendData(body);
}


bool CWebSocketClientComp::SendRequest(const QByteArray& /*requestId*/, imthttp::ConstRequestPtr& request) const
{
	QByteArray body = request->GetBody();

	return SendData(body);
}


// reimplemented (imtcom::IConnectionController)

bool CWebSocketClientComp::Connect()
{
	QMetaObject::invokeMethod(this, [this](){ ProcessConnectRequest(); }, Qt::QueuedConnection);

	return true;
}


bool CWebSocketClientComp::Disconnect()
{
	QMetaObject::invokeMethod(this, [this](){ ProcessDisconnectRequest(); }, Qt::QueuedConnection);

	return true;
}


// protected methods

QByteArray CWebSocketClientComp::Sign(const QByteArray& message, const QByteArray& key) const
{
	if (!key.isEmpty()){
		return QMessageAuthenticationCode::hash(message, key, QCryptographicHash::Sha256);
	}

	return QCryptographicHash::hash(message, QCryptographicHash::Sha256);
}


// reimplemented (imod::CMultiModelDispatcherBase)

void CWebSocketClientComp::OnModelChanged(int /*modelId*/, const istd::IChangeable::ChangeSet& /*changeSet*/)
{
	// The connection is changed in the thread of the component: the settings can be loaded in another thread
	QMetaObject::invokeMethod(this, [this](){ ProcessSettingsChanged(); }, Qt::AutoConnection);
}


void CWebSocketClientComp::Shutdown()
{
	SetState(ST_SHUTDOWN);

	m_refreshTimer.stop();
	m_silenceTimer.stop();

	m_webSocket.disconnect();
	m_webSocket.close();

	BaseClass2::UnregisterAllModels();
}


// reimplemented (icomp::CComponentBase)

void CWebSocketClientComp::OnComponentCreated()
{
	BaseClass::OnComponentCreated();

	connect(&m_webSocket, &QWebSocket::connected, this, &CWebSocketClientComp::OnWebSocketConnected, Qt::QueuedConnection);
	connect(&m_webSocket, &QWebSocket::disconnected, this, &CWebSocketClientComp::OnWebSocketDisconnected, Qt::QueuedConnection);
	connect(&m_webSocket, &QWebSocket::textMessageReceived, this, &CWebSocketClientComp::OnWebSocketTextMessageReceived);
	connect(&m_webSocket, &QWebSocket::binaryMessageReceived, this, &CWebSocketClientComp::OnWebSocketBinaryMessageReceived);
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
	connect(&m_webSocket, &QWebSocket::errorOccurred, this, &CWebSocketClientComp::OnWebSocketError);
#else
	connect(&m_webSocket, qOverload<QAbstractSocket::SocketError>(&QWebSocket::error), this, &CWebSocketClientComp::OnWebSocketError);
#endif
	connect(&m_webSocket, &QWebSocket::sslErrors, this, &CWebSocketClientComp::OnSslErrors);

	connect(&m_refreshTimer, &QTimer::timeout, this, &CWebSocketClientComp::OnTimeout);

	Q_ASSERT(QCoreApplication::instance() != nullptr);
	connect(QCoreApplication::instance(), &QCoreApplication::aboutToQuit, this, &CWebSocketClientComp::Shutdown);

	m_refreshTimer.setSingleShot(true);
	m_refreshTimer.setInterval(4000);

	connect(&m_silenceTimer, &QTimer::timeout, this, &CWebSocketClientComp::OnSilenceTimeout);
	m_silenceTimer.setSingleShot(true);
	m_silenceTimer.setInterval(qMax(0, *m_silenceTimeoutAttrPtr) * 1000);

	// A prefixed client-ID is a setting of the installation: it is not invented here
	const bool isPrefixed = m_clientIdAttrPtr.IsValid() && !QByteArray(*m_clientIdAttrPtr).isEmpty();
	if (m_clientIdCompPtr.IsValid() && !isPrefixed){
		QString clientId = m_clientIdCompPtr->GetText();
		if (clientId.isEmpty()){
			clientId = QUuid::createUuid().toString(QUuid::WithoutBraces).toUtf8();
			m_clientIdCompPtr->SetText(clientId);
		}
	}

	if (m_sslConfigurationModelCompPtr.IsValid() && m_sslConfigurationManagerCompPtr.IsValid()){
		BaseClass2::RegisterModel(m_sslConfigurationModelCompPtr.GetPtr(), MI_SSL_CONFIGURATION);
	}

	if (m_serverConnectionModelCompPtr.IsValid()){
		BaseClass2::RegisterModel(m_serverConnectionModelCompPtr.GetPtr(), MI_SERVER_CONNECTION);
	}

	// Registering the models above notifies while idle, which is a no-op
	if (m_connectOnCreateAttrPtr.IsValid() && *m_connectOnCreateAttrPtr){
		OpenConnection();
	}
}


void CWebSocketClientComp::OnComponentDestroyed()
{
	Q_ASSERT(m_state == ST_SHUTDOWN);

	BaseClass::OnComponentDestroyed();
}


// private methods

void CWebSocketClientComp::OnTimeout()
{
	if (m_state == ST_WAITING_RETRY){
		OpenConnection();
	}
}


void CWebSocketClientComp::OnSilenceTimeout()
{
	if (m_state != ST_CONNECTED){
		return;
	}

	SendWarningMessage(0, QStringLiteral("No message from the WebSocket server for %1 s, the connection is reopened").arg(m_silenceTimer.interval() / 1000), "CWebSocketClientComp");

	// The disconnected() handler sets the status, schedules the reconnect and the subscriptions register again on it
	m_webSocket.abort();
}


void CWebSocketClientComp::RestartSilenceTimer()
{
	if (m_state == ST_CONNECTED && m_silenceTimer.interval() > 0){
		m_silenceTimer.start();
	}
}


void CWebSocketClientComp::OnWebSocketConnected()
{
	// The signal is queued: the socket may have been aborted or closed in the meantime.
	// A peer close keeps ST_CONNECTING; the queued disconnected() handles it.
	if (m_state != ST_CONNECTING || m_webSocket.state() != QAbstractSocket::ConnectedState){
		return;
	}

	SetState(ST_CONNECTED);
	m_isRetrying = false;
	RestartSilenceTimer();
	m_connectionId = QUuid::createUuid().toByteArray(QUuid::WithoutBraces);

	SendInfoMessage(0, "WebSocket connected", "CWebSocketClientComp");

	const QString clientId = GetClientId();

	QString body = "{ \"type\": \"connection_init\" %1}";
	if (clientId.isEmpty()){
		body = body.arg("");
	}
	else{
		body = body.arg(", \"clientid\": \"" + clientId + "\"");
	}

	m_webSocket.sendTextMessage(body);
	m_connectionStatusProvider.SetConnectionStatus(imtcom::IConnectionStatusProvider::CS_CONNECTED);
}


void CWebSocketClientComp::OnWebSocketDisconnected()
{
	if (m_state != ST_CONNECTING){
		SendInfoMessage(0, "WebSocket disconnected", "CWebSocketClientComp");
	}
	else if (!m_isRetrying){
		SendInfoMessage(0, QStringLiteral("WebSocket server is unavailable, retrying every %1 s").arg(m_refreshTimer.interval() / 1000), "CWebSocketClientComp");
		m_isRetrying = true;
	}

	m_silenceTimer.stop();
	m_connectionStatusProvider.SetConnectionStatus(imtcom::IConnectionStatusProvider::CS_DISCONNECTED);
	m_startQueries.Reset();

	switch (m_state){
	case ST_CONNECTING:
	case ST_CONNECTED:
		SetState(ST_WAITING_RETRY);
		m_refreshTimer.start();
		break;

	case ST_RECONNECTING:
		OpenConnection();
		break;

	case ST_DISCONNECTING:
		SetState(ST_IDLE);
		break;

	case ST_IDLE:
	case ST_WAITING_RETRY:
	case ST_SHUTDOWN:
		break;
	}
}


void CWebSocketClientComp::OnWebSocketError(QAbstractSocket::SocketError error)
{
	if (m_lastSocketError != error){
		QString errorText = m_webSocket.errorString();

		SendErrorMessage(0, errorText, "CWebSocketClientComp");

		m_lastSocketError = error;
	}
}


void CWebSocketClientComp::OnSslErrors(const QList<QSslError>& sslErrors)
{
	// A retry meets the same errors again
	if (!m_isRetrying){
		for (const QSslError& error : sslErrors){
			SendErrorMessage(0, QStringLiteral("SSL client error: %1").arg(error.errorString()));
		}
	}

	m_webSocket.ignoreSslErrors(sslErrors);
}


void CWebSocketClientComp::OnWebSocketTextMessageReceived(const QString& message)
{
	RestartSilenceTimer();

	QWebSocket* webSocketPtr = dynamic_cast<QWebSocket*>(sender());
	if (webSocketPtr == nullptr){
		return;
	}

	if (!m_protocolEngineCompPtr.IsValid()){
		return;
	}

	istd::TDelPtr<imthttp::CWebSocketRequest> webSocketRequest(new imthttp::CWebSocketRequest(*m_protocolEngineCompPtr.GetPtr()));
	webSocketRequest->SetBody(message.toUtf8());
	webSocketRequest->SetConnectionId(m_connectionId);

	imthttp::ConstResponsePtr responsePtr;
	imthttp::CWebSocketRequest::MethodType methodType = webSocketRequest->GetMethodType();

	if (methodType != imthttp::CWebSocketRequest::MT_KEEP_ALIVE && methodType != imthttp::CWebSocketRequest::MT_KEEP_ALIVE_ACK){
		SendVerboseMessage(message, "OnWebSocketTextMessageReceived");
	}
	if (
			methodType == imthttp::CWebSocketRequest::MT_CONNECTION_ACK ||
			methodType == imthttp::CWebSocketRequest::MT_KEEP_ALIVE ||
			methodType == imthttp::CWebSocketRequest::MT_KEEP_ALIVE_ACK
			){
	}
	else if (methodType == imthttp::CWebSocketRequest::MT_QUERY_DATA){
		// Envelope is {"type":"query_data","id":"...","payload":{...GQL JSON...}}.
		// Callers of SendRequest expect the GraphQL body only.
		QueryData queryData;
		QByteArray& gqlBody = queryData.body;
		gqlBody = webSocketRequest->GetBody();
		{
			const QJsonDocument envelope = QJsonDocument::fromJson(gqlBody);
			if (envelope.isObject()){
				queryData.httpStatus = envelope.object().value(QStringLiteral("status")).toInt();
				const QJsonValue payloadVal = envelope.object().value(QStringLiteral("payload"));
				if (payloadVal.isObject()){
					gqlBody = QJsonDocument(payloadVal.toObject()).toJson(QJsonDocument::Compact);
				}
				else if (payloadVal.isString()){
					gqlBody = payloadVal.toString().toUtf8();
				}
			}
		}
		QWriteLocker writeLock(&m_queryDataMapLock);
		m_queryDataMap.insert(webSocketRequest->GetRequestId(), queryData);
		writeLock.unlock();

		emit EmitQueryDataReceived(1);
	}
	else if (	methodType == imthttp::CWebSocketRequest::MT_ERROR ||
				methodType == imthttp::CWebSocketRequest::MT_START_ACK ||
				methodType == imthttp::CWebSocketRequest::MT_START ||
				methodType == imthttp::CWebSocketRequest::MT_DATA){
		responsePtr = m_clientRequestHandlerCompPtr->ProcessRequest(*webSocketRequest);
		if (methodType == imthttp::CWebSocketRequest::MT_START){
			m_startQueries.PushBack(webSocketRequest.PopPtr());
		}
	}
	else{
		if (methodType == imthttp::CWebSocketRequest::MT_QUERY && m_httpProtocolEngineCompPtr.IsValid() && m_serverRequestHandlerCompPtr.IsValid()){
			imthttp::IRequestUniquePtr requestPtr = m_httpProtocolEngineCompPtr->CreateRequest(*m_serverRequestHandlerCompPtr);
			imthttp::CHttpRequest* newHttpRequestPtr = dynamic_cast<imthttp::CHttpRequest*>(requestPtr.GetPtr());
			if (newHttpRequestPtr != nullptr){
				QByteArray clientId = webSocketRequest->GetClientId();

				QJsonDocument document = QJsonDocument::fromJson(message.toUtf8());
				QJsonObject object = document.object();
				QByteArray body = object.value("payload").toObject().value("data").toString().toUtf8();
				QJsonObject headers = object.value("headers").toObject();
				for (QString& key: headers.keys()){
					newHttpRequestPtr->SetHeader(key.toUtf8().toLower(), headers.value(key).toString().toUtf8());
				}
				newHttpRequestPtr->SetHeader("id", webSocketRequest->GetRequestId());
				newHttpRequestPtr->SetBody(body);
				newHttpRequestPtr->SetConnectionId(m_connectionId);
				newHttpRequestPtr->SetMethodType(imthttp::CHttpRequest::MT_POST);
				newHttpRequestPtr->SetCommandId("/" + *m_productId + "/graphql");

				responsePtr = m_serverRequestHandlerCompPtr->ProcessRequest(*requestPtr.PopInterfacePtr());
			}
		}
	}

	if (responsePtr.IsValid()){
		QByteArray data = responsePtr->GetData();
		// Server CSubscriptionManagerComp sends type=query with a correlation id and waits
		// for type=query_data. Reply with the same envelope (same as SendResponse path).
		if (methodType == imthttp::CWebSocketRequest::MT_QUERY){
			const QByteArray queryRequestId = webSocketRequest->GetRequestId();
			if (!queryRequestId.isEmpty()){
				const QByteArray payload = data.isEmpty() ? QByteArrayLiteral("{}") : data;
				data = QByteArrayLiteral("{\"type\":\"query_data\",\"id\":\"")
							+ queryRequestId
							+ QByteArrayLiteral("\",\"payload\":")
							+ payload
							+ QByteArrayLiteral("}");
			}
		}
		webSocketPtr->sendTextMessage(data);
	}
}


void CWebSocketClientComp::OnWebSocketBinaryMessageReceived(const QByteArray& /*message*/)
{
	RestartSilenceTimer();
}


QString CWebSocketClientComp::GetClientId() const
{
	const QString attributeClientId = m_clientIdAttrPtr.IsValid() ? QString::fromUtf8(*m_clientIdAttrPtr) : QString();
	if (!m_clientIdCompPtr.IsValid()){
		return attributeClientId;
	}

	if (attributeClientId.isEmpty()){
		return m_clientIdCompPtr->GetText();
	}

	// The installation of a product: the same name the remote server gave it when it enrolled
	return attributeClientId + '-' + QString::fromUtf8(GetInstallationClientId(m_clientIdCompPtr->GetText()));
}


void CWebSocketClientComp::EnsureWebSocketConnection()
{
	QString login;
	if (m_serverLoginAttrPtr.IsValid()){
		login = *m_serverLoginAttrPtr;
	}

	if (m_webSocketServerLoginCompPtr.IsValid()){
		login = m_webSocketServerLoginCompPtr->GetText();
	}

	QString password;
	if (m_serverPasswordAttrPtr.IsValid()){
		password = *m_serverPasswordAttrPtr;
	}

	if (m_webSocketServerPasswordCompPtr.IsValid()){
		password = m_webSocketServerPasswordCompPtr->GetText();
	}

	QString host;
	QString path;
	int port = 0;

	if (m_serverConnectionCompPtr.IsValid()){
		QUrl url;
		if (m_serverConnectionCompPtr->GetUrl(imtcom::IServerConnectionInterface::PT_WEBSOCKET, url)){
			host = url.host();
			port = url.port();
			path = url.path();
		}
	}

	QJsonObject authorization;

	authorization["host"] = host;
	authorization["port"] = QString::number(port);
	authorization["login"] = login;
	authorization["password"] = password;

	QByteArray authHeader = QJsonDocument(authorization).toJson(QJsonDocument::Compact);

	QUrl url;
	url.setHost(host);
	url.setPath(path);
	url.setQuery("header=" + authHeader.toBase64() + "&payload=e30=");
	url.setScheme("ws");
	url.setPort(port);

	if (m_sslConfigurationCompPtr.IsValid() && m_sslConfigurationManagerCompPtr.IsValid()){
		QSslConfiguration sslConfiguration;
		iprm::TParamsPtr<iprm::IEnableableParam> sslEnableParamPtr(
					m_sslConfigurationCompPtr.GetPtr(),
					imtcom::ISslConfigurationManager::ParamKeys::s_enableSslModeParamKey);
		if (sslEnableParamPtr.IsValid() && sslEnableParamPtr->IsEnabled()){
			if (m_sslConfigurationManagerCompPtr->CreateSslConfiguration(*m_sslConfigurationCompPtr, sslConfiguration)){
				url.setScheme("wss");
				m_webSocket.setSslConfiguration(sslConfiguration);
			}
		}
		else{
			m_webSocket.setSslConfiguration(QSslConfiguration());
		}
	}

	if (!m_isRetrying){
		SendInfoMessage(0, QStringLiteral("Try connect to the WebSocket-server: Host: %1; Port: %2, Protocol: %3").arg(url.host(), QString::number(url.port()), url.scheme()));
	}

#if QT_VERSION >= QT_VERSION_CHECK(6,4,0)
	QWebSocketHandshakeOptions handshakeOptions;
	if (m_subprotocolListCompPtr.IsValid()){
		QStringList protocols;

		int count = m_subprotocolListCompPtr->GetOptionsCount();
		for (int i = 0; i < count; i++){
			protocols << m_subprotocolListCompPtr->GetOptionId(i);
		}

		handshakeOptions.setSubprotocols(protocols);
	}
	m_webSocket.open(url, handshakeOptions);
#else
	m_webSocket.open(url);
#endif
}


void CWebSocketClientComp::SetState(State state)
{
	Q_ASSERT(QThread::currentThread() == thread());

	m_state = state;
}


CWebSocketClientComp::SConnectionSettings CWebSocketClientComp::GetConnectionSettings() const
{
	SConnectionSettings retVal;

	if (m_serverConnectionCompPtr.IsValid()){
		m_serverConnectionCompPtr->GetUrl(imtcom::IServerConnectionInterface::PT_WEBSOCKET, retVal.url);
	}

	if (m_sslConfigurationCompPtr.IsValid() && m_sslConfigurationManagerCompPtr.IsValid()){
		iprm::TParamsPtr<iprm::IEnableableParam> sslEnableParamPtr(
					m_sslConfigurationCompPtr.GetPtr(),
					imtcom::ISslConfigurationManager::ParamKeys::s_enableSslModeParamKey);

		retVal.isSecure = sslEnableParamPtr.IsValid() && sslEnableParamPtr->IsEnabled();
		if (retVal.isSecure){
			m_sslConfigurationManagerCompPtr->CreateSslConfiguration(*m_sslConfigurationCompPtr, retVal.sslConfiguration);
		}
	}

	return retVal;
}


void CWebSocketClientComp::OpenConnection()
{
	SetState(ST_CONNECTING);

	m_connectionSettings = GetConnectionSettings();

	EnsureWebSocketConnection();

	// open() rejects an invalid URL synchronously and emits no disconnected()
	if (m_webSocket.state() == QAbstractSocket::UnconnectedState){
		if (!m_isRetrying){
			SendErrorMessage(0, QStringLiteral("The address of the WebSocket server is not valid, retrying every %1 s").arg(m_refreshTimer.interval() / 1000), "CWebSocketClientComp");
		}
		m_isRetrying = true;
		SetState(ST_WAITING_RETRY);
		m_refreshTimer.start();
	}
}


void CWebSocketClientComp::ProcessConnectRequest()
{
	switch (m_state){
	case ST_IDLE:
		OpenConnection();
		break;

	case ST_WAITING_RETRY:
		m_refreshTimer.stop();
		OpenConnection();
		break;

	case ST_DISCONNECTING:
		// Still closing: OnWebSocketDisconnected() opens the new connection
		SetState(ST_RECONNECTING);
		break;

	case ST_CONNECTING:
	case ST_CONNECTED:
	case ST_RECONNECTING:
	case ST_SHUTDOWN:
		break;
	}
}


void CWebSocketClientComp::ProcessDisconnectRequest()
{
	// The next connection reports its first attempt again
	m_isRetrying = false;

	switch (m_state){
	case ST_CONNECTING:
		SetState(ST_DISCONNECTING);
		m_webSocket.abort();
		break;

	case ST_CONNECTED:
		SetState(ST_DISCONNECTING);
		m_webSocket.close();
		break;

	case ST_WAITING_RETRY:
		m_refreshTimer.stop();
		SetState(ST_IDLE);
		break;

	case ST_RECONNECTING:
		// Already aborted: OnWebSocketDisconnected() makes it idle
		SetState(ST_DISCONNECTING);
		break;

	case ST_IDLE:
	case ST_DISCONNECTING:
	case ST_SHUTDOWN:
		break;
	}
}


void CWebSocketClientComp::ProcessSettingsChanged()
{
	Q_ASSERT(QThread::currentThread() == thread());

	if (GetConnectionSettings() == m_connectionSettings){
		return;
	}

	// A new server deserves its own first attempt in the log
	m_isRetrying = false;

	switch (m_state){
	case ST_CONNECTING:
	case ST_CONNECTED:
		// OnWebSocketDisconnected() will open new connection
		SetState(ST_RECONNECTING);
		m_webSocket.abort();
		break;

	case ST_WAITING_RETRY:
		m_refreshTimer.stop();
		OpenConnection();
		break;

	case ST_IDLE:
	case ST_RECONNECTING:
	case ST_DISCONNECTING:
		// The next connection picks the settings up
		break;

	case ST_SHUTDOWN:
		break;
	}
}


// public methods of the embedded class NetworkOperation

CWebSocketClientComp::NetworkOperation::NetworkOperation(int timeout, const CWebSocketClientComp* parent)
{
	Q_ASSERT(parent != nullptr);

	timerFlag = false;

	// If the network reply is finished, the internal event loop will be finished:
	connect(parent, &CWebSocketClientComp::EmitQueryDataReceived, &connectionLoop, &QEventLoop::exit);

	// If the application will be finished, the internal event loop will be also finished:
	connect(QCoreApplication::instance(), &QCoreApplication::aboutToQuit, &connectionLoop, &QEventLoop::quit);

	// If a timeout for the request was defined, start the timer:
	if (timeout > 0){
		timer.setSingleShot(true);

		// If the timer is running out, the internal event loop will be finished:
		connect(&timer, &QTimer::timeout, &connectionLoop, &QEventLoop::quit);

		timer.start(timeout);
	}
}


CWebSocketClientComp::NetworkOperation::~NetworkOperation()
{
	timer.stop();
}


// public methods of embedded class ConnectionStatusProvider

CWebSocketClientComp::ConnectionStatusProvider::ConnectionStatusProvider()
	:m_connectionStatus(CS_UNKNOWN)
{
}


void CWebSocketClientComp::ConnectionStatusProvider::SetConnectionStatus(ConnectionStatus status)
{
	if (m_connectionStatus != status){
		istd::IChangeable::ChangeSet changeSet(status == CS_CONNECTED ? CF_CONNECTED : CF_DISCONNECTED);
		istd::CChangeNotifier notifier(this, &changeSet);

		m_connectionStatus = status;
	}
}


// reimplemented (imtcom::IConnectionStatusProvider)

imtcom::IConnectionStatusProvider::ConnectionStatus CWebSocketClientComp::ConnectionStatusProvider::GetConnectionStatus() const
{
	return m_connectionStatus;
}


} // namespace imtclientgql
