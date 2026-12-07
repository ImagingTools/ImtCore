// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtrest/CWebSocketThread.h>


// Qt includes
#include <QtCore/QCoreApplication>
#include <QtCore/QMutableListIterator>
#include <QtCore/QRegularExpression>
#include <QtCore/QUuid>

// ImtCore includes
#include <imtrest/IProtocolEngine.h>
#include <imtrest/CWebSocketServerComp.h>
#include <imtrest/CWebSocketRequest.h>
#include <imtrest/CHttpRequest.h>


namespace imtrest
{


// A frame carries the token of the sender, and the token of a server does not expire: it must not reach a log
static const QRegularExpression s_authenticationTokenExpression(QStringLiteral(R"re("(x-authentication-token|x-server-token)"\s*:\s*"[^"]*")re"), QRegularExpression::CaseInsensitiveOption);



CWebSocketThread::CWebSocketThread(CWebSocketServerComp* parent)
	:QThread(parent),
	m_status(ST_START)
{
	qRegisterMetaType<ConstResponsePtr>("ConstResponsePtr");

	m_connectionId = QUuid::createUuid().toByteArray(QUuid::WithoutBraces);

	m_server = parent;

	m_enginePtr = m_server->GetProtocolEngine();

	m_httpEnginePtr = m_server->GetHttpProtocolEngine();
	m_requestServerHandlerPtr = m_server->GetRequestServerServlet();
	m_requestClientHandlerPtr = m_server->GetRequestClientServlet();
	m_productId = m_server->GetProductId();

	m_receiver.moveToThread(this);

	connect(this, &CWebSocketThread::TextMessageReceived,
			&m_receiver, [this](const QString& msg) {
				OnWebSocketTextMessage(msg); // worker-thread
			}, Qt::QueuedConnection);

	connect(this, &CWebSocketThread::SocketDisconnected,
			&m_receiver, [this]() {
				OnSocketDisconnected(); // worker-thread
			}, Qt::QueuedConnection);

	connect(this, &CWebSocketThread::SocketError,
			&m_receiver, [this](QAbstractSocket::SocketError error) {
				OnError(error); // worker-thread
			}, Qt::QueuedConnection);

	connect(this, &CWebSocketThread::SendTextMessage, this, &CWebSocketThread::OnSendTextMessage);
}


void CWebSocketThread::SetWebSocket(QWebSocket* webSocketPtr)
{
	// A finished thread is reused for the next connection, and Qt keeps the events still posted to it for
	// its next run. Messages of the previous socket processed then would be answered through the new one:
	// the new client got the previous client's subscription data and its own answers went one connection late.
	QCoreApplication::removePostedEvents(&m_receiver);
	m_pendingMessages.clear();
	m_isProcessingMessage = false;

	{
		QMutexLocker lock(&m_socketMutex);

		m_socket = webSocketPtr;
	}

	start();
}


const QWebSocket* CWebSocketThread::GetWebSocket() const
{
	QMutexLocker lock(&m_socketMutex);

	return m_socket;
}


void CWebSocketThread::SetSocketStatus(Status socketStatus)
{
	QMutexLocker lock(&m_statusMutex);

	m_status = socketStatus;
}


CWebSocketThread::Status CWebSocketThread::GetSocketStatus()
{
	return m_status;
}


QByteArray CWebSocketThread::GetConnectionId() const
{
	return m_connectionId;
}


bool CWebSocketThread::IsSecureConnection() const
{
	return m_isSecureConnection;
}


void CWebSocketThread::EnableSecureConnection(bool isSecureConnection)
{
	m_isSecureConnection = isSecureConnection;
}


void CWebSocketThread::run()
{
	QPointer<QWebSocket> webSocketPtr = GetValidWebSocket();
	if (webSocketPtr.isNull()){
		return;
	}

	// connect(webSocketPtr.data(), &QWebSocket::binaryMessageReceived, this, &CWebSocketThread::OnWebSocketBinaryMessage);
	// connect(webSocketPtr.data(), &QWebSocket::disconnected, this, &CWebSocketThread::OnSocketDisconnected);

	exec();

	// The server that is destroyed quits the loop of a connected client: its subscriptions are released while the server waits
	ReleaseRequests();
}


// public slots

void CWebSocketThread::OnWebSocketTextMessage(const QString& textMessage)
{
	// Queue the message and process it (plus anything queued while we work) in a
	// single flat drain loop. If we are re-entered while a previous message is
	// still being processed - which happens because ProcessTextMessage() can
	// block in a nested QEventLoop during synchronous JWT validation, and that
	// loop keeps dispatching queued TextMessageReceived events on this thread -
	// we must not process here: that would recurse per message and overflow the
	// stack. Instead the already-running drain loop below will pick it up once
	// the blocking call returns, keeping the call stack depth bounded.
	m_pendingMessages.append(textMessage);
	if (m_isProcessingMessage){
		return;
	}

	m_isProcessingMessage = true;
	while (!m_pendingMessages.isEmpty()){
		ProcessTextMessage(m_pendingMessages.takeFirst());
	}
	m_isProcessingMessage = false;
}


void CWebSocketThread::ProcessTextMessage(const QString& textMessage)
{
	if (m_requestServerHandlerPtr == nullptr || m_server == nullptr || textMessage.isEmpty()){
		return;
	}

	QPointer<QWebSocket> webSocketPtr = GetValidWebSocket();
	if (webSocketPtr.isNull()){
		return;
	}

	QString message = QStringLiteral("Web socket text message received: %1").arg(textMessage);
	message.replace(s_authenticationTokenExpression, QStringLiteral("\"\\1\":\"***\""));
	m_server->SendVerboseMessage(message, "CWebSocketServerComp");

	imtrest::IRequestUniquePtr newRequestPtr = m_enginePtr->CreateRequest(*m_requestServerHandlerPtr);
	if (newRequestPtr.IsValid()){
		bool isRequestSaved = false;
		CWebSocketRequest* webSocketRequest = dynamic_cast<CWebSocketRequest*>(newRequestPtr.GetPtr());
		if (webSocketRequest == nullptr){
			return;
		}

		webSocketRequest->SetBody(textMessage.toUtf8());
		webSocketRequest->SetConnectionId(m_connectionId);
		webSocketRequest->SetRemoteAddress(webSocketPtr->peerAddress());
#if QT_VERSION >= QT_VERSION_CHECK(6, 4, 0)
		webSocketRequest->SetSubprotocol(webSocketPtr->subprotocol());
#endif

		imtrest::CWebSocketRequest::MethodType methodType = webSocketRequest->GetMethodType();
		if (methodType == CWebSocketRequest::MT_START || methodType == CWebSocketRequest::MT_SUBSCRIBE){
			newRequestPtr.PopPtr();
			isRequestSaved = true;
			if (m_server != nullptr && !webSocketPtr.isNull()){
				m_server->RegisterSender(webSocketRequest->GetRequestId(), webSocketPtr.data());
			}
		}

		QByteArray clientId = webSocketRequest->GetClientId();
		imtrest::ConstResponsePtr responsePtr;

		if (
			methodType == CWebSocketRequest::MT_CONNECTION_ACK ||
			methodType == CWebSocketRequest::MT_START_ACK ||
			methodType == CWebSocketRequest::MT_DATA ||
			methodType == CWebSocketRequest::MT_ERROR ||
			methodType == CWebSocketRequest::MT_QUERY_DATA){
			if (methodType == CWebSocketRequest::MT_ERROR){
				return;
			}
			if (m_requestClientHandlerPtr != nullptr){
				responsePtr = m_requestClientHandlerPtr->ProcessRequest(*webSocketRequest);
			}
		}
		else if (methodType == CWebSocketRequest::MT_KEEP_ALIVE_ACK){
			// optional ToDo: Map pong to send ping.
			return;
		}
		else {
			if (methodType == CWebSocketRequest::MT_CONNECTION_INIT){
				if (!clientId.isEmpty() && !webSocketPtr.isNull()){
					m_server->RegisterSender(clientId, webSocketPtr.data());
				}
				m_server->SetConnectionStatus(clientId);
			}

			if (methodType == CWebSocketRequest::MT_QUERY){
				if (m_httpEnginePtr != nullptr){
					imtrest::IRequestUniquePtr requestPtr = m_httpEnginePtr->CreateRequest(*m_requestServerHandlerPtr);
					CHttpRequest* newHttpRequestPtr = dynamic_cast<CHttpRequest*>(requestPtr.GetPtr());
					if (newHttpRequestPtr != nullptr){
						newHttpRequestPtr->SetRemoteAddress(webSocketPtr->peerAddress());
						const QByteArray queryRequestId = webSocketRequest->GetRequestId();
						if (!queryRequestId.isEmpty() && !webSocketPtr.isNull()){
							m_server->RegisterSender(queryRequestId, webSocketPtr.data());
						}
	
						QJsonDocument document = QJsonDocument::fromJson(textMessage.toUtf8());
						QJsonObject object = document.object();
						QByteArray body = object.value("payload").toObject().value("data").toString().toUtf8();
	
						QJsonObject headers = object.value("headers").toObject();
						for (QString& key: headers.keys()){
							const QByteArray headerId = key.toUtf8().toLower();

							// The client writes the headers of a message; the forwarded address is the one a proxy set on the upgrade request
							if (headerId == QByteArrayLiteral("x-forwarded-for")){
								continue;
							}

							newHttpRequestPtr->SetHeader(headerId, headers.value(key).toString().toUtf8());
						}

						const QByteArray forwardedFor = webSocketPtr->request().rawHeader(QByteArrayLiteral("X-Forwarded-For"));
						if (!forwardedFor.isEmpty()){
							newHttpRequestPtr->SetHeader(QByteArrayLiteral("x-forwarded-for"), forwardedFor);
						}

						// Correlate the HTTP response with the WS query id (agent CWebSocketClientComp
						// waits for type=query_data with this id).
						if (!queryRequestId.isEmpty()){
							newHttpRequestPtr->SetHeader(QByteArrayLiteral("id"), queryRequestId);
						}
						newHttpRequestPtr->SetBody(body);
						newHttpRequestPtr->SetConnectionId(m_connectionId);
						newHttpRequestPtr->SetMethodType(CHttpRequest::MT_POST);
						newHttpRequestPtr->SetCommandId("/" + m_productId + "/graphql");
	
						responsePtr = m_requestServerHandlerPtr->ProcessRequest(*requestPtr.PopInterfacePtr());
					}
				}
			}
			else{
				responsePtr = m_requestServerHandlerPtr->ProcessRequest(*webSocketRequest);
			}
		}

		if (responsePtr.IsValid()){
			QByteArray data = responsePtr->GetData();
			if (methodType == CWebSocketRequest::MT_QUERY){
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
			emit SendTextMessage(data);
		}

		if (isRequestSaved){
			m_requestList.append(webSocketRequest);
		}
	}
}


// private slots

void CWebSocketThread::OnSocketDisconnected()
{
	// The subscriptions are unregistered before the QWebSocket is destroyed
	ReleaseRequests();

	{
		QMutexLocker lock(&m_socketMutex);

		m_socket = nullptr;
	}

	// Whatever the closed socket still had queued has nobody left to answer.
	m_pendingMessages.clear();

	exit();
}


void CWebSocketThread::OnWebSocketBinaryMessage(const QByteArray& dataMessage)
{
	if (m_server == nullptr){
		return;
	}

	QString message = QStringLiteral("Web socket binary message received: '%1'").arg(dataMessage);
	m_server->SendInfoMessage(0, message, "CWebSocketServerComp");
}


void CWebSocketThread::OnError(QAbstractSocket::SocketError error)
{
	if (error == QAbstractSocket::RemoteHostClosedError) {
		// This is a normal disconnect. Let the 'disconnected()' signal handle the cleanup.
		return;
	}

	QWebSocket* webSocketPtr = dynamic_cast<QWebSocket*>(sender());
	if (webSocketPtr != nullptr && m_server != nullptr){
		QString errorMessage = QStringLiteral("Web socket server error: '%1'").arg(webSocketPtr->errorString());

		m_server->SendErrorMessage(0, errorMessage, "CWebSocketServerComp");
	}
}


void CWebSocketThread::OnTimeout()
{
	QPointer<QWebSocket> webSocketPtr = GetValidWebSocket();
	if (webSocketPtr.isNull()){
		return;
	}
	webSocketPtr->sendTextMessage(QStringLiteral(R"({"type": "ka"})"));
}


void CWebSocketThread::ReleaseRequests()
{
	// Their destructors call OnRequestDestroyed on publishers, cleanly unregistering subscriptions
	qDeleteAll(m_requestList);
	m_requestList.clear();
}


QPointer<QWebSocket> CWebSocketThread::GetValidWebSocket() const
{
	QPointer<QWebSocket> webSocketPtr;
	{
		QMutexLocker lock(&m_socketMutex);

		webSocketPtr = m_socket;
	}

	if (webSocketPtr.isNull() || !webSocketPtr->isValid()){
		return {};
	}

	return webSocketPtr;
}


void CWebSocketThread::OnAcceptError(QAbstractSocket::SocketError /*socketError*/)
{
	QWebSocketServer* webSocketServerPtr = qobject_cast<QWebSocketServer*>(sender());
	Q_ASSERT(webSocketServerPtr != nullptr);

	webSocketServerPtr->resumeAccepting();
}


void CWebSocketThread::OnSslErrors(const QList<QSslError> &errors)
{
	if (m_server == nullptr){
		return;
	}

	QString errorMessage;

	for (const QSslError& error: errors){
		if (!errorMessage.isEmpty()){
			errorMessage += " ";
		}
		errorMessage += error.errorString();
	}
	errorMessage.prepend(QStringLiteral("Web socket server SSL-errors: "));

	m_server->SendErrorMessage(0, errorMessage, "CWebSocketServerComp");
	qDebug() << errorMessage << __func__;
}


void CWebSocketThread::OnSendTextMessage(const QByteArray& data) const
{
	QPointer<QWebSocket> webSocketPtr;
	{
		QMutexLocker lock(&m_socketMutex);

		webSocketPtr = m_socket;
	}

	if (!webSocketPtr.isNull()){
		webSocketPtr->sendTextMessage(data);
	}
}


} // namespace imtrest
