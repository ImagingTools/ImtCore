// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// STL includes
#include <memory>

// Qt includes
#include <QtCore/QByteArrayList>
#include <QtCore/QStringList>
#include <QtNetwork/QHostAddress>

// ImtCore includes
#include <imthttp/IRequest.h>
#include <imthttp/IResponse.h>


namespace imtbeast
{


/**
	Number of a connection. It is never used again, so a late message for a closed connection reaches nobody else.
*/
typedef quint64 ConnectionId;


/**
	What the client told in its request for a WebSocket connection. It does not change while the connection lives.
*/
struct WebSocketHandshake
{
	QHostAddress remoteAddress;
	QByteArray target;
	QByteArray forwardedFor;
	QString subprotocol;
};


/**
	Receiver of the messages of one WebSocket connection. It is called by the threads of the network, one call at a time, and must not wait.
*/
class IWebSocketSession
{
public:
	virtual ~IWebSocketSession() = default;

	/**
		\return	\c false to get no more messages until CNetworkServer::ResumeReading() is called.
	*/
	virtual bool OnMessage(const QByteArray& message) = 0;

	/**
		The connection is closed. It is the last call.
	*/
	virtual void OnClosed() = 0;
};

typedef std::shared_ptr<IWebSocketSession> WebSocketSessionPtr;


/**
	User of the network.
*/
class INetworkHandler
{
public:
	virtual ~INetworkHandler() = default;

	/**
		A WebSocket connection is opened. It is called by a thread of the network and must not wait.
	*/
	virtual WebSocketSessionPtr OpenWebSocket(ConnectionId connectionId, const WebSocketHandshake& handshake) = 0;

	/**
		Create an empty HTTP request, a imthttp::CHttpRequest. It is called by a thread that may wait.
	*/
	virtual imthttp::IRequestUniquePtr CreateHttpRequest() = 0;

	/**
		Process a complete request. It is called by a thread of the network and must not wait. The answer is given with
		CNetworkServer::SendResponse() or CNetworkServer::FailRequest().
	*/
	virtual void ProcessHttpRequest(imthttp::IRequestUniquePtr&& requestPtr) = 0;
};


/**
	Encryption of the connections. The certificates and the key are in the PEM format.
*/
struct TlsSettings
{
	QByteArray certificateChain;
	QByteArray privateKey;

	/**
		The certificates the clients are checked with. Empty: the clients are not asked for a certificate.
	*/
	QByteArray clientAuthorities;

	bool isTls13Required = false;
};


struct NetworkSettings
{
	/** Threads of the network, for all connections together. */
	int networkThreads = 4;

	/** Threads that parse the HTTP requests, give them to the servlets and read the bodies of the responses. */
	int httpThreads = 8;

	/** The connections over the limit are closed at once. */
	int connectionsLimit = 10000;

	/** A bigger WebSocket message closes the connection with the code 1009. */
	qint64 maxMessageSize = 16 * 1024 * 1024;

	/** A client with more unsent WebSocket data is disconnected: it does not read them. */
	qint64 sendQueueLimit = 16 * 1024 * 1024;

	/** The clients of WebSocket are asked if they are alive, in milliseconds. */
	int webSocketPingMs = 5000;

	/** See imthttp::CConnectionTimeoutConfig. */
	int requestInactivityMs = 30000;
	int keepAliveMs = 15000;
	int requestProcessingMs = 0;

	QStringList webSocketSubprotocols;

	/** The sites whose pages may open a WebSocket. Empty: all sites. */
	QByteArrayList allowedOrigins;

	/** Compress the WebSocket messages for the clients that support it (permessage-deflate, RFC 7692). */
	bool isCompressionEnabled = true;
};


/**
	HTTP and WebSocket on one port.

	It can listen on two ports, both take HTTP and WebSocket.

	All methods can be called from any thread, except the threads of the network for Listen(), StopListening() and Stop(), which wait.
*/
class CNetworkServer
{
public:
	enum PortRole
	{
		PR_MAIN,
		/** For the clients that look for WebSocket on a port of its own. */
		PR_WEBSOCKET,
		PR_COUNT
	};

	CNetworkServer(INetworkHandler& handler, const NetworkSettings& settings);
	~CNetworkServer();

	/**
		Listen on the port, 0 for a free one. The server that listens already moves to the new port, its connections stay. If it cannot
		listen on the new port, it stays on the old one.

		The clients that connect before StartAccepting() wait for it.
	*/
	bool Listen(PortRole role, const QHostAddress& address, quint16 port, QString& errorMessage);

	/**
		Accept the connections. Called once, when their requests can be processed.
	*/
	void StartAccepting();

	/**
		Accept no new connections on the port. The present ones stay.
	*/
	void StopListening(PortRole role);

	bool IsListening(PortRole role) const;

	/**
		\return	0 if the server does not listen on it.
	*/
	quint16 GetPort(PortRole role) const;

	/**
		Set the encryption of the connections accepted from now on.
		\param	settingsPtr	\c nullptr for no encryption.
	*/
	bool SetTls(const TlsSettings* settingsPtr, QString& errorMessage);

	/**
		Close everything and wait for it. No call of the handler comes afterwards. The server cannot be started again.
	*/
	void Stop();

	/**
		Send a message to a WebSocket client.
		\return	\c false if there is no such connection any more.
	*/
	bool Send(ConnectionId connectionId, const QByteArray& message) const;

	/**
		Read the messages of the client again, see IWebSocketSession::OnMessage().
	*/
	void ResumeReading(ConnectionId connectionId) const;

	/**
		Answer an HTTP request.
		\return	\c false if nobody waits for the answer: it is given already, or the client is gone.
	*/
	bool SendResponse(const QByteArray& requestId, const imthttp::ConstResponsePtr& responsePtr) const;

	/**
		Answer an HTTP request whose handler has failed: 500, and the connection is closed.
		\return	\c false if nobody waits for the answer.
	*/
	bool FailRequest(const QByteArray& requestId) const;

	int GetConnectionCount() const;

private:
	Q_DISABLE_COPY(CNetworkServer)

	class Impl;

	std::unique_ptr<Impl> m_implPtr;
};


} // namespace imtbeast


