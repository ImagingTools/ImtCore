// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// STL includes
#include <memory>

// Qt includes
#include <QtNetwork/QHostAddress>

// ImtCore includes
#include <imthttp/IResponse.h>
#include <imtbeast/imtbeast.h>
#include <imtbeast/INetworkHandler.h>
#include <imtbeast/NetworkSettings.h>
#include <imtbeast/TlsSettings.h>


namespace imtbeast
{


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
	bool Listen(const QHostAddress& address, quint16 mainPort, quint16 webSocketPort, QString& errorMessage);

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
		\return	\c false if there is no such WebSocket connection any more.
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

	bool HasWaitingRequest(const QByteArray& requestId) const;
	int GetConnectionCount() const;

private:
	Q_DISABLE_COPY(CNetworkServer)

	struct Impl;

	std::unique_ptr<Impl> m_implPtr;
};


} // namespace imtbeast


