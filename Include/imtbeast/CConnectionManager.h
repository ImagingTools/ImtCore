// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// STL includes
#include <atomic>
#include <functional>

// Qt includes
#include <QtCore/QHash>
#include <QtCore/QObject>
#include <QtCore/QReadWriteLock>
#include <QtCore/QSet>
#include <QtCore/QThreadPool>

// ImtCore includes
#include <imtcom/IConnectionStatusProvider.h>
#include <imthttp/IProtocolEngine.h>
#include <imthttp/IRequestServlet.h>
#include <imtbeast/CNetworkServer.h>


namespace imtbeast
{


/**
	Connects the network with the servlets: it gives them the requests of the clients and finds the client an answer is for.

	It knows only the interfaces it works with, not the component that owns it.
*/
class CConnectionManager:
			public QObject,
			public INetworkHandler
{
	Q_OBJECT
public:
	/**
		What processes the requests. The objects have to live until Stop().
	*/
	struct Servlets
	{
		const imthttp::IProtocolEngine* httpProtocolEnginePtr = nullptr;
		const imthttp::IRequestServlet* httpRequestHandlerPtr = nullptr;

		/** Without these two the server refuses WebSocket. */
		const imthttp::IProtocolEngine* webSocketProtocolEnginePtr = nullptr;
		const imthttp::IRequestServlet* webSocketRequestHandlerPtr = nullptr;

		/** Gets the answers of the clients to the requests of the server, optional. */
		const imthttp::IRequestServlet* webSocketClientHandlerPtr = nullptr;

		/** Used for the queries that come over WebSocket. */
		QByteArray productId;
	};

	CConnectionManager(const NetworkSettings& settings, int messageThreads);
	~CConnectionManager() override;

	/**
		The network, to listen and to set the encryption. The clients wait until StartAccepting().
	*/
	CNetworkServer& GetNetwork();
	const CNetworkServer& GetNetwork() const;

	/**
		Accept the connections. Called once, when the servlets can process the requests.
	*/
	void StartAccepting(const Servlets& servlets);

	/**
		Close all connections and wait until their subscriptions are released. The servlets are not used after this.
	*/
	void Stop();

	/** See imthttp::IResponseDispatcher. */
	bool SendResponse(const QByteArray& requestId, const imthttp::ConstResponsePtr& responsePtr);
	bool SendRequest(const QByteArray& clientId, const imthttp::IRequest& request) const;

	// Used by the sessions

	const Servlets& GetServlets() const;

	/** Do in a thread that may wait. */
	void RunBlocking(std::function<void()> function);

	/**
		Give a request to its handler in the thread of this object, as imthttp::CTcpServerComp does. It can be called from any thread.

		The first requests let the worker manager create the servlets with all their components. In another thread that meets the main
		thread creating the same compositions, and each waits for the lock of the other for ever.
	*/
	void PassRequest(const imthttp::IRequestServlet& handler, imthttp::IRequestUniquePtr&& requestPtr);

	/** Let the answers with this key, the ID of a subscription request or of a client, go to the connection. */
	void AddRoute(const QByteArray& key, ConnectionId connectionId);
	/** A query is answered once, with the message "query_data" for its ID. */
	void AddQuery(const QByteArray& requestId, ConnectionId connectionId, const QByteArray& queryId);
	void RemoveRoute(const QByteArray& key);
	void RemoveRoutes(ConnectionId connectionId);

	void OnClientConnected(const QByteArray& clientId, ConnectionId connectionId);
	void OnClientDisconnected(const QByteArray& clientId, ConnectionId connectionId);

	// reimplemented (INetworkHandler)
	virtual WebSocketSessionPtr OpenWebSocket(ConnectionId connectionId, const WebSocketHandshake& handshake) override;
	virtual imthttp::IRequestUniquePtr CreateHttpRequest() override;
	virtual void ProcessHttpRequest(imthttp::IRequestUniquePtr&& requestPtr) override;

Q_SIGNALS:
	/**
		A client has signed in or has left. It is emitted by the thread of a pool, not after Stop().
	*/
	void ClientStatusChanged(const QByteArray& clientId, imtcom::IConnectionStatusProvider::ConnectionStatus status);

private:
	/**
		The way to a client.
	*/
	struct Route
	{
		ConnectionId connectionId = 0;

		/** Set for a query. */
		QByteArray queryId;
	};

	void InsertRoute(const QByteArray& key, const Route& route);
	/** The handler owns the request, unless it returns the response at once. */
	void ProcessRequest(const imthttp::IRequestServlet& handler, imthttp::IRequestUniquePtr&& requestPtr);

	static QByteArray CreateQueryDataMessage(const QByteArray& queryId, const imthttp::IResponse& response);

private:
	// Set before the first connection is accepted, not changed afterwards
	Servlets m_servlets;

	std::atomic<bool> m_isStopping{false};

	mutable QReadWriteLock m_routesLock;
	QHash<QByteArray, Route> m_routes;
	// The keys of the routes of a connection: its end does not search through the routes of all clients
	QHash<ConnectionId, QSet<QByteArray>> m_connectionRoutes;
	// The connection that has signed in with the ID of a client last
	QHash<QByteArray, ConnectionId> m_clientConnections;

	// Processes the messages of the WebSocket clients
	QThreadPool m_messagePool;

	CNetworkServer m_network;
};


} // namespace imtbeast


