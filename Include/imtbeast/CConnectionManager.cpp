// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtbeast/CConnectionManager.h>


// Qt includes
#include <QtCore/QCoreApplication>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>

// ImtCore includes
#include <imthttp/CHttpRequest.h>
#include <imtbeast/CWebSocketSession.h>


namespace imtbeast
{


namespace
{


// A smaller limit of a message does not make the client wait for each of its small messages
constexpr qint64 s_minReservationLimit = 1024 * 1024;


void SetThreadCount(QThreadPool& pool, int threadCount)
{
	// The threads are kept: the requests to other servers have objects for each thread
	pool.setMaxThreadCount(threadCount);
	pool.setExpiryTimeout(-1);
}


} // namespace


// public methods

CConnectionManager::CConnectionManager(const NetworkSettings& settings, int messageThreads)
	:m_reservationLimit(qMax(s_minReservationLimit, settings.maxMessageSize)),
	m_network(*this, settings)
{
	SetThreadCount(m_messagePool, messageThreads);
	SetThreadCount(m_statusPool, 1);
}


CConnectionManager::~CConnectionManager()
{
	Stop();
}


CNetworkServer& CConnectionManager::GetNetwork()
{
	return m_network;
}


const CNetworkServer& CConnectionManager::GetNetwork() const
{
	return m_network;
}


void CConnectionManager::StartAccepting(const Servlets& servlets)
{
	m_servlets = servlets;

	m_network.StartAccepting();
}


void CConnectionManager::Stop()
{
	m_isStopping = true;

	// The sessions release their subscriptions in the pool after their connections are closed
	m_network.Stop();
	m_messagePool.waitForDone();
	m_statusPool.waitForDone();

	// The requests that wait for their handler use the protocol engine
	QCoreApplication::removePostedEvents(this, QEvent::MetaCall);
}


bool CConnectionManager::SendResponse(const QByteArray& requestId, const imthttp::ConstResponsePtr& responsePtr)
{
	if (!responsePtr.IsValid()){
		return false;
	}

	Route route;
	{
		QReadLocker locker(&m_routesLock);

		route = m_routes.value(requestId);
	}

	if (route.connectionId == 0){
		return m_network.SendResponse(requestId, responsePtr);
	}

	if (!route.isQuery){
		return m_network.Send(route.connectionId, responsePtr->GetData());
	}

	int httpStatus = 0;
	QByteArray statusText;
	if (!responsePtr->GetProtocolEngine().GetProtocolStatusCode(responsePtr->GetStatusCode(), httpStatus, statusText)){
		httpStatus = 0;
	}

	return AnswerQuery(requestId, responsePtr->GetData(), httpStatus, statusText);
}


bool CConnectionManager::SendRequest(const QByteArray& clientId, const imthttp::IRequest& request) const
{
	Route route;
	{
		QReadLocker locker(&m_routesLock);

		route = m_routes.value(clientId);
	}

	return (route.connectionId != 0) && m_network.Send(route.connectionId, request.GetBody());
}


const Servlets& CConnectionManager::GetServlets() const
{
	return m_servlets;
}


qint64 CConnectionManager::GetReservationLimit() const
{
	return m_reservationLimit;
}


void CConnectionManager::RunBlocking(std::function<void()> function)
{
	m_messagePool.start([this, function = std::move(function)](){
		// An exception that leaves a thread ends the program
		try{
			function();
		}
		catch (const std::exception& error){
			OnWarning(QStringLiteral("Error in a thread of the WebSocket messages: %1").arg(QString::fromLocal8Bit(error.what())));
		}
		catch (...){
			OnWarning(QStringLiteral("Unknown error in a thread of the WebSocket messages"));
		}
	});
}


void CConnectionManager::PassRequest(const imthttp::IRequestServlet& handler, imthttp::IRequestUniquePtr&& requestPtr, bool isHttp)
{
	// Shared, because the function of a queued call is copied. A request that is not processed any more is deleted with it
	const auto passedRequestPtr = std::make_shared<imthttp::IRequestUniquePtr>(std::move(requestPtr));
	QMetaObject::invokeMethod(this, [this, &handler, passedRequestPtr, isHttp](){
		// Claim the start under the same lock used by timeout and disconnect. A running handler can still time out.
		if (isHttp && !m_network.HasWaitingRequest((*passedRequestPtr)->GetRequestId())){
			return;
		}

		ProcessRequest(handler, std::move(*passedRequestPtr));
	}, Qt::QueuedConnection);
}


void CConnectionManager::AddRoute(const QByteArray& requestId, ConnectionId connectionId)
{
	Route route;
	route.connectionId = connectionId;

	QWriteLocker locker(&m_routesLock);

	InsertRoute(requestId, route);
}


void CConnectionManager::AddQuery(const QByteArray& requestId, ConnectionId connectionId, const QByteArray& queryId, const MessageReservationPtr& reservationPtr)
{
	Route route;
	route.connectionId = connectionId;
	route.isQuery = true;
	route.queryId = queryId;
	route.reservationPtr = reservationPtr;

	QWriteLocker locker(&m_routesLock);

	InsertRoute(requestId, route);
}


void CConnectionManager::RemoveRoute(const QByteArray& key)
{
	QWriteLocker locker(&m_routesLock);

	TakeRoute(key);
}


void CConnectionManager::RemoveRoutes(ConnectionId connectionId)
{
	QWriteLocker locker(&m_routesLock);

	const QSet<QByteArray> keys = m_connectionRoutes.take(connectionId);
	for (const QByteArray& key : keys){
		m_routes.remove(key);
	}
}


void CConnectionManager::OnClientConnected(const QByteArray& clientId, ConnectionId connectionId)
{
	QWriteLocker locker(&m_routesLock);

	if (!clientId.isEmpty()){
		Route route;
		route.connectionId = connectionId;

		InsertRoute(clientId, route);
	}

	PostClientStatus(clientId, imtcom::IConnectionStatusProvider::CS_CONNECTED);
}


void CConnectionManager::OnClientDisconnected(const QByteArray& clientId, ConnectionId connectionId)
{
	QWriteLocker locker(&m_routesLock);

	if (m_routes.value(clientId).connectionId == connectionId){
		TakeRoute(clientId);

		PostClientStatus(clientId, imtcom::IConnectionStatusProvider::CS_UNKNOWN);
	}
}


// reimplemented (INetworkHandler)

WebSocketSessionPtr CConnectionManager::OpenWebSocket(ConnectionId connectionId, const WebSocketHandshake& handshake)
{
	if (m_isStopping || (m_servlets.webSocketProtocolEnginePtr == nullptr) || (m_servlets.webSocketRequestHandlerPtr == nullptr)){
		return {};
	}

	return std::make_shared<CWebSocketSession>(*this, connectionId, handshake);
}


imthttp::IRequestUniquePtr CConnectionManager::CreateHttpRequest()
{
	if ((m_servlets.httpProtocolEnginePtr == nullptr) || (m_servlets.httpRequestHandlerPtr == nullptr)){
		return {};
	}

	return m_servlets.httpProtocolEnginePtr->CreateRequest(*m_servlets.httpRequestHandlerPtr);
}


void CConnectionManager::ProcessHttpRequest(imthttp::IRequestUniquePtr&& requestPtr)
{
	PassRequest(*m_servlets.httpRequestHandlerPtr, std::move(requestPtr), true);
}


void CConnectionManager::OnWarning(const QString& message)
{
	Q_EMIT WarningOccurred(message);
}


// private methods

void CConnectionManager::InsertRoute(const QByteArray& key, const Route& route)
{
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


CConnectionManager::Route CConnectionManager::TakeRoute(const QByteArray& key)
{
	const Route retVal = m_routes.take(key);

	const auto connectionIter = m_connectionRoutes.find(retVal.connectionId);
	if (connectionIter != m_connectionRoutes.end()){
		connectionIter->remove(key);
	}

	return retVal;
}


void CConnectionManager::PostClientStatus(const QByteArray& clientId, imtcom::IConnectionStatusProvider::ConnectionStatus status)
{
	// Under the lock, so the order is that of the changes. The receivers are called without it: they can call the server
	m_statusPool.start([this, clientId, status](){
		if (m_isStopping){
			return;
		}

		try{
			Q_EMIT ClientStatusChanged(clientId, status);
		}
		catch (const std::exception& error){
			OnWarning(QStringLiteral("An observer of the clients failed: %1").arg(QString::fromLocal8Bit(error.what())));
		}
		catch (...){
			OnWarning(QStringLiteral("An observer of the clients failed"));
		}
	});
}


bool CConnectionManager::AnswerQuery(const QByteArray& requestId, const QByteArray& payload, int httpStatus, const QByteArray& statusText)
{
	Route route;
	{
		QWriteLocker locker(&m_routesLock);

		route = TakeRoute(requestId);
	}

	// Without a route it is answered by another thread meanwhile
	return (route.connectionId != 0) && !route.queryId.isEmpty()
				&& m_network.Send(route.connectionId, CreateQueryDataMessage(route.queryId, payload, httpStatus, statusText));
}


void CConnectionManager::ProcessRequest(const imthttp::IRequestServlet& handler, imthttp::IRequestUniquePtr&& requestPtr)
{
	const QByteArray requestId = requestPtr->GetRequestId();
	std::unique_ptr<const imthttp::IRequest> owner(requestPtr.PopInterfacePtr());

	// A worker may take (and even destroy) the request before returning from ProcessRequest.
	// Limit the direct connection to this call, including exceptional returns.
	QObject scope;
	if (const auto* httpRequestPtr = dynamic_cast<const imthttp::CHttpRequest*>(owner.get())){
		connect(httpRequestPtr, &imthttp::CHttpRequest::OwnershipTaken, &scope, [&owner](){ owner.release(); }, Qt::DirectConnection);
	}

	imthttp::ConstResponsePtr responsePtr;
	try{
		responsePtr = handler.ProcessRequest(*owner);
	}
	catch (...){
		OnWarning(QStringLiteral("The request handler failed"));

		if (!m_network.FailRequest(requestId)){
			AnswerQuery(requestId, QByteArray(), 500, QByteArrayLiteral("Internal Server Error"));
		}

		return;
	}

	if (responsePtr.IsValid()){
		SendResponse(requestId, responsePtr);
	}
	else{
		// Existing asynchronous servlets also signal acceptance by returning an empty response.
		owner.release();
	}
}


QByteArray CConnectionManager::CreateQueryDataMessage(const QByteArray& queryId, QByteArray payload, int httpStatus, const QByteArray& statusText)
{
	// The same message as of imthttp::CWebSocketServerComp, which has it as a private method
	QJsonObject envelope;
	envelope.insert(QStringLiteral("type"), QStringLiteral("query_data"));
	envelope.insert(QStringLiteral("id"), QString::fromUtf8(queryId));

	if (httpStatus >= 400){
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


