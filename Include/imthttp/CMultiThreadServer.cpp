// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imthttp/CMultiThreadServer.h>


// Qt includes
#include <QtCore/QCoreApplication>
#include <QtCore/QDebug>
#include <QtNetwork/QTcpSocket>

// ImtCore includes
#include <imthttp/IProtocolEngine.h>
#include <imthttp/ITransport.h>
#include <imthttp/CConnectionTimeoutBehavior.h>
#include <imthttp/CHttpResponse.h>
#include <imthttp/CHttpSender.h>
#include <imthttp/IStreamingResponse.h>


namespace imthttp
{


// A thread does only the reading, the parsing and the writing of the data: more of them than cores are useless, but one of them can be
// busy with the encryption of a big response
constexpr int s_minThreadCount = 4;

// The clients that wait to be accepted: after a restart of the server all of them connect again at once
constexpr int s_listenBacklogSize = 1000;


CMultiThreadServer::CMultiThreadServer(CTcpServerComp* rootServer)
#if QT_VERSION >= 0x060400
	:QSslServer(rootServer),
#else
	:QTcpServer(rootServer),
#endif
	m_rootServer(*rootServer),
	m_acceptedConnectionsLimit(maxPendingConnections()),
	m_isActive(true),
	m_isSecureConnection(false)
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 3, 0)
	setListenBacklogSize(s_listenBacklogSize);
#endif

	connect(QCoreApplication::instance(), &QCoreApplication::aboutToQuit, this, &CMultiThreadServer::ShutdownServer, Qt::DirectConnection);
}


CMultiThreadServer::~CMultiThreadServer()
{
	ShutdownServer();
}


imthttp::IRequestServlet* CMultiThreadServer::GetRequestServlet()
{
	return m_rootServer.GetRequestServlet();
}


imthttp::IProtocolEngine* CMultiThreadServer::GetProtocolEngine()
{
	return m_rootServer.GetProtocolEngine();
}


CConnectionTimeoutConfig CMultiThreadServer::GetConnectionTimeoutConfig() const
{
	return m_rootServer.GetConnectionTimeoutConfig();
}


qint64 CMultiThreadServer::GetWriteHighWatermark() const
{
	return m_rootServer.GetWriteHighWatermark();
}


bool CMultiThreadServer::IsSecureConnection() const
{
	return m_isSecureConnection;
}


void CMultiThreadServer::EnableSecureConnection(bool isSecureConnection)
{
	m_isSecureConnection = isSecureConnection;
}


void CMultiThreadServer::SetSslConfiguration(const QSslConfiguration& sslConfiguration)
{
	if (!m_isSecureConnection){
		SendErrorMessage(0, "Unable to set sslconfiguration. Server configured in non secure mode!");
		I_CRITICAL();

		return;
	}

	if (BaseClass::isListening()){
		SendCriticalMessage(0, "Unable to set sslconfiguration. Server is running!");
		I_CRITICAL();

		return;
	}

	m_sslConfiguration = sslConfiguration;
}


QSslConfiguration CMultiThreadServer::GetSslConfiguration() const
{
	return m_sslConfiguration;
}


void CMultiThreadServer::RegisterRequest(const QByteArray& requestId, const CTcpConnection& connection)
{
	QWriteLocker locker(&m_requestConnectionsLock);

	m_requestConnections.insert(requestId, &connection);
}


void CMultiThreadServer::UnregisterRequest(const QByteArray& requestId, const CTcpConnection& connection)
{
	QWriteLocker locker(&m_requestConnectionsLock);

	const auto found = m_requestConnections.constFind(requestId);
	if ((found != m_requestConnections.cend()) && (found.value() == &connection)){
		m_requestConnections.erase(found);
	}
}


int CMultiThreadServer::GetConnectionCount() const
{
	return int(m_connections.size());
}


void CMultiThreadServer::CloseSocketDescriptor(qintptr socketDescriptor)
{
	QTcpSocket socket;
	if (socket.setSocketDescriptor(socketDescriptor)){
		socket.abort();
	}
}


// reimplemented (imthttp::IResponseDispatcher)

bool CMultiThreadServer::SendResponse(const QByteArray& requestId, ConstResponsePtr& response) const
{
	if (!response.IsValid()){
		return false;
	}

	CHttpSender::ResponseOptions options;
	bool isChunkedAllowed = false;
	{
		QReadLocker locker(&m_requestConnectionsLock);

		const CTcpConnection* connectionPtr = m_requestConnections.value(requestId, nullptr);
		if (connectionPtr == nullptr){
			return false;
		}

		options.isConnectionClosing = connectionPtr->IsConnectionClosing();
		options.isBodyOmitted = connectionPtr->IsResponseBodyOmitted();
		isChunkedAllowed = connectionPtr->IsChunkedResponseAllowed();
	}

	// The response is built without the lock: a big one would stop all the connections meanwhile. The hints belong to the request that is
	// being processed, they do not change before its response.
	// The body of a streaming response is read by parts in the thread of the connection, only its head is built here
	const bool isStreaming = (dynamic_cast<const IStreamingResponse*>(response.GetPtr()) != nullptr);
	QByteArray data;

	if (!isStreaming){
		const auto* httpResponsePtr = dynamic_cast<const CHttpResponse*>(response.GetPtr());
		if (httpResponsePtr != nullptr){
			if (!CHttpSender::BuildResponseData(*response, data, options)){
				// The response cannot be built, for example the engine does not know its status. The client still gets
				// a response, otherwise it waits for it and the connection does not accept the next request.
				qWarning() << "The response cannot be built, the status code is" << response->GetStatusCode();

				data = CConnectionTimeoutBehavior::CreateHttpInternalServerErrorResponse(QDateTime::currentDateTimeUtc(), options.isConnectionClosing);
			}
		}
		else{
			data = response->GetData();
		}
	}

	// A connection removes itself from the list before it is deleted, so it exists while the lock is held
	QReadLocker locker(&m_requestConnectionsLock);

	const CTcpConnection* connectionPtr = m_requestConnections.value(requestId, nullptr);
	if (connectionPtr == nullptr){
		return false;
	}

	if (isStreaming){
		return connectionPtr->SendStreamingResponse(response, options.isConnectionClosing, options.isBodyOmitted, isChunkedAllowed);
	}

	return connectionPtr->SendData(data);
}


bool CMultiThreadServer::SendRequest(const QByteArray& requestId, ConstRequestPtr& request) const
{
	Q_UNUSED(requestId)
	Q_UNUSED(request)

	// Sending outbound requests is not supported over this response-oriented socket transport
	// (matches the previous behavior, where the underlying transport only ever accepted responses).
	return false;
}


// public slots

void CMultiThreadServer::ShutdownServer()
{
	m_isActive = false;

	// The connections are deleted in their threads, as their sockets need it
	QHash<QThread*, QList<CTcpConnection*>> connections;
	for (CTcpConnection* connectionPtr : std::as_const(m_connections)){
		connections[connectionPtr->thread()].append(connectionPtr);
	}

	m_connections.clear();

	for (QThread* threadPtr : std::as_const(m_threads)){
		const QList<CTcpConnection*> threadConnections = connections.value(threadPtr);
		if (threadConnections.isEmpty()){
			threadPtr->quit();
		}
		else{
			// The object of the call is not one of the deleted ones
			QObject* contextPtr = new QObject();
			contextPtr->moveToThread(threadPtr);

			QMetaObject::invokeMethod(contextPtr, [threadConnections, threadPtr, contextPtr](){
				qDeleteAll(threadConnections);

				contextPtr->deleteLater();

				threadPtr->quit();
			}, Qt::QueuedConnection);
		}
	}

	for (QThread* threadPtr : std::as_const(m_threads)){
		threadPtr->wait();

		delete threadPtr;
	}

	m_threads.clear();
}


// protected methods

// reimplemented (QTcpServer)

void CMultiThreadServer::incomingConnection(qintptr socketDescriptor)
{
	// At the limit nothing is accepted, it is checked for the case that Qt does it nevertheless
	if (!m_isActive || (m_connections.size() >= m_rootServer.GetConnectionsLimit())){
		CloseSocketDescriptor(socketDescriptor);

		return;
	}

	StartConnection(socketDescriptor);

	// The next clients stay in the queue of the system, that is limited (s_listenBacklogSize): they take nothing of this process.
	// QTcpServer::pauseAccepting() alone does not end the loop of Qt that accepts all waiting clients, the limit of 0 does
	if (m_connections.size() >= m_rootServer.GetConnectionsLimit()){
		setMaxPendingConnections(0);
		pauseAccepting();
	}
}


// private methods

void CMultiThreadServer::StartConnection(qintptr socketDescriptor)
{
	CTcpConnection* connectionPtr = new CTcpConnection(socketDescriptor, m_isSecureConnection, m_sslConfiguration, *this);
	connectionPtr->moveToThread(GetNextThread());

	m_connections.insert(connectionPtr);

	// The signal comes from the thread of the connection, the connections belong to the thread of the server
	connect(connectionPtr, &CTcpConnection::Finished, this, [this, connectionPtr](){ OnConnectionFinished(connectionPtr); }, Qt::QueuedConnection);

	QMetaObject::invokeMethod(connectionPtr, [connectionPtr](){ connectionPtr->Start(); }, Qt::QueuedConnection);
}


void CMultiThreadServer::OnConnectionFinished(CTcpConnection* connectionPtr)
{
	// The connections of the stopped server are deleted already
	if (!m_connections.remove(connectionPtr)){
		return;
	}

	connectionPtr->deleteLater();

	if ((maxPendingConnections() == 0) && (m_connections.size() < m_rootServer.GetConnectionsLimit())){
		setMaxPendingConnections(m_acceptedConnectionsLimit);

		if (m_isActive && isListening()){
			resumeAccepting();
		}
	}
}


QThread* CMultiThreadServer::GetNextThread()
{
	const int threadCount = qBound(1, m_rootServer.GetThreadsLimit(), qMax(s_minThreadCount, QThread::idealThreadCount()));
	if (m_threads.size() < threadCount){
		QThread* threadPtr = new QThread(this);
		threadPtr->setObjectName(QStringLiteral("Connections %1").arg(m_threads.size() + 1));
		threadPtr->start();

		m_threads.append(threadPtr);

		return threadPtr;
	}

	m_nextThreadIndex = (m_nextThreadIndex + 1) % int(m_threads.size());

	return m_threads[m_nextThreadIndex];
}


} // namespace imthttp


