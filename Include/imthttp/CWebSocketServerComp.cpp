// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imthttp/CWebSocketServerComp.h>


// Qt includes
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>

// ACF includes
#include <istd/TDelPtr.h>
#include <iprm/IEnableableParam.h>
#include <iprm/TParamsPtr.h>

// ImtCore includes
#include <imthttp/CWebSocketRequest.h>
#include <imthttp/CWebSocketConnection.h>


namespace imthttp
{


// The answers of the clients are only handed over to the threads that wait for them
constexpr int s_answerThreadsLimit = 4;

// The clients that wait to be accepted: after a restart of the server all of them connect again at once
constexpr int s_listenBacklogSize = 1000;


// Every client gets a ping in this time. The pings are sent in portions: thousands of them at once would stop the thread of the server,
// that is also the thread of all sockets
constexpr int s_pingIntervalMs		= 5000;
constexpr int s_pingPortionCount	= 50;


/**
	Get the end of a JSON string.
	\param position	The opening quote.
	\return	The position of the closing quote, the end of the text if there is none.
*/
static qsizetype FindStringEnd(QStringView text, qsizetype position)
{
	for (++position; position < text.size(); ++position){
		if (text[position] == u'\\'){
			++position;
		}
		else if (text[position] == u'"'){
			return position;
		}
	}

	return text.size();
}


static qsizetype SkipSpaces(QStringView text, qsizetype position)
{
	while ((position < text.size()) && text[position].isSpace()){
		++position;
	}

	return position;
}


// public methods

IProtocolEngine* CWebSocketServerComp::GetProtocolEngine()
{
	return m_protocolEngineCompPtr.GetPtr();
}


IProtocolEngine* CWebSocketServerComp::GetHttpProtocolEngine()
{
	return m_httpProtocolEngineCompPtr.GetPtr();
}


imthttp::IRequestServlet* CWebSocketServerComp::GetRequestServerServlet()
{
	return m_requestServerHandlerCompPtr.GetPtr();
}


imthttp::IRequestServlet* CWebSocketServerComp::GetRequestClientServlet()
{
	return m_requestClientHandlerCompPtr.GetPtr();
}


QByteArray CWebSocketServerComp::GetProductId()
{
	if (m_productId.IsValid()){
		return *m_productId;
	}

	return QByteArray();
}


void CWebSocketServerComp::RegisterSender(const QByteArray& requestId, const CWebSocketConnection& connection)
{
	QWriteLocker locker(&m_sendersLock);

	InsertSenderLocked(requestId, connection.GetSender());
}


void CWebSocketServerComp::RegisterQuery(const QByteArray& requestId, const QByteArray& queryId, const CWebSocketConnection& connection)
{
	QWriteLocker locker(&m_sendersLock);

	InsertSenderLocked(requestId, connection.GetSender());

	m_queryIds.insert(requestId, queryId);
}


void CWebSocketServerComp::UnregisterSender(const QByteArray& requestId, const CWebSocketConnection& connection)
{
	QWriteLocker locker(&m_sendersLock);

	RemoveSenderLocked(requestId, connection.GetSender().data());
}


void CWebSocketServerComp::StartProcessing(std::function<void()> function, bool isAnswer)
{
	(isAnswer ? m_answerPool : m_messagePool).start(std::move(function));
}


bool CWebSocketServerComp::IsAnswerMessage(const QString& textMessage)
{
	const QStringView text(textMessage);

	// Only the strings and the depth matter: the first "type" of the message itself is searched, not the ones in its data
	int depth = 0;
	for (qsizetype position = 0; position < text.size(); ++position){
		const QChar symbol = text[position];
		if ((symbol == u'{') || (symbol == u'[')){
			++depth;
		}
		else if ((symbol == u'}') || (symbol == u']')){
			--depth;
		}
		else if (symbol == u'"'){
			const qsizetype keyBegin = position + 1;
			position = FindStringEnd(text, position);
			if ((depth != 1) || (text.mid(keyBegin, position - keyBegin) != QLatin1String("type"))){
				continue;
			}

			// A value can be "type" as well, it is not followed by a colon
			qsizetype valueBegin = SkipSpaces(text, position + 1);
			if ((valueBegin >= text.size()) || (text[valueBegin] != u':')){
				continue;
			}

			valueBegin = SkipSpaces(text, valueBegin + 1);

			return text.mid(valueBegin).startsWith(QLatin1String("\"query_data\""));
		}
	}

	return false;
}


int CWebSocketServerComp::GetConnectionCount() const
{
	return int(m_connections.size());
}


void CWebSocketServerComp::SetConnectionStatus(const QByteArray& clientId)
{
	imtcom::IConnectionStatusProvider::ConnectionStatus loginStatus = imtcom::IConnectionStatusProvider::CS_CONNECTED;

	istd::IChangeable::ChangeSet loginChangeSet(loginStatus, QStringLiteral("Login"));
	loginChangeSet.SetChangeInfo("ClientId", clientId);
	istd::CChangeNotifier notifier(this, &loginChangeSet);

	{
		// Socket threads insert here while the main thread removes entries in OnSocketDisconnected.
		// Scoped tighter than the notifier: its observers must not run while this lock is held.
		QWriteLocker locker(&m_sendersLock);

		m_senderLoginStatusMap.insert(clientId, loginStatus);
	}
}


bool CWebSocketServerComp::SendInfoMessage(
			int id,
			const QString& message,
			const QString& messageSource,
			int flags) const
{
	return BaseClass::SendInfoMessage(id, message, messageSource, flags);
}


bool CWebSocketServerComp::SendErrorMessage(
			int id,
			const QString& message,
			const QString& messageSource,
			int flags) const
{
	return BaseClass::SendErrorMessage(id, message, messageSource, flags);
}


void CWebSocketServerComp::SendVerboseMessage(const QString& message, const QString& messageSource) const
{
	BaseClass::SendVerboseMessage(message, messageSource);
}


// reimplemented (imthttp::IResponseDispatcher)

bool CWebSocketServerComp::SendResponse(const QByteArray& requestId, ConstResponsePtr& response) const
{
	if (!response.IsValid()){
		return false;
	}

	QSharedPointer<CWebSocketSender> senderPtr;
	bool isQuery = false;
	{
		QReadLocker locker(&m_sendersLock);

		senderPtr = m_senders.value(requestId);
		isQuery = m_queryIds.contains(requestId);
	}

	if (senderPtr.isNull()){
		return false;
	}

	if (!isQuery){
		return senderPtr->SendData(response->GetData());
	}

	QByteArray queryId;
	{
		QWriteLocker locker(&m_sendersLock);

		// A query has one answer
		const auto found = m_queryIds.constFind(requestId);
		if (found == m_queryIds.cend()){
			return false;
		}

		queryId = *found;
		RemoveSenderLocked(requestId, senderPtr.data());
	}

	return senderPtr->SendData(CreateQueryDataMessage(queryId, *response));
}


bool CWebSocketServerComp::SendRequest(const QByteArray& requestId, ConstRequestPtr& request) const
{
	const QSharedPointer<CWebSocketSender> senderPtr = GetSender(requestId);

	return !senderPtr.isNull() && senderPtr->SendData(request->GetBody());
}


// protected methods

// reimplemented (icomp::CComponentBase)

void CWebSocketServerComp::OnModelChanged(int modelId, const istd::IChangeable::ChangeSet& /*changeSet*/)
{
	if (!m_isInitialized){
		return;
	}

	// The server and its sockets are changed in their own thread: the settings can be changed in the thread of a request
	if (modelId == MI_SERVER_CONNECTION){
		QMetaObject::invokeMethod(this, [this](){ MoveToConfiguredPort(); }, Qt::AutoConnection);
	}
	else{
		QMetaObject::invokeMethod(this, [this](){ RestartForSslConfiguration(); }, Qt::AutoConnection);
	}
}


// reimplemented (ibase::TRuntimeStatusHanderCompWrap)

void CWebSocketServerComp::OnSystemShutdown()
{
	BaseClass2::UnregisterAllModels();
}


// reimplemented (imod::CMultiModelDispatcherBase)

void CWebSocketServerComp::OnComponentCreated()
{
	BaseClass::OnComponentCreated();

	// The threads stay: they keep the network connections to the authorization server
	m_messagePool.setMaxThreadCount(qMax(1, *m_messageThreadsLimitAttrPtr));
	m_messagePool.setExpiryTimeout(-1);
	m_answerPool.setMaxThreadCount(s_answerThreadsLimit);
	m_answerPool.setExpiryTimeout(-1);

	if (m_sslConfigurationModelCompPtr.IsValid() && m_sslConfigurationManagerCompPtr.IsValid()){
		BaseClass2::RegisterModel(m_sslConfigurationModelCompPtr.GetPtr(), MI_SSL_CONFIGURATION);
	}

	if (m_webServerInterfaceModelCompPtr.IsValid()){
		BaseClass2::RegisterModel(m_webServerInterfaceModelCompPtr.GetPtr(), MI_SERVER_CONNECTION);
	}

	if (m_startServerOnCreateAttrPtr.IsValid() && *m_startServerOnCreateAttrPtr){
		m_isStartRequested = true;

		EnsureServerStarted();
	}

	connect(&m_timer, &QTimer::timeout, this, &CWebSocketServerComp::OnTimeout);

	m_timer.start(s_pingIntervalMs / s_pingPortionCount);

	m_isInitialized = true;
}


void CWebSocketServerComp::OnComponentDestroyed()
{
	// First: a notification from another thread does not start the server again
	BaseClass2::UnregisterAllModels();

	// Not virtual: in the destructor of the wrapper a virtual call gets a wrong this
	CWebSocketServerComp::StopServer();

	m_timer.stop();

	// The threads of the connections use the references of the component: they are stopped while it has them
	StopConnectionThreads();

	m_webSocketServerPtr.Reset();

	BaseClass::OnComponentDestroyed();
}


// reimplemented (imtcom::IConnectionStatusProvider)

imtcom::IConnectionStatusProvider::ConnectionStatus CWebSocketServerComp::GetConnectionStatus() const
{
	return imtcom::IConnectionStatusProvider::CS_UNKNOWN;
}


// reimplemented (imtcom::IServer)

bool CWebSocketServerComp::StartServer()
{
	m_isStartRequested = true;

	return EnsureServerStarted();
}


bool CWebSocketServerComp::StopServer()
{
	m_isStartRequested = false;

	StopListening();

	return true;
}


imtcom::IServer::ServerStatus CWebSocketServerComp::GetServerStatus() const
{
	if (m_webSocketServerPtr.IsValid() && m_webSocketServerPtr->isListening()){
		return SS_LISTENING;
	}

	return SS_NOT_STARTED;
}


// private methods

void CWebSocketServerComp::StopListening()
{
	// Nothing to close before the server has listened once
	if (m_webSocketServerPtr.IsValid()){
		m_webSocketServerPtr->close();
	}
}


QHostAddress CWebSocketServerComp::GetListenAddress(const QHostAddress& address, bool isSecure) const
{
	const bool allowUnencryptedRemote = !m_allowUnencryptedRemoteConnectionsAttrPtr.IsValid() || *m_allowUnencryptedRemoteConnectionsAttrPtr;
	if (isSecure || allowUnencryptedRemote){
		return address;
	}

	if ((address == QHostAddress::Any) || (address == QHostAddress::AnyIPv4) || (address == QHostAddress::AnyIPv6)){
		SendWarningMessage(0, QStringLiteral("Web socket server has no secure connection (SSL): it accepts connections from the local host only. Enable SSL, or set 'AllowUnencryptedRemoteConnections' to accept unencrypted connections from the network"));

		return QHostAddress(QHostAddress::LocalHost);
	}

	return address;
}


bool CWebSocketServerComp::GetSecureConnection(bool& isSecure, QSslConfiguration& sslConfiguration) const
{
	iprm::TParamsPtr<iprm::IEnableableParam> sslEnableParamPtr(m_sslConfigurationCompPtr.GetPtr(), imtcom::ISslConfigurationManager::ParamKeys::s_enableSslModeParamKey);

	isSecure = sslEnableParamPtr.IsValid() && sslEnableParamPtr->IsEnabled();
	if (!isSecure){
		return true;
	}

	return m_sslConfigurationManagerCompPtr.IsValid() && m_sslConfigurationManagerCompPtr->CreateSslConfiguration(*m_sslConfigurationCompPtr, sslConfiguration);
}


bool CWebSocketServerComp::RestartServer()
{
	// A closed socket is removed from the list
	const QList<QWebSocket*> webSockets = m_connections.keys();
	for (QWebSocket* webSocketPtr : webSockets){
		webSocketPtr->close(QWebSocketProtocol::CloseCodeGoingAway);
	}

	StopListening();

	return EnsureServerStarted();
}


void CWebSocketServerComp::RestartForSslConfiguration()
{
	// The server that is stopped (StopServer) stays stopped. Checked when the queued call runs: the server can be stopped meanwhile
	if (!m_isStartRequested){
		return;
	}

	// The settings loaded again unchanged keep the connections, also of the server that does not listen: its port is tried again only
	// when it is set again. A refused encryption leaves no server object, the next settings start it anew
	bool isSecure = false;
	QSslConfiguration sslConfiguration;
	if (		m_webSocketServerPtr.IsValid() &&
				GetSecureConnection(isSecure, sslConfiguration) &&
				(isSecure == (m_webSocketServerPtr->secureMode() == QWebSocketServer::SecureMode)) &&
				(!isSecure || (sslConfiguration == m_webSocketServerPtr->sslConfiguration()))){
		return;
	}

	RestartServer();
}


void CWebSocketServerComp::MoveToConfiguredPort()
{
	// Checked when the queued call runs: the server can be stopped meanwhile
	if (!m_isStartRequested || !m_webServerInterfaceCompPtr.IsValid()){
		return;
	}

	// The notification can be of the host, of another protocol or of the same settings loaded again: only another port moves the server.
	// The port of the system (0) would be another one each time, a protocol without a port has -1
	const int port = m_webServerInterfaceCompPtr->GetPort(imtcom::IServerConnectionInterface::PT_WEBSOCKET);
	if (port <= 0){
		return;
	}

	const bool isListening = m_webSocketServerPtr.IsValid() && m_webSocketServerPtr->isListening();
	if (isListening && (m_webSocketServerPtr->serverPort() == port)){
		m_requestedPort = port;

		return;
	}

	// The port that could not be listened on is tried again only when it is set again after another one
	if (port == m_requestedPort){
		return;
	}

	// Without a server object (it could not be secure as it is asked) the server is started anew, with the check of the encryption
	if (!m_webSocketServerPtr.IsValid()){
		EnsureServerStarted();

		return;
	}

	m_requestedPort = port;

	const quint16 previousPort = isListening ? m_webSocketServerPtr->serverPort() : 0;
	if (ListenAgain(quint16(port)) || (previousPort == 0)){
		return;
	}

	if (ListenAgain(previousPort)){
		SendErrorMessage(0, QStringLiteral("Web socket server stays on port %1").arg(previousPort));
	}
	else{
		SendErrorMessage(0, QStringLiteral("Web socket server could not return to port %1, it does not listen").arg(previousPort));
	}
}


void CWebSocketServerComp::StopConnectionThreads()
{
	const QHash<QWebSocket*, std::shared_ptr<CWebSocketConnection>> connections = m_connections;
	m_connections.clear();

	for (auto iter = connections.cbegin(); iter != connections.cend(); ++iter){
		iter.key()->disconnect(this);
		iter.value()->Close();
	}

	// The waiting messages are dropped, the ones that are processed now are finished. A handler can wait for an answer: its pool is the last
	m_messagePool.waitForDone();
	m_answerPool.waitForDone();

	for (const std::shared_ptr<CWebSocketConnection>& connectionPtr : connections){
		connectionPtr->ReleaseRequests();
	}

	QWriteLocker locker(&m_sendersLock);

	m_senders.clear();
	m_senderIds.clear();
	m_queryIds.clear();
}


void CWebSocketServerComp::InsertSenderLocked(const QByteArray& requestId, const QSharedPointer<CWebSocketSender>& senderPtr)
{
	const auto found = m_senders.constFind(requestId);
	if (found != m_senders.cend()){
		if (*found == senderPtr){
			return;
		}

		RemoveSenderLocked(requestId, found->data());
	}

	m_senders.insert(requestId, senderPtr);
	m_senderIds[senderPtr.data()].insert(requestId);
}


void CWebSocketServerComp::RemoveSenderLocked(const QByteArray& requestId, const CWebSocketSender* senderPtr) const
{
	const auto found = m_senders.constFind(requestId);
	if ((found == m_senders.cend()) || (found->data() != senderPtr)){
		return;
	}

	const auto foundIds = m_senderIds.find(senderPtr);
	if (foundIds != m_senderIds.end()){
		foundIds->remove(requestId);
		if (foundIds->isEmpty()){
			m_senderIds.erase(foundIds);
		}
	}

	m_senders.erase(found);
	m_queryIds.remove(requestId);
}


QSharedPointer<CWebSocketSender> CWebSocketServerComp::GetSender(const QByteArray& requestId) const
{
	QReadLocker locker(&m_sendersLock);

	return m_senders.value(requestId);
}


bool CWebSocketServerComp::ListenAgain(quint16 port)
{
	m_webSocketServerPtr->close();

	const bool isSecure = (m_webSocketServerPtr->secureMode() == QWebSocketServer::SecureMode);
	if (m_webSocketServerPtr->listen(GetListenAddress(QHostAddress::Any, isSecure), port)){
		SendInfoMessage(0, QStringLiteral("Web socket server successfully started on port %1").arg(port));

		return true;
	}

	SendErrorMessage(0, QStringLiteral("Web socket server could not be started on port %1").arg(port));

	return false;
}


QByteArray CWebSocketServerComp::CreateQueryDataMessage(const QByteArray& queryId, const IResponse& response)
{
	QByteArray payload = response.GetData();

	QJsonObject envelope;
	envelope.insert(QStringLiteral("type"), QStringLiteral("query_data"));
	envelope.insert(QStringLiteral("id"), QString::fromUtf8(queryId));

	int httpStatus = 0;
	QByteArray statusText;
	const bool hasStatus = response.GetProtocolEngine().GetProtocolStatusCode(response.GetStatusCode(), httpStatus, statusText);
	if (hasStatus && httpStatus >= 400){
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


bool CWebSocketServerComp::EnsureServerStarted()
{
	bool retVal = false;

	if (m_protocolEngineCompPtr.IsValid()){
		if (m_webServerInterfaceCompPtr.IsValid()){
			int port = m_webServerInterfaceCompPtr->GetPort(imtcom::IServerConnectionInterface::PT_WEBSOCKET);

			m_requestedPort = port;

			retVal = StartListening(QHostAddress::Any, port);
		}
		else{
			retVal = StartListening();
		}
	}

	return retVal;
}


bool CWebSocketServerComp::StartListening(const QHostAddress& address, quint16 port)
{
	if (!m_protocolEngineCompPtr.IsValid()){
		return false;
	}

	bool isSecureConnection = false;
	QSslConfiguration sslConfiguration;
	if (!GetSecureConnection(isSecureConnection, sslConfiguration)){
		// The server that is asked to be secure must not work without the encryption: the clients would send the data as plain text.
		// Without a server object a move to another port starts it anew, with this check
		m_webSocketServerPtr.Reset();

		SendErrorMessage(0, QStringLiteral("Could not enable secure connection (SSL) on web socket server, the server is not started"));

		return false;
	}

	if (isSecureConnection){
		m_webSocketServerPtr.SetPtr(new QWebSocketServer("", QWebSocketServer::SecureMode, this));
		m_webSocketServerPtr->setSslConfiguration(sslConfiguration);

		SendInfoMessage(0, QStringLiteral("Secure connection (SSL) enabled on web socket server"));
	}
	else{
		m_webSocketServerPtr.SetPtr(new QWebSocketServer("", QWebSocketServer::NonSecureMode, this));
	}

#if QT_VERSION >= QT_VERSION_CHECK(6,4,0)
	if (m_subprotocolListCompPtr.IsValid()){
		QStringList supportedSubprotocolList;

		int count = m_subprotocolListCompPtr->GetOptionsCount();
		for (int i = 0; i < count; i++){
			supportedSubprotocolList << m_subprotocolListCompPtr->GetOptionId(i);
		}

		m_webSocketServerPtr->setSupportedSubprotocols(supportedSubprotocolList);
	}
#endif

	// The server that could not listen now listens later on another port (ListenAgain): it is connected already
	connect(m_webSocketServerPtr.GetPtr(), &QWebSocketServer::newConnection, this, &CWebSocketServerComp::HandleNewConnections);
	connect(m_webSocketServerPtr.GetPtr(), &QWebSocketServer::acceptError, this, &CWebSocketServerComp::OnAcceptError);
	connect(m_webSocketServerPtr.GetPtr(), &QWebSocketServer::sslErrors, this, &CWebSocketServerComp::OnSslErrors);

#if QT_VERSION >= QT_VERSION_CHECK(6, 3, 0)
	// The server of the sockets is a child of the WebSocket server, there is no other way to its settings
	QTcpServer* tcpServerPtr = m_webSocketServerPtr->findChild<QTcpServer*>();
	if (tcpServerPtr != nullptr){
		tcpServerPtr->setListenBacklogSize(s_listenBacklogSize);
	}
#endif

	if (m_webSocketServerPtr->listen(GetListenAddress(address, isSecureConnection), port)){
		SendInfoMessage(0, QStringLiteral("Web socket server successfully started on port %1").arg(port));

		return true;
	}
	else{
		SendErrorMessage(0, QStringLiteral("Web socket server could not be started on port %1").arg(port));
	}

	return false;
}


// private slots

void CWebSocketServerComp::HandleNewConnections()
{
	QWebSocketServer* webSocketServerPtr = qobject_cast<QWebSocketServer*>(sender());
	Q_ASSERT(webSocketServerPtr != nullptr);

#if QT_VERSION >= QT_VERSION_CHECK(6,4,0)
	QStringList supportedSubprotocols = webSocketServerPtr->supportedSubprotocols();
#endif

	while (QWebSocket* webSocketPtr = webSocketServerPtr->nextPendingConnection()){
#if QT_VERSION >= QT_VERSION_CHECK(6,4,0)
		QString subprotocol = webSocketPtr->subprotocol();
		QString message = QStringLiteral("Handle new web socket connection, (Subprotocol: '%1', connected clients: %2)").arg(subprotocol).arg(m_connections.size()) ;
		SendVerboseMessage(message, "CWebSocketServerComp");

		if (!subprotocol.isEmpty() && !supportedSubprotocols.contains(subprotocol)) {
			SendVerboseMessage("Unsupported subprotocol: " + subprotocol, "CWebSocketServerComp");
		}
#endif
		const std::shared_ptr<CWebSocketConnection> connectionPtr = std::make_shared<CWebSocketConnection>(*this, *webSocketPtr);
		m_connections.insert(webSocketPtr, connectionPtr);

		connect(webSocketPtr, &QWebSocket::disconnected, this, [this, webSocketPtr](){
			OnSocketDisconnected(webSocketPtr);

			webSocketPtr->deleteLater();
		});
		// A server that is started anew deletes its sockets, also the ones that are still closing
		connect(webSocketPtr, &QObject::destroyed, this, [this, webSocketPtr](){
			OnSocketDisconnected(webSocketPtr);
		});
		connect(webSocketPtr, &QWebSocket::textMessageReceived, this, [connectionPtr](const QString& textMessage){
			connectionPtr->AddMessage(textMessage);
		});
		connect(webSocketPtr, QOverload<QAbstractSocket::SocketError>::of(&QWebSocket::errorOccurred), this, [this, webSocketPtr](QAbstractSocket::SocketError error){
			// The remote host that closes the connection is a normal disconnection
			if (error != QAbstractSocket::RemoteHostClosedError){
				SendErrorMessage(0, QStringLiteral("Web socket server error: '%1'").arg(webSocketPtr->errorString()), "CWebSocketServerComp");
			}
		});

		// The client can be gone before the server has got to it, its signal is not sent again
		if (webSocketPtr->state() == QAbstractSocket::UnconnectedState){
			OnSocketDisconnected(webSocketPtr);

			webSocketPtr->deleteLater();
		}
	}
}


void CWebSocketServerComp::OnSocketDisconnected(QWebSocket* webSocketPtr)
{
	const std::shared_ptr<CWebSocketConnection> connectionPtr = m_connections.take(webSocketPtr);
	if (connectionPtr == nullptr){
		return;
	}

	if (m_subscriberEngineCompPtr.IsValid()){
		m_subscriberEngineCompPtr->UnRegisterSubscriber(webSocketPtr);
	}

	// From now on nothing is sent to the socket, its subscriptions are released by a thread of the pool
	connectionPtr->Close();

	// The senders are read by the threads of the requests at the same time, so they are changed only with the lock
	QSet<QByteArray> removedKeys;
	{
		QWriteLocker locker(&m_sendersLock);

		removedKeys = m_senderIds.take(connectionPtr->GetSender().data());
		for (const QByteArray& key : std::as_const(removedKeys)){
			m_senders.remove(key);
			m_queryIds.remove(key);
			m_senderLoginStatusMap.remove(key);
		}
	}

	// Announce the logout status change AFTER releasing the lock: CChangeNotifier fires observer
	// callbacks synchronously, and an observer that calls back into SendResponse()/RegisterSender()
	// would re-enter the (non-recursive) m_sendersLock and deadlock.
	for (const QByteArray& key: std::as_const(removedKeys)){
		istd::IChangeable::ChangeSet loginChangeSet(imtcom::IConnectionStatusProvider::CS_UNKNOWN, QStringLiteral("Logout"));
		loginChangeSet.SetChangeInfo("ClientId", key);
		istd::CChangeNotifier notifier(this, &loginChangeSet);
	}
}


void CWebSocketServerComp::OnTimeout()
{
	// The rounds begin at the same interval, also when the queue is empty before the end of the interval
	if (m_pingTickCount == 0){
		m_pingQueue = m_connections.keys();
		m_pingPortion = int((m_pingQueue.size() + s_pingPortionCount - 1) / s_pingPortionCount);
	}

	m_pingTickCount = (m_pingTickCount + 1) % s_pingPortionCount;

	for (int index = 0; (index < m_pingPortion) && !m_pingQueue.isEmpty(); ++index){
		QWebSocket* webSocketPtr = m_pingQueue.takeLast();
		if (!m_connections.contains(webSocketPtr)){
			continue;
		}

		QString subProtocolId;

#if QT_VERSION >= QT_VERSION_CHECK(6, 4, 0)
		subProtocolId = webSocketPtr->subprotocol();
#endif

		if (subProtocolId == "graphql-transport-ws"){
			//optional ToDo: Remember send ping and disconnect websocket if no pong is received
			webSocketPtr->sendTextMessage(QStringLiteral(R"({"type": "ping"})"));
		}
		else{
			webSocketPtr->sendTextMessage(QStringLiteral(R"({"type": "ka"})"));
		}
	}
}


void CWebSocketServerComp::OnAcceptError(QAbstractSocket::SocketError /*socketError*/)
{
	QWebSocketServer* webSocketServerPtr = qobject_cast<QWebSocketServer*>(sender());
	Q_ASSERT(webSocketServerPtr != nullptr);

	webSocketServerPtr->resumeAccepting();
}


void CWebSocketServerComp::OnSslErrors(const QList<QSslError>& errors)
{
	QString errorMessage;

	for (const QSslError& error: errors){
		if (!errorMessage.isEmpty()){
			errorMessage += " ";
		}
		errorMessage += error.errorString();
	}
	errorMessage.prepend(QStringLiteral("Web socket server SSL-errors: "));

	SendErrorMessage(0, errorMessage, "CWebSocketServerComp");
	qDebug() << errorMessage << __func__;
}


} // namespace imthttp

