// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imthttp/CTcpConnection.h>


// Qt includes
#include <QtCore/QMutexLocker>

// ImtCore includes
#include <imthttp/IProtocolEngine.h>
#include <imthttp/ITransport.h>
#include <imthttp/CMultiThreadServer.h>


namespace imthttp
{


CTcpConnection::CTcpConnection(qintptr socketDescriptor, bool isSecureConnection, const QSslConfiguration& sslConfiguration, CMultiThreadServer& server)
	:m_server(server),
	m_socketDescriptor(socketDescriptor),
	m_isSecureConnection(isSecureConnection),
	m_sslConfiguration(sslConfiguration),
	m_enginePtr(server.GetProtocolEngine()),
	m_requestHandlerPtr(server.GetRequestServlet()),
	m_isConnectionClosing(false),
	m_isResponseBodyOmitted(false),
	m_isChunkedResponseAllowed(false)
{
}


CTcpConnection::~CTcpConnection()
{
	// First: from now on no other thread gets this object for a response
	m_server.UnregisterRequest(GetRequestId(), *this);

	m_isFinished = true;
	m_socket.Reset();
}


QByteArray CTcpConnection::GetRequestId() const
{
	QMutexLocker lock(&m_requestIdMutex);

	return m_requestId;
}


void CTcpConnection::Start()
{
	if (m_enginePtr == nullptr){
		CMultiThreadServer::CloseSocketDescriptor(m_socketDescriptor);

		Finish();

		return;
	}

	m_socket.SetPtr(new CSocket(this, CreateRequest().PopInterfacePtr(), m_isSecureConnection, m_sslConfiguration, m_socketDescriptor));

	bool retVal = connect(this, &CTcpConnection::OnSendResponse, m_socket.GetPtr(), &CSocket::OnSendResponse, Qt::QueuedConnection);
	Q_ASSERT(retVal);

	retVal = connect(this, &CTcpConnection::OnSendStreamingResponse, m_socket.GetPtr(), &CSocket::OnSendStreamingResponse, Qt::QueuedConnection);
	Q_ASSERT(retVal);
}


void CTcpConnection::Finish()
{
	if (!m_isFinished){
		m_isFinished = true;

		Q_EMIT Finished();
	}
}


imthttp::IRequestServlet* CTcpConnection::GetRequestServlet()
{
	return m_requestHandlerPtr;
}


CConnectionTimeoutConfig CTcpConnection::GetConnectionTimeoutConfig() const
{
	return m_server.GetConnectionTimeoutConfig();
}


qint64 CTcpConnection::GetWriteHighWatermark() const
{
	return m_server.GetWriteHighWatermark();
}


QByteArray CTcpConnection::GetProtocolTypeId() const
{
	return (m_enginePtr != nullptr) ? m_enginePtr->GetProtocolTypeId() : QByteArray();
}


void CTcpConnection::SetResponseHints(bool isConnectionClosing, bool isBodyOmitted, bool isChunkedAllowed)
{
	m_isConnectionClosing = isConnectionClosing;
	m_isResponseBodyOmitted = isBodyOmitted;
	m_isChunkedResponseAllowed = isChunkedAllowed;
}


bool CTcpConnection::IsConnectionClosing() const
{
	return m_isConnectionClosing;
}


bool CTcpConnection::IsResponseBodyOmitted() const
{
	return m_isResponseBodyOmitted;
}


bool CTcpConnection::IsChunkedResponseAllowed() const
{
	return m_isChunkedResponseAllowed;
}


bool CTcpConnection::SendStreamingResponse(const ConstResponsePtr& response, bool isConnectionClosing, bool isBodyOmitted, bool isChunkedAllowed) const
{
	if (!response.IsValid()){
		return false;
	}

	Q_EMIT OnSendStreamingResponse(response, isConnectionClosing, isBodyOmitted, isChunkedAllowed);

	return true;
}


imthttp::IRequestUniquePtr CTcpConnection::CreateRequest() const
{
	if (m_enginePtr == nullptr){
		return nullptr;
	}

	imthttp::IRequestUniquePtr newRequestPtr = m_enginePtr->CreateRequest(*this);
	if (newRequestPtr.IsValid()){
		const QByteArray requestId = newRequestPtr->GetRequestId();
		QByteArray previousRequestId;
		{
			QMutexLocker lock(&m_requestIdMutex);
			previousRequestId = m_requestId;
			m_requestId = requestId;
		}

		// The responses are found by the ID of the request
		m_server.UnregisterRequest(previousRequestId, *this);
		m_server.RegisterRequest(requestId, *this);
	}

	return newRequestPtr;
}


// reimplemented (IRequestHandler)

bool CTcpConnection::IsCommandSupported(const QByteArray& /*commandId*/) const
{
	return true;
}


ConstResponsePtr CTcpConnection::ProcessRequest(const IRequest& request, const QByteArray& subCommandId) const
{
	Q_EMIT m_server.NewThreadConnection(&request, subCommandId);

	return ConstResponsePtr();
}


// reimplemented (ITransport)

bool CTcpConnection::SendData(const QByteArray& data) const
{
	Q_EMIT OnSendResponse(data);

	return true;
}


} // namespace imthttp
