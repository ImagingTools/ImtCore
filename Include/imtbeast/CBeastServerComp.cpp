// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtbeast/CBeastServerComp.h>


// Qt includes
#include <QtCore/QCoreApplication>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtNetwork/QSslCertificate>
#include <QtNetwork/QSslKey>

// ACF includes
#include <iprm/IEnableableParam.h>
#include <iprm/TParamsPtr.h>
#include <istd/CChangeNotifier.h>

// ImtCore includes
#include <imtcom/CRequestSender.h>
#include <imtbeast/CWebSocketSession.h>


namespace imtbeast
{


// private class CBeastServerComp::CNetworkHandler

/**
	The network calls this object, not the component: while the component is destroyed, a virtual call of it gets a wrong this (MSVC).
*/
class CBeastServerComp::CNetworkHandler: public INetworkHandler
{
public:
	explicit CNetworkHandler(CBeastServerComp& server)
		:m_server(server)
	{
	}

	// reimplemented (INetworkHandler)
	WebSocketSessionPtr OpenWebSocket(ConnectionId connectionId, const WebSocketHandshake& handshake) override
	{
		if (m_server.m_isDestroying || !m_server.m_webSocketProtocolEngineCompPtr.IsValid() || !m_server.m_webSocketRequestHandlerCompPtr.IsValid()){
			return {};
		}

		return std::make_shared<CWebSocketSession>(m_server, connectionId, handshake);
	}

	imthttp::IRequestUniquePtr CreateHttpRequest() override
	{
		if (!m_server.m_httpProtocolEngineCompPtr.IsValid() || !m_server.m_httpRequestHandlerCompPtr.IsValid()){
			return {};
		}

		return m_server.m_httpProtocolEngineCompPtr->CreateRequest(*m_server.m_httpRequestHandlerCompPtr.GetPtr());
	}

	void ProcessHttpRequest(imthttp::IRequestUniquePtr&& requestPtr) override
	{
		m_server.PassRequest(*m_server.m_httpRequestHandlerCompPtr.GetPtr(), std::move(requestPtr));
	}

private:
	CBeastServerComp& m_server;
};


// public methods

CBeastServerComp::CBeastServerComp()
{
}


CBeastServerComp::~CBeastServerComp()
{
}


int CBeastServerComp::GetConnectionCount() const
{
	return m_networkPtr ? m_networkPtr->GetConnectionCount() : 0;
}


// reimplemented (imthttp::IResponseDispatcher)

bool CBeastServerComp::SendResponse(const QByteArray& requestId, imthttp::ConstResponsePtr& response) const
{
	if (!response.IsValid() || !m_networkPtr){
		return false;
	}

	Route route;
	{
		QReadLocker locker(&m_routesLock);

		route = m_routes.value(requestId);
	}

	if (route.connectionId == 0){
		return m_networkPtr->SendResponse(requestId, response);
	}

	if (route.queryId.isEmpty()){
		return m_networkPtr->Send(route.connectionId, response->GetData());
	}

	{
		QWriteLocker locker(&m_routesLock);

		if (m_routes.remove(requestId) == 0){
			// Answered by another thread meanwhile
			return false;
		}

		const auto found = m_connectionRoutes.find(route.connectionId);
		if (found != m_connectionRoutes.end()){
			found->remove(requestId);
		}
	}

	return m_networkPtr->Send(route.connectionId, CreateQueryDataMessage(route.queryId, *response));
}


bool CBeastServerComp::SendRequest(const QByteArray& requestId, imthttp::ConstRequestPtr& request) const
{
	if (!request.IsValid() || !m_networkPtr){
		return false;
	}

	Route route;
	{
		QReadLocker locker(&m_routesLock);

		route = m_routes.value(requestId);
	}

	return (route.connectionId != 0) && m_networkPtr->Send(route.connectionId, request->GetBody());
}


// reimplemented (imtcom::IConnectionStatusProvider)

imtcom::IConnectionStatusProvider::ConnectionStatus CBeastServerComp::GetConnectionStatus() const
{
	return imtcom::IConnectionStatusProvider::CS_UNKNOWN;
}


// reimplemented (imtcom::IServer)

bool CBeastServerComp::StartServer()
{
	m_isStartRequested = true;

	return ApplyConnectionSettings(true);
}


bool CBeastServerComp::StopServer()
{
	m_isStartRequested = false;

	StopListening();

	return true;
}


imtcom::IServer::ServerStatus CBeastServerComp::GetServerStatus() const
{
	return (m_networkPtr && m_networkPtr->IsListening(CNetworkServer::PR_MAIN)) ? SS_LISTENING : SS_NOT_STARTED;
}


// protected methods

// reimplemented (imod::CMultiModelDispatcherBase)

void CBeastServerComp::OnModelChanged(int /*modelId*/, const istd::IChangeable::ChangeSet& /*changeSet*/)
{
	if (!m_isInitialized){
		return;
	}

	// The settings can be changed in the thread of a request
	QMetaObject::invokeMethod(this, [this](){
		// Checked when the queued call runs: the server can be stopped meanwhile
		if (m_isStartRequested){
			ApplyConnectionSettings(false);
		}
	}, Qt::AutoConnection);
}


// reimplemented (ibase::TRuntimeStatusHanderCompWrap)

void CBeastServerComp::OnSystemShutdown()
{
	BaseClass2::UnregisterAllModels();
}


// reimplemented (icomp::CComponentBase)

void CBeastServerComp::OnComponentCreated()
{
	BaseClass::OnComponentCreated();

	// Before the first request to another server is made by a thread of a pool, see imthttp::CWorkerManagerComp
	imtcom::CRequestSender::InitializeNetworkBackend();

	// The threads are kept: the requests to other servers have objects for each thread
	m_messagePool.setMaxThreadCount(GetMessageThreads());
	m_messagePool.setExpiryTimeout(-1);

	m_networkHandlerPtr = std::make_unique<CNetworkHandler>(*this);
	NetworkSettings settings = GetNetworkSettings();
	if (m_subprotocolListCompPtr.IsValid()){
		for (int index = 0; index < m_subprotocolListCompPtr->GetOptionsCount(); ++index){
			settings.webSocketSubprotocols.append(QString::fromUtf8(m_subprotocolListCompPtr->GetOptionId(index)));
		}
	}

	m_networkPtr = std::make_unique<CNetworkServer>(*m_networkHandlerPtr, settings);

	if (m_sslConfigurationModelCompPtr.IsValid() && m_sslConfigurationManagerCompPtr.IsValid()){
		BaseClass2::RegisterModel(m_sslConfigurationModelCompPtr.GetPtr(), MI_SSL_CONFIGURATION);
	}

	if (m_serverInterfaceModelCompPtr.IsValid()){
		BaseClass2::RegisterModel(m_serverInterfaceModelCompPtr.GetPtr(), MI_SERVER_CONNECTION);
	}

	if (*m_startServerOnCreateAttrPtr){
		m_isStartRequested = true;

		ApplyConnectionSettings(true);
	}

	m_isInitialized = true;

	// Queued: the handlers use components that are created after this one. Created with the first request instead, in a thread of a pool,
	// they could wait for this thread
	QMetaObject::invokeMethod(this, [this](){ CreateRequestHandlers(); }, Qt::QueuedConnection);
}


void CBeastServerComp::OnComponentDestroyed()
{
	// First: a notification from another thread does not start the server again
	BaseClass2::UnregisterAllModels();

	m_isStartRequested = false;
	m_isDestroying = true;

	if (m_networkPtr){
		// All connections are closed after this. The sessions release their subscriptions while the component has its references
		m_networkPtr->Stop();
		m_messagePool.waitForDone();

		// The requests that wait for their handler use the protocol engine
		QCoreApplication::removePostedEvents(this, QEvent::MetaCall);
	}

	BaseClass::OnComponentDestroyed();
}


// private methods

void CBeastServerComp::CreateRequestHandlers()
{
	if (m_isDestroying){
		return;
	}

	m_httpProtocolEngineCompPtr.GetPtr();
	m_httpRequestHandlerCompPtr.GetPtr();
	m_webSocketProtocolEngineCompPtr.GetPtr();
	m_webSocketRequestHandlerCompPtr.GetPtr();
	m_webSocketClientHandlerCompPtr.GetPtr();

	// Not before the components of the application are created: their creation is one call of the main thread, this one comes after it
	m_networkPtr->StartAccepting();
}


bool CBeastServerComp::ApplyConnectionSettings(bool isForced)
{
	if (!m_networkPtr || !m_serverInterfaceCompPtr.IsValid()){
		return false;
	}

	bool isSecure = false;
	if (!ApplyEncryption(isSecure)){
		// The server that is asked to be secure must not work without the encryption: the clients would send the data as plain text
		StopListening();

		return false;
	}

	const QHostAddress address = GetListenAddress(isSecure);
	const int mainPort = m_serverInterfaceCompPtr->GetPort(imtcom::IServerConnectionInterface::PT_HTTP);
	const int webSocketPort = m_serverInterfaceCompPtr->GetPort(imtcom::IServerConnectionInterface::PT_WEBSOCKET);
	const bool isWebSocketPortUsed = (webSocketPort > 0) && (webSocketPort != mainPort);
	if (!isWebSocketPortUsed || (m_networkPtr->GetPort(CNetworkServer::PR_WEBSOCKET) == mainPort)){
		// First: the main port can take its number
		m_networkPtr->StopListening(CNetworkServer::PR_WEBSOCKET);
		m_requestedPorts[CNetworkServer::PR_WEBSOCKET] = RequestedPort();
	}

	bool retVal = ApplyPort(CNetworkServer::PR_MAIN, address, mainPort, isForced);
	if (isWebSocketPortUsed){
		retVal = ApplyPort(CNetworkServer::PR_WEBSOCKET, address, webSocketPort, isForced) && retVal;
	}

	return retVal;
}


bool CBeastServerComp::ApplyPort(CNetworkServer::PortRole role, const QHostAddress& address, int port, bool isForced)
{
	RequestedPort& requestedPort = m_requestedPorts[role];
	const bool isSameRequested = (port == requestedPort.port) && (address == requestedPort.address);
	// The port 0 is any free one
	if (isSameRequested && m_networkPtr->IsListening(role) && ((port == 0) || (m_networkPtr->GetPort(role) == port))){
		return true;
	}

	if (isSameRequested && !isForced){
		// The settings are loaded again unchanged. A port that could not be listened on is tried again only when it is changed
		return false;
	}

	if ((port < 0) || (port > 65535)){
		SendErrorMessage(0, QStringLiteral("The server for HTTP and WebSocket has no valid port to listen on: %1").arg(port));

		return false;
	}

	const quint16 previousPort = m_networkPtr->GetPort(role);
	if (previousPort == port){
		// The same port with another address
		m_networkPtr->StopListening(role);
	}

	requestedPort.port = port;
	requestedPort.address = address;

	QString errorMessage;
	if (!m_networkPtr->Listen(role, address, quint16(port), errorMessage)){
		SendErrorMessage(0, QStringLiteral("The server for HTTP and WebSocket could not be started on port %1. Error: %2").arg(port).arg(errorMessage));
		if (m_networkPtr->IsListening(role)){
			SendErrorMessage(0, QStringLiteral("The server for HTTP and WebSocket stays on port %1").arg(previousPort));
		}

		return false;
	}

	SendInfoMessage(0, QStringLiteral("The server for HTTP and WebSocket successfully started on port %1").arg(m_networkPtr->GetPort(role)));

	return true;
}


void CBeastServerComp::StopListening()
{
	if (m_networkPtr){
		m_networkPtr->StopListening(CNetworkServer::PR_MAIN);
		m_networkPtr->StopListening(CNetworkServer::PR_WEBSOCKET);
	}
}


bool CBeastServerComp::ApplyEncryption(bool& isSecure)
{
	iprm::TParamsPtr<iprm::IEnableableParam> sslEnableParamPtr(m_sslConfigurationCompPtr.GetPtr(), imtcom::ISslConfigurationManager::ParamKeys::s_enableSslModeParamKey);

	isSecure = sslEnableParamPtr.IsValid() && sslEnableParamPtr->IsEnabled();

	QSslConfiguration configuration;
	if (isSecure){
		if (!m_sslConfigurationManagerCompPtr.IsValid() || !m_sslConfigurationManagerCompPtr->CreateSslConfiguration(*m_sslConfigurationCompPtr, configuration)){
			SendErrorMessage(0, QStringLiteral("Could not enable secure connection (SSL), the server for HTTP and WebSocket is not started"));
			m_isEncryptionApplied = false;

			return false;
		}
	}

	if (m_isEncryptionApplied && (m_isSecure == isSecure) && (m_sslConfiguration == configuration)){
		return true;
	}

	TlsSettings settings;
	QString errorMessage;
	if (isSecure && !CreateTlsSettings(configuration, settings)){
		errorMessage = QStringLiteral("The certificate or the private key is missing");
	}

	if (!errorMessage.isEmpty() || !m_networkPtr->SetTls(isSecure ? &settings : nullptr, errorMessage)){
		SendErrorMessage(0, QStringLiteral("Could not enable secure connection (SSL), the server for HTTP and WebSocket is not started. Error: %1").arg(errorMessage));
		m_isEncryptionApplied = false;

		return false;
	}

	m_isEncryptionApplied = true;
	m_isSecure = isSecure;
	m_sslConfiguration = configuration;

	return true;
}


QHostAddress CBeastServerComp::GetListenAddress(bool isSecure) const
{
	const bool allowUnencryptedRemote = !m_allowUnencryptedRemoteConnectionsAttrPtr.IsValid() || *m_allowUnencryptedRemoteConnectionsAttrPtr;
	if (isSecure || allowUnencryptedRemote){
		return QHostAddress(QHostAddress::Any);
	}

	SendWarningMessage(0, QStringLiteral("The server for HTTP and WebSocket has no secure connection (SSL): it accepts connections from the local host only. Enable SSL, or set 'AllowUnencryptedRemoteConnections' to accept unencrypted connections from the network"));

	return QHostAddress(QHostAddress::LocalHost);
}


bool CBeastServerComp::CreateTlsSettings(const QSslConfiguration& configuration, TlsSettings& settings)
{
	const QList<QSslCertificate> certificateChain = configuration.localCertificateChain();
	for (const QSslCertificate& certificate : certificateChain){
		settings.certificateChain += certificate.toPem();
	}

	settings.privateKey = configuration.privateKey().toPem();
	settings.isTls13Required = (configuration.protocol() == QSsl::TlsV1_3) || (configuration.protocol() == QSsl::TlsV1_3OrLater);

	if (configuration.peerVerifyMode() == QSslSocket::VerifyPeer){
		const QList<QSslCertificate> authorities = configuration.caCertificates();
		for (const QSslCertificate& certificate : authorities){
			settings.clientAuthorities += certificate.toPem();
		}

		if (settings.clientAuthorities.isEmpty()){
			// The clients have to be checked and there is nothing to check them with
			return false;
		}
	}

	return !settings.certificateChain.isEmpty() && !settings.privateKey.isEmpty();
}


void CBeastServerComp::AddRoute(const QByteArray& key, ConnectionId connectionId)
{
	Route route;
	route.connectionId = connectionId;

	InsertRoute(key, route);
}


void CBeastServerComp::AddQuery(const QByteArray& requestId, ConnectionId connectionId, const QByteArray& queryId)
{
	Route route;
	route.connectionId = connectionId;
	route.queryId = queryId;

	InsertRoute(requestId, route);
}


void CBeastServerComp::InsertRoute(const QByteArray& key, const Route& route)
{
	QWriteLocker locker(&m_routesLock);

	const auto found = m_routes.constFind(key);
	if ((found != m_routes.constEnd()) && (found->connectionId != route.connectionId)){
		// A client that has connected again takes over its ID
		const auto previousIter = m_connectionRoutes.find(found->connectionId);
		if (previousIter != m_connectionRoutes.end()){
			previousIter->remove(key);
		}
	}

	m_routes.insert(key, route);
	m_connectionRoutes[route.connectionId].insert(key);
}


void CBeastServerComp::RemoveRoute(const QByteArray& key)
{
	QWriteLocker locker(&m_routesLock);

	const auto found = m_routes.constFind(key);
	if (found == m_routes.constEnd()){
		return;
	}

	const auto connectionIter = m_connectionRoutes.find(found->connectionId);
	if (connectionIter != m_connectionRoutes.end()){
		connectionIter->remove(key);
	}

	m_routes.erase(found);
}


void CBeastServerComp::RemoveRoutes(ConnectionId connectionId)
{
	QWriteLocker locker(&m_routesLock);

	const QSet<QByteArray> keys = m_connectionRoutes.take(connectionId);
	for (const QByteArray& key : keys){
		m_routes.remove(key);
	}
}


void CBeastServerComp::PassRequest(const imthttp::IRequestServlet& handler, imthttp::IRequestUniquePtr&& requestPtr)
{
	// Shared, because the function of a queued call is copied. A request that is not processed any more is deleted with it
	const auto passedRequestPtr = std::make_shared<imthttp::IRequestUniquePtr>(std::move(requestPtr));
	QMetaObject::invokeMethod(this, [this, &handler, passedRequestPtr](){
		ProcessRequest(handler, std::move(*passedRequestPtr));
	}, Qt::QueuedConnection);
}


void CBeastServerComp::ProcessRequest(const imthttp::IRequestServlet& handler, imthttp::IRequestUniquePtr&& requestPtr)
{
	const QByteArray requestId = requestPtr->GetRequestId();
	const imthttp::IRequest* handledRequestPtr = requestPtr.PopInterfacePtr();

	imthttp::ConstResponsePtr responsePtr;
	try{
		responsePtr = handler.ProcessRequest(*handledRequestPtr);
	}
	catch (...){
		// It is not known whether the handler has taken the request: a possible leak is better than deleting one that is used
		qWarning() << "The request handler failed";

		if (!m_networkPtr->FailRequest(requestId)){
			RemoveRoute(requestId);
		}

		return;
	}

	if (responsePtr.IsValid()){
		SendResponse(requestId, responsePtr);

		delete handledRequestPtr;
	}
}


void CBeastServerComp::NotifyClientConnected(const QByteArray& clientId, ConnectionId connectionId)
{
	{
		QWriteLocker locker(&m_routesLock);

		if (!clientId.isEmpty()){
			m_clientConnections.insert(clientId, connectionId);
		}
	}

	NotifyClientStatus(clientId, imtcom::IConnectionStatusProvider::CS_CONNECTED, QStringLiteral("Login"));
}


void CBeastServerComp::NotifyClientDisconnected(const QByteArray& clientId, ConnectionId connectionId)
{
	{
		QWriteLocker locker(&m_routesLock);

		const auto found = m_clientConnections.constFind(clientId);
		if ((found == m_clientConnections.constEnd()) || (found.value() != connectionId)){
			// The client is connected again already
			return;
		}

		m_clientConnections.erase(found);
	}

	NotifyClientStatus(clientId, imtcom::IConnectionStatusProvider::CS_UNKNOWN, QStringLiteral("Logout"));
}


void CBeastServerComp::NotifyClientStatus(const QByteArray& clientId, imtcom::IConnectionStatusProvider::ConnectionStatus status, const QString& description)
{
	if (m_isDestroying){
		return;
	}

	// Without a lock: an observer can call the server
	istd::IChangeable::ChangeSet changeSet(status, description);
	changeSet.SetChangeInfo("ClientId", clientId);
	istd::CChangeNotifier notifier(this, &changeSet);
}


QByteArray CBeastServerComp::CreateQueryDataMessage(const QByteArray& queryId, const imthttp::IResponse& response)
{
	// The same message as of imthttp::CWebSocketServerComp, which has it as a private method
	QByteArray payload = response.GetData();

	QJsonObject envelope;
	envelope.insert(QStringLiteral("type"), QStringLiteral("query_data"));
	envelope.insert(QStringLiteral("id"), QString::fromUtf8(queryId));

	int httpStatus = 0;
	QByteArray statusText;
	const bool hasStatus = response.GetProtocolEngine().GetProtocolStatusCode(response.GetStatusCode(), httpStatus, statusText);
	if (hasStatus && (httpStatus >= 400)){
		envelope.insert(QStringLiteral("status"), httpStatus);

		// The body of a failure can be empty (401) or a text
		if (!QJsonDocument::fromJson(payload).isObject()){
			QJsonObject error;
			error.insert(QStringLiteral("message"), QString::fromUtf8(statusText));
			error.insert(QStringLiteral("extensions"), QJsonObject{{QStringLiteral("type"), QStringLiteral("Error")}});
			payload = QJsonDocument(QJsonObject{{QStringLiteral("errors"), QJsonArray{error}}}).toJson(QJsonDocument::Compact);
		}
	}
	else if (payload.isEmpty()){
		payload = QByteArrayLiteral("{}");
	}

	// The payload is JSON already and can be large: it is not parsed to be written again
	QByteArray message = QJsonDocument(envelope).toJson(QJsonDocument::Compact);
	message.chop(1);

	return message + QByteArrayLiteral(",\"payload\":") + payload + QByteArrayLiteral("}");
}


} // namespace imtbeast


