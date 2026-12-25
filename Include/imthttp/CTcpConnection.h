// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QMutex>
#include <QtCore/QObject>

// STL includes
#include <atomic>

// ImtCore includes
#include <imthttp/IRequestServlet.h>
#include <imthttp/ITransport.h>
#include <imthttp/CConnectionTimeoutTracker.h>
#include <imthttp/CSocket.h>


namespace imthttp
{

class CMultiThreadServer;


/**
	A connection of the server. It lives in one of the threads of the server together with its socket, a thread serves many connections:
	the requests are handled by other threads (see CWorkerManagerComp), so an idle connection costs only its socket.
*/
class CTcpConnection:
			public QObject,
			virtual public IRequestServlet,
			virtual public ITransport
{
	Q_OBJECT
public:
	CTcpConnection(qintptr socketDescriptor, bool isSecureConnection, const QSslConfiguration& sslConfiguration, CMultiThreadServer& server);
	~CTcpConnection();

	/**
		Create the socket. It should be called in the thread of the connection.
	*/
	void Start();

	/**
		The connection does not work any more: tell the server, that deletes this object.
	*/
	void Finish();

	/**
		Get the ID of the request the connection processes. It can be called from any thread: the server compares it with the ID of
		each response, while the thread of the connection sets it for the next request.
	*/
	[[nodiscard]] QByteArray GetRequestId() const;
	imthttp::IRequestServlet* GetRequestServlet();

	/**
		Get the time limits of the connections.
	*/
	[[nodiscard]] CConnectionTimeoutConfig GetConnectionTimeoutConfig() const;

	/**
		Get the limit of the unsent data of a socket in bytes: a streaming response is not read while the socket has so much
		unsent data (see CHttpResponseBodyStreamer).
	*/
	[[nodiscard]] qint64 GetWriteHighWatermark() const;

	/**
		Get the type-ID of the protocol of the connection as a text (see IProtocolEngine::GetProtocolTypeId()).
		The socket classes do not interpret it.
	*/
	[[nodiscard]] QByteArray GetProtocolTypeId() const;

	/**
		Remember how the response to the request that is being processed should be sent (see IRequest::IsConnectionPersistent(),
		IRequest::IsResponseBodyOmitted() and IRequest::IsChunkedResponseAllowed()). It is called by the socket, the hints are read by the thread that
		sends the response.
	*/
	void SetResponseHints(bool isConnectionClosing, bool isBodyOmitted, bool isChunkedAllowed);

	/**
		The connection is closed after the response to the request that is being processed.
	*/
	[[nodiscard]] bool IsConnectionClosing() const;

	/**
		The response to the request that is being processed has no content.
	*/
	[[nodiscard]] bool IsResponseBodyOmitted() const;

	/**
		The response to the request that is being processed can be sent with the chunked encoding.
	*/
	[[nodiscard]] bool IsChunkedResponseAllowed() const;

	/**
		Send a response with a body that is read by parts (see IStreamingResponse). It can be called from any thread: the response
		is handed to the socket, which creates the source of the body and sends the response.
		The hints are the properties of the request that is answered, see SetResponseHints().
	*/
	bool SendStreamingResponse(const ConstResponsePtr& response, bool isConnectionClosing, bool isBodyOmitted, bool isChunkedAllowed) const;

	virtual imthttp::IRequestUniquePtr CreateRequest() const;

	// reimplemented (IRequestHandler)
	virtual bool IsCommandSupported(const QByteArray& commandId) const override;
	virtual ConstResponsePtr ProcessRequest(const IRequest& request, const QByteArray& subCommandId = QByteArray()) const override;

	// reimplemented (ITransport)
	virtual bool SendData(const QByteArray& data) const override;

Q_SIGNALS:
	void Finished();
	void OnSendResponse(QByteArray data) const;
	void OnSendStreamingResponse(imthttp::ConstResponsePtr response, bool isConnectionClosing, bool isBodyOmitted, bool isChunkedAllowed) const;

private:
	CMultiThreadServer& m_server;
	const qintptr m_socketDescriptor;
	const bool m_isSecureConnection;
	const QSslConfiguration m_sslConfiguration;
	const imthttp::IProtocolEngine* m_enginePtr;
	imthttp::IRequestServlet* m_requestHandlerPtr;
	istd::TDelPtr<CSocket> m_socket;
	bool m_isFinished = false;

	std::atomic<bool> m_isConnectionClosing;
	std::atomic<bool> m_isResponseBodyOmitted;
	std::atomic<bool> m_isChunkedResponseAllowed;

	// The last request of the connection. It is used only in the thread of the connection, the server knows the connection by it
	mutable QByteArray m_requestId;
	mutable QMutex m_requestIdMutex;
};


} // namespace imthttp


