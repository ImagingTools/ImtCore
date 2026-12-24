// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imthttp/CWebSocketConnection.h>


// Qt includes
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QRegularExpression>
#include <QtCore/QUuid>
#include <QtWebSockets/QWebSocket>

// ImtCore includes
#include <imtbase/CThreadWorkScope.h>
#include <imthttp/CHttpRequest.h>
#include <imthttp/CWebSocketServerComp.h>
#include <imthttp/IProtocolEngine.h>


namespace imthttp
{


// A frame carries the token of the sender, and the token of a server does not expire: it must not reach a log
static const QRegularExpression s_authenticationTokenExpression(QStringLiteral(R"re("(x-authentication-token|x-server-token)"\s*:\s*"[^"]*")re"), QRegularExpression::CaseInsensitiveOption);

// A client with many messages gives its thread to the others after so many of them
constexpr int s_maxMessagesAtOnce = 16;


static QString GetWebSocketSubprotocol(const QWebSocket& webSocket)
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 4, 0)
	return webSocket.subprotocol();
#else
	Q_UNUSED(webSocket);

	return QString();
#endif
}


// public methods

CWebSocketConnection::CWebSocketConnection(CWebSocketServerComp& server, QWebSocket& webSocket)
	:m_server(server),
	m_connectionId(QUuid::createUuid().toByteArray(QUuid::WithoutBraces)),
	m_remoteAddress(webSocket.peerAddress()),
	m_subprotocol(GetWebSocketSubprotocol(webSocket)),
	m_forwardedFor(webSocket.request().rawHeader(QByteArrayLiteral("X-Forwarded-For"))),
	// The last owner can be a thread of the pool, the sender lives in the thread of the server
	m_senderPtr(new CWebSocketSender(&webSocket), &QObject::deleteLater)
{
}


CWebSocketConnection::~CWebSocketConnection()
{
	ReleaseRequests();
}


QByteArray CWebSocketConnection::GetConnectionId() const
{
	return m_connectionId;
}


const QSharedPointer<CWebSocketSender>& CWebSocketConnection::GetSender() const
{
	return m_senderPtr;
}


void CWebSocketConnection::AddMessage(const QString& textMessage)
{
	MessageQueue& queue = CWebSocketServerComp::IsAnswerMessage(textMessage) ? m_answers : m_messages;

	QMutexLocker lock(&m_queueMutex);

	if (m_isClosed || textMessage.isEmpty()){
		return;
	}

	queue.messages.append(textMessage);

	ScheduleLocked(queue);
}


void CWebSocketConnection::Close()
{
	m_senderPtr->Close();

	QMutexLocker lock(&m_queueMutex);

	if (m_isClosed){
		return;
	}

	m_isClosed = true;
	m_messages.messages.clear();
	m_answers.messages.clear();

	// The requests of the subscriptions are released there
	ScheduleLocked(m_messages);
}


void CWebSocketConnection::ReleaseRequests()
{
	// Their destructors call OnRequestDestroyed on publishers, cleanly unregistering subscriptions
	const QList<CWebSocketRequest*> requests = m_subscriptionRequests;
	m_subscriptionRequests.clear();

	for (const CWebSocketRequest* requestPtr : requests){
		const QByteArray requestId = requestPtr->GetRequestId();

		delete requestPtr;

		m_server.UnregisterSender(requestId, *this);
	}
}


// private methods

void CWebSocketConnection::ScheduleLocked(MessageQueue& queue)
{
	if (queue.isProcessing){
		return;
	}

	queue.isProcessing = true;

	const CWebSocketConnectionPtr connectionPtr = shared_from_this();
	m_server.StartProcessing([connectionPtr, &queue](){ connectionPtr->ProcessQueue(queue); }, queue.isAnswers);
}


void CWebSocketConnection::ProcessQueue(MessageQueue& queue)
{
	for (int i = 0; i < s_maxMessagesAtOnce; ++i){
		QString message;
		{
			QMutexLocker lock(&m_queueMutex);

			if (queue.messages.isEmpty()){
				if (!m_isClosed){
					queue.isProcessing = false;

					return;
				}

				// The flag stays set: nothing is processed after the closing
				lock.unlock();

				if (!queue.isAnswers){
					ReleaseRequests();
				}

				return;
			}

			message = queue.messages.takeFirst();
		}

		// What a handler has taken for the message (a connection to the database) is given back after it
		imtbase::CThreadWorkScope workScope;

		ProcessTextMessage(message, queue.isAnswers);
	}

	QMutexLocker lock(&m_queueMutex);

	queue.isProcessing = false;
	if (m_isClosed || !queue.messages.isEmpty()){
		ScheduleLocked(queue);
	}
}


void CWebSocketConnection::ProcessTextMessage(const QString& textMessage, bool isAnswer)
{
	IRequestServlet* serverHandlerPtr = m_server.GetRequestServerServlet();
	IProtocolEngine* enginePtr = m_server.GetProtocolEngine();
	if ((serverHandlerPtr == nullptr) || (enginePtr == nullptr)){
		return;
	}

	imthttp::IRequestUniquePtr newRequestPtr = enginePtr->CreateRequest(*serverHandlerPtr);
	CWebSocketRequest* webSocketRequestPtr = dynamic_cast<CWebSocketRequest*>(newRequestPtr.GetPtr());
	if (webSocketRequestPtr == nullptr){
		return;
	}

	webSocketRequestPtr->SetBody(textMessage.toUtf8());
	webSocketRequestPtr->SetConnectionId(m_connectionId);
	webSocketRequestPtr->SetRemoteAddress(m_remoteAddress);
	webSocketRequestPtr->SetSubprotocol(m_subprotocol);

	if (isAnswer && (webSocketRequestPtr->GetMethodType() != CWebSocketRequest::MT_QUERY_DATA)){
		// The text only looked like an answer (it is no correct JSON): the requests of the client are processed in their queue
		QMutexLocker lock(&m_queueMutex);

		if (!m_isClosed){
			m_messages.messages.append(textMessage);

			ScheduleLocked(m_messages);
		}

		return;
	}

	QString message = QStringLiteral("Web socket text message received: %1").arg(textMessage);
	message.replace(s_authenticationTokenExpression, QStringLiteral("\"\\1\":\"***\""));
	m_server.SendVerboseMessage(message, "CWebSocketServerComp");

	ConstResponsePtr responsePtr;

	switch (webSocketRequestPtr->GetMethodType()){
	case CWebSocketRequest::MT_ERROR:
	case CWebSocketRequest::MT_KEEP_ALIVE_ACK:
		// optional ToDo: Map pong to send ping.
		return;

	case CWebSocketRequest::MT_CONNECTION_ACK:
	case CWebSocketRequest::MT_START_ACK:
	case CWebSocketRequest::MT_DATA:
	case CWebSocketRequest::MT_QUERY_DATA:{
		IRequestServlet* clientHandlerPtr = m_server.GetRequestClientServlet();
		if (clientHandlerPtr != nullptr){
			responsePtr = clientHandlerPtr->ProcessRequest(*webSocketRequestPtr);
		}
		break;
	}

	case CWebSocketRequest::MT_QUERY:
		responsePtr = ProcessQuery(*webSocketRequestPtr, textMessage);
		break;

	case CWebSocketRequest::MT_START:
	case CWebSocketRequest::MT_SUBSCRIBE:
		// The publishers keep the request until the subscription ends
		m_subscriptionRequests.append(webSocketRequestPtr);
		newRequestPtr.PopPtr();

		m_server.RegisterSender(webSocketRequestPtr->GetRequestId(), *this);

		responsePtr = serverHandlerPtr->ProcessRequest(*webSocketRequestPtr);
		break;

	case CWebSocketRequest::MT_STOP:
		responsePtr = serverHandlerPtr->ProcessRequest(*webSocketRequestPtr);

		ReleaseRequest(webSocketRequestPtr->GetQueryId());
		break;

	case CWebSocketRequest::MT_CONNECTION_INIT:{
		const QByteArray clientId = webSocketRequestPtr->GetClientId();
		if (!clientId.isEmpty()){
			m_server.RegisterSender(clientId, *this);
		}
		m_server.SetConnectionStatus(clientId);

		responsePtr = serverHandlerPtr->ProcessRequest(*webSocketRequestPtr);
		break;
	}

	default:
		responsePtr = serverHandlerPtr->ProcessRequest(*webSocketRequestPtr);
		break;
	}

	if (responsePtr.IsValid()){
		m_senderPtr->SendData(responsePtr->GetData());
	}
}


ConstResponsePtr CWebSocketConnection::ProcessQuery(const CWebSocketRequest& webSocketRequest, const QString& textMessage)
{
	IRequestServlet* serverHandlerPtr = m_server.GetRequestServerServlet();
	IProtocolEngine* httpEnginePtr = m_server.GetHttpProtocolEngine();
	if (httpEnginePtr == nullptr){
		return ConstResponsePtr();
	}

	IRequestUniquePtr requestPtr = httpEnginePtr->CreateRequest(*serverHandlerPtr);
	CHttpRequest* httpRequestPtr = dynamic_cast<CHttpRequest*>(requestPtr.GetPtr());
	if (httpRequestPtr == nullptr){
		return ConstResponsePtr();
	}

	httpRequestPtr->SetRemoteAddress(m_remoteAddress);

	const QByteArray queryRequestId = webSocketRequest.GetQueryId();

	const QJsonObject object = QJsonDocument::fromJson(textMessage.toUtf8()).object();
	const QByteArray body = object.value("payload").toObject().value("data").toString().toUtf8();

	const QJsonObject headers = object.value("headers").toObject();
	for (auto iter = headers.constBegin(); iter != headers.constEnd(); ++iter){
		const QByteArray headerId = iter.key().toUtf8().toLower();

		// The client writes the headers of a message; the forwarded address is the one a proxy set on the upgrade request
		if (headerId == QByteArrayLiteral("x-forwarded-for")){
			continue;
		}

		httpRequestPtr->SetHeader(headerId, iter.value().toString().toUtf8());
	}

	if (!m_forwardedFor.isEmpty()){
		httpRequestPtr->SetHeader(QByteArrayLiteral("x-forwarded-for"), m_forwardedFor);
	}

	// Correlate the HTTP response with the WS query id (agent CWebSocketClientComp
	// waits for type=query_data with this id).
	if (!queryRequestId.isEmpty()){
		httpRequestPtr->SetHeader(QByteArrayLiteral("id"), queryRequestId);
	}
	httpRequestPtr->SetBody(body);
	httpRequestPtr->SetConnectionId(m_connectionId);
	httpRequestPtr->SetMethodType(CHttpRequest::MT_POST);
	httpRequestPtr->SetCommandId("/" + m_server.GetProductId() + "/graphql");

	// The request belongs to the handler
	const ConstResponsePtr responsePtr = serverHandlerPtr->ProcessRequest(*requestPtr.PopInterfacePtr());
	if (!responsePtr.IsValid()){
		return ConstResponsePtr();
	}

	QByteArray data = responsePtr->GetData();
	if (!queryRequestId.isEmpty()){
		data = QByteArrayLiteral("{\"type\":\"query_data\",\"id\":\"")
					+ queryRequestId
					+ QByteArrayLiteral("\",\"payload\":")
					+ (data.isEmpty() ? QByteArrayLiteral("{}") : data)
					+ QByteArrayLiteral("}");
	}

	m_senderPtr->SendData(data);

	return ConstResponsePtr();
}


void CWebSocketConnection::ReleaseRequest(const QByteArray& subscriptionId)
{
	for (int i = int(m_subscriptionRequests.size()) - 1; i >= 0; --i){
		if (m_subscriptionRequests[i]->GetQueryId() == subscriptionId){
			const CWebSocketRequest* requestPtr = m_subscriptionRequests.takeAt(i);
			const QByteArray requestId = requestPtr->GetRequestId();

			delete requestPtr;

			m_server.UnregisterSender(requestId, *this);
		}
	}
}


} // namespace imthttp
