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
#include <imthttp/IRequestServlet.h>
#include <imtbeast/CMessageReservation.h>
#include <imtbeast/CNetworkServer.h>
#include <imtbeast/INetworkHandler.h>
#include <imtbeast/Servlets.h>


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

	/** A client whose messages take this memory is not read until some of them are processed. */
	qint64 GetReservationLimit() const;

	/** Do in a thread that may wait. */
	void RunBlocking(std::function<void()> function);

	/**
		Give a request to its handler in the thread of this object, as imthttp::CTcpServerComp does. It can be called from any thread.

		The first requests let the worker manager create the servlets with all their components. In another thread that meets the main
		thread creating the same compositions, and each waits for the lock of the other for ever.
	*/
	void PassRequest(const imthttp::IRequestServlet& handler, imthttp::IRequestUniquePtr&& requestPtr, bool isHttp = false);

	/** Let the messages with the ID of a subscription request go to the connection. */
	void AddRoute(const QByteArray& requestId, ConnectionId connectionId);
	/** A query is answered once, with the message "query_data" for its ID. Without an ID the client gets no answer. */
	void AddQuery(const QByteArray& requestId, ConnectionId connectionId, const QByteArray& queryId, const MessageReservationPtr& reservationPtr);
	void RemoveRoute(const QByteArray& key);
	void RemoveRoutes(ConnectionId connectionId);

	/** A client has signed in: the requests to it go to this connection from now on. */
	void OnClientConnected(const QByteArray& clientId, ConnectionId connectionId);
	/** Nothing is done if the client has signed in with another connection meanwhile. */
	void OnClientDisconnected(const QByteArray& clientId, ConnectionId connectionId);

	// reimplemented (INetworkHandler)
	virtual WebSocketSessionPtr OpenWebSocket(ConnectionId connectionId, const WebSocketHandshake& handshake) override;
	virtual imthttp::IRequestUniquePtr CreateHttpRequest() override;
	virtual void ProcessHttpRequest(imthttp::IRequestUniquePtr&& requestPtr) override;
	virtual void OnWarning(const QString& message) override;

Q_SIGNALS:
	/**
		A client has signed in or has left. It is emitted by one thread, one after another in the order of the changes, not after Stop().
	*/
	void ClientStatusChanged(const QByteArray& clientId, imtcom::IConnectionStatusProvider::ConnectionStatus status);

	/**
		Messages for the log, emitted by any thread.
	*/
	void WarningOccurred(const QString& message);
	void DetailOccurred(const QString& message);

private:
	/**
		The way to a client.
	*/
	struct Route
	{
		ConnectionId connectionId = 0;

		/** Set for a query, which is answered once. */
		bool isQuery = false;
		QByteArray queryId;
		MessageReservationPtr reservationPtr;
	};

	// These three need the lock of the routes for writing
	void InsertRoute(const QByteArray& key, const Route& route);
	/** \return	The removed route, its connection is 0 if there was none. */
	Route TakeRoute(const QByteArray& key);
	void PostClientStatus(const QByteArray& clientId, imtcom::IConnectionStatusProvider::ConnectionStatus status);

	bool AnswerQuery(const QByteArray& requestId, const QByteArray& payload, int httpStatus, const QByteArray& statusText);
	/** The handler owns the request, unless it returns the response at once. */
	void ProcessRequest(const imthttp::IRequestServlet& handler, imthttp::IRequestUniquePtr&& requestPtr);

	/** \param	httpStatus	0 if it is not known. */
	static QByteArray CreateQueryDataMessage(const QByteArray& queryId, QByteArray payload, int httpStatus, const QByteArray& statusText);

private:
	// Set before the first connection is accepted, not changed afterwards
	Servlets m_servlets;

	const qint64 m_reservationLimit;

	std::atomic<bool> m_isStopping{false};

	mutable QReadWriteLock m_routesLock;
	QHash<QByteArray, Route> m_routes;
	// The keys of the routes of a connection: its end does not search through the routes of all clients
	QHash<ConnectionId, QSet<QByteArray>> m_connectionRoutes;

	// Processes the messages of the WebSocket clients
	QThreadPool m_messagePool;

	// One thread: a model joins the changes that overlap to one, and a client that has left would stay connected for its observers
	QThreadPool m_statusPool;

	CNetworkServer m_network;
};


} // namespace imtbeast


