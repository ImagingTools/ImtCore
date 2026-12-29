// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// STL includes
#include <atomic>
#include <memory>

// Qt includes
#include <QtCore/QHash>
#include <QtCore/QReadWriteLock>
#include <QtCore/QSet>
#include <QtCore/QThreadPool>
#include <QtNetwork/QSslConfiguration>

// ACF includes
#include <imod/CMultiModelDispatcherBase.h>
#include <iprm/IOptionsList.h>
#include <iprm/IParamsSet.h>

// ImtCore includes
#include <imtcom/IConnectionStatusProvider.h>
#include <imtcom/IServer.h>
#include <imtcom/IServerConnectionInterface.h>
#include <imtcom/ISslConfigurationManager.h>
#include <imthttp/IProtocolEngine.h>
#include <imthttp/IRequestServlet.h>
#include <imthttp/IResponseDispatcher.h>
#include <imtbeast/CNetworkServer.h>
#include <imtbeast/CNetworkSettingsCompBase.h>


namespace imtbeast
{


class CWebSocketSession;


/**
	Server for HTTP and WebSocket on Boost.Beast.

	It takes the place of imthttp::CTcpServerComp and imthttp::CWebSocketServerComp together and works with the same protocol engines,
	servlets and worker managers. A composition chooses between them, the old servers stay as they are.

	It listens on the HTTP port of the server connection interface, and also on its WebSocket port if that is another one: the clients and
	the proxies with the settings of two servers stay as they are. Both ports take HTTP and WebSocket.
*/
class CBeastServerComp:
			public QObject,
			public CNetworkSettingsCompBase,
			private imod::CMultiModelDispatcherBase,
			virtual public imthttp::IResponseDispatcher,
			virtual public imtcom::IConnectionStatusProvider,
			virtual public imtcom::IServer
{
	Q_OBJECT
public:
	typedef CNetworkSettingsCompBase BaseClass;
	typedef imod::CMultiModelDispatcherBase BaseClass2;

	I_BEGIN_COMPONENT(CBeastServerComp);
		I_REGISTER_INTERFACE(imthttp::IResponseDispatcher)
		I_REGISTER_INTERFACE(imtcom::IConnectionStatusProvider)
		I_REGISTER_INTERFACE(imtcom::IServer)
		I_ASSIGN(m_httpProtocolEngineCompPtr, "HttpProtocolEngine", "Protocol engine of the HTTP requests and of the GraphQL queries sent over WebSocket", true, "HttpProtocolEngine");
		I_ASSIGN(m_httpRequestHandlerCompPtr, "HttpRequestHandler", "Handler of the HTTP requests, usually a worker manager whose request manager is this server", true, "HttpRequestHandler");
		I_ASSIGN(m_webSocketProtocolEngineCompPtr, "WebSocketProtocolEngine", "Protocol engine of the WebSocket messages. Without it the server refuses WebSocket", false, "WebSocketProtocolEngine");
		I_ASSIGN(m_webSocketRequestHandlerCompPtr, "WebSocketRequestHandler", "Handler of the messages a WebSocket client sends to the server", false, "WebSocketRequestHandler");
		I_ASSIGN(m_webSocketClientHandlerCompPtr, "WebSocketClientHandler", "Handler of the answers of the WebSocket clients to the requests of the server", false, "WebSocketClientHandler");
		I_ASSIGN(m_serverInterfaceCompPtr, "ServerInterface", "Parameter providing the server connection interface to be listened: its HTTP port, and its WebSocket port if it is another one. A change of a port moves the server, the connections stay", true, "ServerInterface");
		I_ASSIGN_TO(m_serverInterfaceModelCompPtr, m_serverInterfaceCompPtr, false);
		I_ASSIGN(m_sslConfigurationCompPtr, "SslConfiguration", "Settings of the encryption. A change is used for the new connections", false, "SslConfiguration");
		I_ASSIGN_TO(m_sslConfigurationModelCompPtr, m_sslConfigurationCompPtr, false);
		I_ASSIGN(m_sslConfigurationManagerCompPtr, "SslConfigurationManager", "SSL configuration manager, used to create an SSL configuration for server", false, "SslConfigurationManager");
		I_ASSIGN(m_startServerOnCreateAttrPtr, "StartServerOnCreate", "If enabled, the server will be started on after component creation", true, true);
		I_ASSIGN(m_productIdAttrPtr, "ProductId", "Product-ID used with corresponded GraphQL-requests", false, "");
		I_ASSIGN(m_subprotocolListCompPtr, "SupportedSubprotocols", "Supported Web Socket subprotocols", false, "SupportedSubprotocols");
		I_ASSIGN(m_allowUnencryptedRemoteConnectionsAttrPtr, "AllowUnencryptedRemoteConnections", "Accept unencrypted connections from other hosts. Off: without SSL the server listens on the local host (127.0.0.1) only, for a reverse proxy on the same host that terminates TLS", false, true);
	I_END_COMPONENT;

	CBeastServerComp();
	~CBeastServerComp();

	/**
		Get the number of the open connections.
	*/
	int GetConnectionCount() const;

	// reimplemented (imthttp::IResponseDispatcher)
	virtual bool SendResponse(const QByteArray& requestId, imthttp::ConstResponsePtr& response) const override;
	virtual bool SendRequest(const QByteArray& requestId, imthttp::ConstRequestPtr& request) const override;

	// reimplemented (imtcom::IConnectionStatusProvider)
	virtual imtcom::IConnectionStatusProvider::ConnectionStatus GetConnectionStatus() const override;

	// reimplemented (imtcom::IServer)
	virtual bool StartServer() override;
	virtual bool StopServer() override;
	virtual imtcom::IServer::ServerStatus GetServerStatus() const override;

protected:
	// reimplemented (imod::CMultiModelDispatcherBase)
	virtual void OnModelChanged(int modelId, const istd::IChangeable::ChangeSet& changeSet) override;

	// reimplemented (ibase::TRuntimeStatusHanderCompWrap)
	virtual void OnSystemShutdown() override;

	// reimplemented (icomp::CComponentBase)
	virtual void OnComponentCreated() override;
	virtual void OnComponentDestroyed() override;

private:
	friend class CWebSocketSession;

	class CNetworkHandler;

	/**
		The way to a client. The key is the ID of a subscription request, of an HTTP request made of a query, or of the client itself.
	*/
	struct Route
	{
		ConnectionId connectionId = 0;

		/** Set for a query: it is answered once, with the message "query_data" for this ID. */
		QByteArray queryId;
	};

	void CreateRequestHandlers();

	/**
		Listen as the settings ask for it.
		\param	isForced	Try also the port that could not be listened on the last time.
	*/
	bool ApplyConnectionSettings(bool isForced);
	bool ApplyPort(CNetworkServer::PortRole role, const QHostAddress& address, int port, bool isForced);
	void StopListening();
	bool ApplyEncryption(bool& isSecure);
	QHostAddress GetListenAddress(bool isSecure) const;
	static bool CreateTlsSettings(const QSslConfiguration& configuration, TlsSettings& settings);

	void AddRoute(const QByteArray& key, ConnectionId connectionId);
	void AddQuery(const QByteArray& requestId, ConnectionId connectionId, const QByteArray& queryId);
	void InsertRoute(const QByteArray& key, const Route& route);
	void RemoveRoute(const QByteArray& key);
	void RemoveRoutes(ConnectionId connectionId);

	/**
		Give a request to its handler in the thread of the component, as imthttp::CTcpServerComp does. It can be called from any thread.

		The first requests let the worker manager create the servlets with all their components. In another thread that meets the main
		thread creating the same compositions, and each waits for the lock of the other for ever.
	*/
	void PassRequest(const imthttp::IRequestServlet& handler, imthttp::IRequestUniquePtr&& requestPtr);
	/** The handler owns the request, unless it returns the response at once. */
	void ProcessRequest(const imthttp::IRequestServlet& handler, imthttp::IRequestUniquePtr&& requestPtr);

	void NotifyClientConnected(const QByteArray& clientId, ConnectionId connectionId);
	void NotifyClientDisconnected(const QByteArray& clientId, ConnectionId connectionId);
	void NotifyClientStatus(const QByteArray& clientId, imtcom::IConnectionStatusProvider::ConnectionStatus status, const QString& description);

	static QByteArray CreateQueryDataMessage(const QByteArray& queryId, const imthttp::IResponse& response);

private:
	I_REF(imthttp::IProtocolEngine, m_httpProtocolEngineCompPtr);
	I_REF(imthttp::IRequestServlet, m_httpRequestHandlerCompPtr);
	I_REF(imthttp::IProtocolEngine, m_webSocketProtocolEngineCompPtr);
	I_REF(imthttp::IRequestServlet, m_webSocketRequestHandlerCompPtr);
	I_REF(imthttp::IRequestServlet, m_webSocketClientHandlerCompPtr);
	I_REF(imtcom::IServerConnectionInterface, m_serverInterfaceCompPtr);
	I_REF(imod::IModel, m_serverInterfaceModelCompPtr);
	I_REF(iprm::IParamsSet, m_sslConfigurationCompPtr);
	I_REF(imod::IModel, m_sslConfigurationModelCompPtr);
	I_REF(imtcom::ISslConfigurationManager, m_sslConfigurationManagerCompPtr);
	I_REF(iprm::IOptionsList, m_subprotocolListCompPtr);
	I_ATTR(bool, m_startServerOnCreateAttrPtr);
	I_ATTR(QByteArray, m_productIdAttrPtr);
	I_ATTR(bool, m_allowUnencryptedRemoteConnectionsAttrPtr);

	enum ModelId
	{
		MI_SSL_CONFIGURATION,
		MI_SERVER_CONNECTION
	};

	std::unique_ptr<CNetworkHandler> m_networkHandlerPtr;
	std::unique_ptr<CNetworkServer> m_networkPtr;

	// Processes the messages of the WebSocket clients
	QThreadPool m_messagePool;

	mutable QReadWriteLock m_routesLock;
	mutable QHash<QByteArray, Route> m_routes;
	// The keys of the routes of a connection: its end does not search through the routes of all clients
	mutable QHash<ConnectionId, QSet<QByteArray>> m_connectionRoutes;
	// The connection that has signed in with the ID of a client last
	QHash<QByteArray, ConnectionId> m_clientConnections;

	bool m_isInitialized = false;
	std::atomic<bool> m_isDestroying{false};

	/** The server is started (on creation or by StartServer) and not stopped by StopServer. */
	std::atomic<bool> m_isStartRequested{false};

	// Used in the thread of the component only
	bool m_isEncryptionApplied = false;
	bool m_isSecure = false;
	QSslConfiguration m_sslConfiguration;
	/** What was asked for the last time. */
	struct RequestedPort
	{
		QHostAddress address;
		int port = -1;
	};
	RequestedPort m_requestedPorts[CNetworkServer::PR_COUNT];
};


} // namespace imtbeast


