// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtbeast/CWebSocketSession.h>


// Qt includes
#include <QtCore/QDebug>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QUuid>

// ImtCore includes
#include <imthttp/CHttpRequest.h>
#include <imtbeast/CConnectionManager.h>


namespace imtbeast
{


namespace
{


// The client is not read while so many of its messages wait
constexpr qsizetype s_waitingMessagesLimit = 64;

// A busy client lets the others go on after so many messages
constexpr int s_messagesInTurn = 16;


} // namespace


// public methods

CWebSocketSession::CWebSocketSession(CConnectionManager& connectionManager, ConnectionId connectionId, const WebSocketHandshake& handshake)
	:m_connectionManager(connectionManager),
	m_connectionId(connectionId),
	m_handshake(handshake),
	m_publicId(QUuid::createUuid().toByteArray(QUuid::WithoutBraces))
{
}


// reimplemented (IWebSocketSession)

bool CWebSocketSession::OnMessage(const QByteArray& message)
{
	QMutexLocker locker(&m_mutex);

	m_messages.append(message);
	m_isReadingPaused = m_messages.size() >= s_waitingMessagesLimit;

	const bool isReadingContinued = !m_isReadingPaused;

	if (!m_isProcessing){
		m_isProcessing = true;
		StartProcessing();
	}

	return isReadingContinued;
}


void CWebSocketSession::OnClosed()
{
	QMutexLocker locker(&m_mutex);

	m_isClosed = true;
	// Nobody waits for the answers any more
	m_messages.clear();

	if (!m_isProcessing){
		m_isProcessing = true;
		StartProcessing();
	}
}


// private methods

void CWebSocketSession::StartProcessing()
{
	m_connectionManager.RunBlocking([self = shared_from_this()](){
		self->ProcessMessages();
	});
}


void CWebSocketSession::ProcessMessages()
{
	for (int count = 0; count < s_messagesInTurn; ++count){
		QByteArray message;
		bool isReadingResumed = false;

		{
			QMutexLocker locker(&m_mutex);

			if (m_isClosed){
				if (m_isReleased){
					return;
				}
				m_isReleased = true;
			}
			else if (m_messages.isEmpty()){
				m_isProcessing = false;

				return;
			}
			else{
				message = m_messages.takeFirst();
				if (m_isReadingPaused && (m_messages.size() <= s_waitingMessagesLimit / 2)){
					m_isReadingPaused = false;
					isReadingResumed = true;
				}
			}

			if (m_isReleased){
				// The processing is never started again
				locker.unlock();
				Release();

				return;
			}
		}

		if (isReadingResumed){
			m_connectionManager.GetNetwork().ResumeReading(m_connectionId);
		}

		try{
			ProcessMessage(message);
		}
		catch (const std::exception& error){
			qWarning() << "The servlet failed on a WebSocket message:" << error.what();
		}
		catch (...){
			qWarning() << "The servlet failed on a WebSocket message";
		}
	}

	StartProcessing();
}


void CWebSocketSession::ProcessMessage(const QByteArray& message)
{
	// The same steps as of imthttp::CWebSocketThread::ProcessTextMessage(), the servlets see no difference
	const imthttp::IProtocolEngine* enginePtr = m_connectionManager.GetServlets().webSocketProtocolEnginePtr;
	const imthttp::IRequestServlet* serverHandlerPtr = m_connectionManager.GetServlets().webSocketRequestHandlerPtr;
	if (message.isEmpty() || (enginePtr == nullptr) || (serverHandlerPtr == nullptr)){
		return;
	}

	imthttp::IRequestUniquePtr newRequestPtr = enginePtr->CreateRequest(*serverHandlerPtr);
	std::unique_ptr<imthttp::CWebSocketRequest> requestPtr(dynamic_cast<imthttp::CWebSocketRequest*>(newRequestPtr.GetPtr()));
	if (!requestPtr){
		return;
	}
	newRequestPtr.PopInterfacePtr();

	requestPtr->SetBody(message);
	requestPtr->SetConnectionId(m_publicId);
	requestPtr->SetRemoteAddress(m_handshake.remoteAddress);
	requestPtr->SetSubprotocol(m_handshake.subprotocol);

	imthttp::ConstResponsePtr responsePtr;

	switch (requestPtr->GetMethodType()){
	case imthttp::CWebSocketRequest::MT_ERROR:
	case imthttp::CWebSocketRequest::MT_KEEP_ALIVE_ACK:
		return;

	case imthttp::CWebSocketRequest::MT_CONNECTION_ACK:
	case imthttp::CWebSocketRequest::MT_START_ACK:
	case imthttp::CWebSocketRequest::MT_DATA:
	case imthttp::CWebSocketRequest::MT_QUERY_DATA:
		if (m_connectionManager.GetServlets().webSocketClientHandlerPtr != nullptr){
			responsePtr = m_connectionManager.GetServlets().webSocketClientHandlerPtr->ProcessRequest(*requestPtr);
		}
		break;

	case imthttp::CWebSocketRequest::MT_QUERY:
		ProcessQuery(*requestPtr);
		return;

	case imthttp::CWebSocketRequest::MT_START:
	case imthttp::CWebSocketRequest::MT_SUBSCRIBE:
		{
			// By the ID of the server: two clients can choose the same ID of a subscription. Before the servlet: a publisher can send at once
			m_connectionManager.AddRoute(requestPtr->GetRequestId(), m_connectionId);

			// Kept also if the servlet fails: a publisher can know the request already
			m_subscriptions.push_back(std::move(requestPtr));
			responsePtr = serverHandlerPtr->ProcessRequest(*m_subscriptions.back());
		}
		break;

	case imthttp::CWebSocketRequest::MT_STOP:
		responsePtr = serverHandlerPtr->ProcessRequest(*requestPtr);
		ReleaseSubscription(requestPtr->GetQueryId());
		break;

	case imthttp::CWebSocketRequest::MT_CONNECTION_INIT:
		{
			const QByteArray clientId = requestPtr->GetClientId();
			if (!clientId.isEmpty()){
				m_connectionManager.AddRoute(clientId, m_connectionId);

				if (!m_clientIds.contains(clientId)){
					m_clientIds.append(clientId);
				}
			}
			m_connectionManager.OnClientConnected(clientId, m_connectionId);

			responsePtr = serverHandlerPtr->ProcessRequest(*requestPtr);
		}
		break;

	default:
		responsePtr = serverHandlerPtr->ProcessRequest(*requestPtr);
		break;
	}

	if (responsePtr.IsValid()){
		m_connectionManager.GetNetwork().Send(m_connectionId, responsePtr->GetData());
	}
}


void CWebSocketSession::ProcessQuery(const imthttp::CWebSocketRequest& request)
{
	const imthttp::IProtocolEngine* enginePtr = m_connectionManager.GetServlets().httpProtocolEnginePtr;
	const imthttp::IRequestServlet* handlerPtr = m_connectionManager.GetServlets().webSocketRequestHandlerPtr;
	if (enginePtr == nullptr){
		return;
	}

	imthttp::IRequestUniquePtr requestPtr = enginePtr->CreateRequest(*handlerPtr);
	auto* httpRequestPtr = dynamic_cast<imthttp::CHttpRequest*>(requestPtr.GetPtr());
	if (httpRequestPtr == nullptr){
		return;
	}

	const QJsonObject message = QJsonDocument::fromJson(request.GetBody()).object();
	const QJsonObject headers = message.value(QStringLiteral("headers")).toObject();
	for (auto headerIter = headers.constBegin(); headerIter != headers.constEnd(); ++headerIter){
		const QByteArray headerId = headerIter.key().toUtf8().toLower();
		// The client writes the headers of a message; the forwarded address is the one a proxy set on the request of the connection
		if (headerId != QByteArrayLiteral("x-forwarded-for")){
			httpRequestPtr->SetHeader(headerId, headerIter.value().toString().toUtf8());
		}
	}
	if (!m_handshake.forwardedFor.isEmpty()){
		httpRequestPtr->SetHeader(QByteArrayLiteral("x-forwarded-for"), m_handshake.forwardedFor);
	}

	httpRequestPtr->SetRemoteAddress(m_handshake.remoteAddress);
	httpRequestPtr->SetBody(message.value(QStringLiteral("payload")).toObject().value(QStringLiteral("data")).toString().toUtf8());
	httpRequestPtr->SetConnectionId(m_publicId);
	httpRequestPtr->SetMethodType(imthttp::CHttpRequest::MT_POST);
	httpRequestPtr->SetCommandId("/" + m_connectionManager.GetServlets().productId + "/graphql");

	const QByteArray requestId = httpRequestPtr->GetRequestId();
	if (!request.GetQueryId().isEmpty()){
		m_connectionManager.AddQuery(requestId, m_connectionId, request.GetQueryId());
	}

	m_connectionManager.PassRequest(*handlerPtr, std::move(requestPtr));
}


void CWebSocketSession::ReleaseSubscription(const QByteArray& subscriptionId)
{
	// A start refused for an ID already in use leaves a second request with the same ID
	for (auto iter = m_subscriptions.begin(); iter != m_subscriptions.end();){
		if ((*iter)->GetQueryId() != subscriptionId){
			++iter;

			continue;
		}

		const QByteArray requestId = (*iter)->GetRequestId();

		// The destructor waits for a publisher that is sending to the subscription: the route is removed after it
		iter = m_subscriptions.erase(iter);
		m_connectionManager.RemoveRoute(requestId);
	}
}


void CWebSocketSession::Release()
{
	// The destructors tell the publishers that the subscriptions are gone
	m_subscriptions.clear();

	m_connectionManager.RemoveRoutes(m_connectionId);

	for (const QByteArray& clientId : std::as_const(m_clientIds)){
		m_connectionManager.OnClientDisconnected(clientId, m_connectionId);
	}
}


} // namespace imtbeast


