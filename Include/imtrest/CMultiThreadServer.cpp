// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtrest/CMultiThreadServer.h>


// Qt includes
#include <QtCore/QCoreApplication>
#include <QtCore/QDebug>
#include <QtCore/QMutableListIterator>
#include <QtNetwork/QTcpSocket>

// ImtCore includes
#include <imtrest/IProtocolEngine.h>
#include <imtrest/ITransport.h>
#include <imtrest/CConnectionTimeoutBehavior.h>
#include <imtrest/CHttpResponse.h>
#include <imtrest/CHttpSender.h>
#include <imtrest/IStreamingResponse.h>


namespace
{


/**
	Close a connection that is not served: the client is not left waiting for an answer.
*/
void CloseSocketDescriptor(qintptr socketDescriptor)
{
	QTcpSocket socket;
	if (socket.setSocketDescriptor(socketDescriptor)){
		socket.abort();
	}
}


} // namespace


namespace imtrest
{


CMultiThreadServer::CMultiThreadServer(CTcpServerComp* rootServer)
#if QT_VERSION >= 0x060400
	:QSslServer(rootServer),
#else
	:QTcpServer(rootServer),
#endif
	m_rootServer(*rootServer),
	m_threadSocketListGuard(QReadWriteLock::Recursive),
	m_isActive(true),
	m_isSecureConnection(false)
{
	connect(QCoreApplication::instance(), &QCoreApplication::aboutToQuit, this, &CMultiThreadServer::ShutdownServer, Qt::DirectConnection);
}


CMultiThreadServer::~CMultiThreadServer()
{
	ShutdownServer();
}


imtrest::IRequestServlet* CMultiThreadServer::GetRequestServlet()
{
	return m_rootServer.GetRequestServlet();
}


imtrest::IProtocolEngine* CMultiThreadServer::GetProtocolEngine()
{
	return m_rootServer.GetProtocolEngine();
}


imtrest::IWebSocketUpgradeHandler* CMultiThreadServer::GetWebSocketUpgradeHandler()
{
	return m_rootServer.GetWebSocketUpgradeHandler();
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


// reimplemented (imtrest::IResponseDispatcher)

bool CMultiThreadServer::SendResponse(const QByteArray& requestId, ConstResponsePtr& response) const
{
	if (!response.IsValid()){
		return false;
	}

	QReadLocker threadListLock(&m_threadSocketListGuard);

	for (CSocketThread* socket : m_threadSocketList){
		if ((socket != nullptr) && (socket->GetRequestId() == requestId)){
			// The body of a streaming response is read by parts in the thread of the connection, only its head is built here
			if (dynamic_cast<const IStreamingResponse*>(response.GetPtr()) != nullptr){
				return socket->SendStreamingResponse(
							response,
							socket->IsConnectionClosing(),
							socket->IsResponseBodyOmitted(),
							socket->IsChunkedResponseAllowed());
			}

			QByteArray data;

			const auto* httpResponsePtr = dynamic_cast<const CHttpResponse*>(response.GetPtr());
			if (httpResponsePtr != nullptr){
				CHttpSender::ResponseOptions options;
				options.isConnectionClosing = socket->IsConnectionClosing();
				options.isBodyOmitted = socket->IsResponseBodyOmitted();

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

			return socket->SendData(data);
		}
	}

	return false;
}


bool CMultiThreadServer::SendRequest(const QByteArray& requestId, ConstRequestPtr& request) const
{
	Q_UNUSED(requestId)
	Q_UNUSED(request)

	// Sending outbound requests is not supported over this response-oriented socket transport
	// (matches the previous behavior, where the underlying transport only ever accepted responses).
	return false;
}


void CMultiThreadServer::Disconnected(QByteArray requestId)
{
	QWriteLocker threadListLock(&m_threadSocketListGuard);

	QMutableListIterator threadSocketIterator(m_threadSocketList);
	while(threadSocketIterator.hasNext()){
		QPointer<CSocketThread>& socketPtr = threadSocketIterator.next();
		if(socketPtr.isNull()){
			// socket is already removed. Stop tracking and go to next
			threadSocketIterator.remove();

			continue;
		}
		if (socketPtr->GetRequestId() == requestId){
			socketPtr->quit();
			socketPtr->wait();
			socketPtr->deleteLater();
			threadSocketIterator.remove();
		}
	}

	// The stopped server starts no thread: the waiting connections are closed by ShutdownServer()
	if (!m_isActive || m_descriptorList.isEmpty()){
		return;
	}

	qintptr descriptor = PopSocketDescriptor();
	auto* threadSocket = new CSocketThread(descriptor, m_isSecureConnection, m_sslConfiguration, this);

	m_threadSocketList.append(threadSocket);

	// The signal comes from the thread of the connection. A direct call would run in that thread: it would wait for itself, delete its
	// own running thread and create the next thread there, with this object as the parent that lives in another thread.
	connect(threadSocket, &CSocketThread::SocketDisconnected, this, &CMultiThreadServer::Disconnected, Qt::QueuedConnection);

	threadSocket->start();
}


void CMultiThreadServer::ShutdownServer()
{
	m_isActive = false;

	QWriteLocker threadListLock(&m_threadSocketListGuard);

	QMutableListIterator threadSocketIterator(m_threadSocketList);
	while(threadSocketIterator.hasNext()){
		QPointer<CSocketThread>& socketPtr = threadSocketIterator.next();
		if(!socketPtr.isNull()){
			socketPtr->quit();
			socketPtr->wait();
			socketPtr->deleteLater();
		}

		threadSocketIterator.remove();
	}

	QMutexLocker lock(&m_descriptorListMutex);

	for (qintptr socketDescriptor : std::as_const(m_descriptorList)){
		CloseSocketDescriptor(socketDescriptor);
	}

	m_descriptorList.clear();
}


void CMultiThreadServer::AddSocketDescriptor(qintptr socketDescriptor)
{
	QMutexLocker lock(&m_descriptorListMutex);

	m_descriptorList << socketDescriptor;
}


qintptr CMultiThreadServer::PopSocketDescriptor()
{
	QMutexLocker lock(&m_descriptorListMutex);

	Q_ASSERT(!m_descriptorList.isEmpty());

	qintptr retVal = m_descriptorList.front();

	m_descriptorList.pop_front();

	return retVal;
}


void CMultiThreadServer::incomingConnection(qintptr socketDescriptor)
{
	if (!m_isActive){
		CloseSocketDescriptor(socketDescriptor);

		return;
	}

	QWriteLocker threadListLock(&m_threadSocketListGuard);

	AddSocketDescriptor(socketDescriptor);

	CSocketThread* threadSocket = nullptr;

	if (threadSocket == nullptr){
		int threadsLimit = m_rootServer.GetThreadsLimit();
		if (threadsLimit < 1){
			threadsLimit = 1;
		}

		if (m_threadSocketList.count() < threadsLimit){
			// Every new connection will be run in a newly created thread
			qintptr descriptor = PopSocketDescriptor();

			threadSocket = new CSocketThread(descriptor, m_isSecureConnection, m_sslConfiguration, this);
			connect(threadSocket, &CSocketThread::SocketDisconnected, this, &CMultiThreadServer::Disconnected, Qt::QueuedConnection);

			m_threadSocketList.append(threadSocket);

			threadSocket->start();
		}
	}
}


} // namespace imtrest


