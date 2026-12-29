// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtbeast/CConnectionManager.h>


// Qt includes
#include <QtCore/QCoreApplication>
#include <QtCore/QDebug>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>

// ImtCore includes
#include <imtbeast/CWebSocketSession.h>


namespace imtbeast
{


// public methods

CConnectionManager::CConnectionManager(const NetworkSettings& settings, int messageThreads)
	:m_network(*this, settings)
{
	// The threads are kept: the requests to other servers have objects for each thread
	m_messagePool.setMaxThreadCount(messageThreads);
	m_messagePool.setExpiryTimeout(-1);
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

	if (route.queryId.isEmpty()){
		return m_network.Send(route.connectionId, responsePtr->GetData());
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

	return m_network.Send(route.connectionId, CreateQueryDataMessage(route.queryId, *responsePtr));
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


const CConnectionManager::Servlets& CConnectionManager::GetServlets() const
{
	return m_servlets;
}


void CConnectionManager::RunBlocking(std::function<void()> function)
{
	m_messagePool.start(std::move(function));
}


void CConnectionManager::PassRequest(const imthttp::IRequestServlet& handler, imthttp::IRequestUniquePtr&& requestPtr)
{
	// Shared, because the function of a queued call is copied. A request that is not processed any more is deleted with it
	const auto passedRequestPtr = std::make_shared<imthttp::IRequestUniquePtr>(std::move(requestPtr));
	QMetaObject::invokeMethod(this, [this, &handler, passedRequestPtr](){
		ProcessRequest(handler, std::move(*passedRequestPtr));
	}, Qt::QueuedConnection);
}


void CConnectionManager::AddRoute(const QByteArray& key, ConnectionId connectionId)
{
	Route route;
	route.connectionId = connectionId;

	InsertRoute(key, route);
}


void CConnectionManager::AddQuery(const QByteArray& requestId, ConnectionId connectionId, const QByteArray& queryId)
{
	Route route;
	route.connectionId = connectionId;
	route.queryId = queryId;

	InsertRoute(requestId, route);
}


void CConnectionManager::RemoveRoute(const QByteArray& key)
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
	if (!clientId.isEmpty()){
		QWriteLocker locker(&m_routesLock);

		m_clientConnections.insert(clientId, connectionId);
	}

	// Without a lock: a receiver can call the server
	if (!m_isStopping){
		Q_EMIT ClientStatusChanged(clientId, imtcom::IConnectionStatusProvider::CS_CONNECTED);
	}
}


void CConnectionManager::OnClientDisconnected(const QByteArray& clientId, ConnectionId connectionId)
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

	if (!m_isStopping){
		Q_EMIT ClientStatusChanged(clientId, imtcom::IConnectionStatusProvider::CS_UNKNOWN);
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
	PassRequest(*m_servlets.httpRequestHandlerPtr, std::move(requestPtr));
}


// private methods

void CConnectionManager::InsertRoute(const QByteArray& key, const Route& route)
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


void CConnectionManager::ProcessRequest(const imthttp::IRequestServlet& handler, imthttp::IRequestUniquePtr&& requestPtr)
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

		if (!m_network.FailRequest(requestId)){
			RemoveRoute(requestId);
		}

		return;
	}

	if (responsePtr.IsValid()){
		SendResponse(requestId, responsePtr);

		delete handledRequestPtr;
	}
}


QByteArray CConnectionManager::CreateQueryDataMessage(const QByteArray& queryId, const imthttp::IResponse& response)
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


