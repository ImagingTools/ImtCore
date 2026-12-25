// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtNetwork/QSslConfiguration>
#include <QtWebSockets/QWebSocket>
#include <QtCore/QHash>
#include <QtCore/QReadWriteLock>
#include <QtCore/QSet>
#include <QtCore/QSharedPointer>
#include <QtCore/QThreadPool>

// STL includes
#include <atomic>
#include <functional>
#include <memory>

// ACF includes
#include <ilog/TLoggerCompWrap.h>
#include <ibase/TRuntimeStatusHanderCompWrap.h>
#include <iprm/IParamsSet.h>
#include <iprm/IOptionsList.h>
#include <imod/CMultiModelDispatcherBase.h>

// ImtCore includes
#include <imthttp/IRequestServlet.h>
#include <imthttp/IProtocolEngine.h>
#include <imthttp/ISubscriberEngine.h>
#include <imthttp/IResponseDispatcher.h>
#include <imthttp/CWebSocketSender.h>
#include <imtcom/IServer.h>
#include <imtcom/IServerConnectionInterface.h>
#include <imtcom/IConnectionStatusProvider.h>
#include <imtcom/ISslConfigurationManager.h>


namespace imthttp
{


class CWebSocketConnection;


/**
	Attributes of the server that are declared apart from CWebSocketServerComp: the compiler of Windows (MSVC) limits the size of the static
	information of a component (error C2603), and CWebSocketServerComp is at this limit. A new attribute of the server is declared here.
*/
class CWebSocketServerAttr: public ibase::TRuntimeStatusHanderCompWrap<ilog::CLoggerComponentBase>
{
public:
	typedef ibase::TRuntimeStatusHanderCompWrap<ilog::CLoggerComponentBase> BaseClass;

	I_BEGIN_COMPONENT(CWebSocketServerAttr);
		I_ASSIGN(m_messageThreadsLimitAttrPtr, "MessageThreadsLimit", "Number of the threads that process the messages of the clients. A thread is busy while a subscription is registered, that is while the access of its user is read from the database or from the authorization server", true, 32);
	I_END_COMPONENT;

protected:
	I_ATTR(int, m_messageThreadsLimitAttrPtr);
};


/**
	WebSocket-based communication server.
	The server uses the underlaying protocol engine for creation of requests and responses.
	The sockets live in the thread of the server. The messages of all clients are processed by a limited number of threads, so an idle client
	costs only its socket. The messages of one client are processed in their order (see CWebSocketConnection).
*/
class CWebSocketServerComp:
			public QObject,
			public CWebSocketServerAttr,
			private imod::CMultiModelDispatcherBase,
			virtual public IResponseDispatcher,
			virtual public imtcom::IConnectionStatusProvider,
			virtual public imtcom::IServer
{
	Q_OBJECT
public:
	typedef CWebSocketServerAttr BaseClass;
	typedef imod::CMultiModelDispatcherBase BaseClass2;

	I_BEGIN_COMPONENT(CWebSocketServerComp);
		I_REGISTER_INTERFACE(IResponseDispatcher)
		I_REGISTER_INTERFACE(imtcom::IConnectionStatusProvider)
		I_REGISTER_INTERFACE(imtcom::IServer)
		I_ASSIGN(m_requestServerHandlerCompPtr, "RequestServerHandler", "Request handler registered for the server", false, "RequestServerHandler");
		I_ASSIGN(m_requestClientHandlerCompPtr, "RequestClientHandler", "Request handler registered for the client", false, "RequestClientHandler");
		I_ASSIGN(m_protocolEngineCompPtr, "ProtocolEngine", "Protocol engine used in the server", true, "ProtocolEngine");
		I_ASSIGN(m_httpProtocolEngineCompPtr, "HttpProtocolEngine", "Http Protocol engine used in the server", false, "HttpProtocolEngine");
		I_ASSIGN(m_subscriberEngineCompPtr, "SubscriberEngine", "Subscriber engine used in the server", false, "SubscriberEngine");
		I_ASSIGN(m_startServerOnCreateAttrPtr, "StartServerOnCreate", "If enabled, the server will be started on after component creation", true, true);
		I_ASSIGN(m_webServerInterfaceCompPtr, "WebServerConnectionInterface", "Parameter providing the WebSocket-server port to be listened. A change of its WebSocket port moves the server to the new port", true, "WebServerConnectionInterface");
		I_ASSIGN_TO(m_webServerInterfaceModelCompPtr, m_webServerInterfaceCompPtr, false);
		I_ASSIGN(m_sslConfigurationCompPtr, "SslConfiguration", "SSL Configuration is used by networking classes to relay information about an open SSL connection and to allow the server to control certain features of that connection.", false, "SslConfiguration")
		I_ASSIGN_TO(m_sslConfigurationModelCompPtr, m_sslConfigurationCompPtr, false)
		I_ASSIGN(m_sslConfigurationManagerCompPtr, "SslConfigurationManager", "SSL configuration manager, used to create an SSL configuration for server", false, "SslConfigurationManager")
		I_ASSIGN(m_productId, "ProductId", "Product-ID used with corresponded GraphQL-requests", false, "");
		I_ASSIGN(m_subprotocolListCompPtr, "SupportedSubprotocols", "Supported Web Socket subprotocols", false, "SupportedSubprotocols");
		I_ASSIGN(m_allowUnencryptedRemoteConnectionsAttrPtr, "AllowUnencryptedRemoteConnections", "Accept unencrypted connections from other hosts. Off: without SSL the server listens on the local host (127.0.0.1) only, for a reverse proxy on the same host that terminates TLS", false, true);
	I_END_COMPONENT

	IProtocolEngine* GetProtocolEngine();
	IProtocolEngine* GetHttpProtocolEngine();
	imthttp::IRequestServlet* GetRequestServerServlet();
	imthttp::IRequestServlet* GetRequestClientServlet();
	QByteArray GetProductId();
	void SetConnectionStatus(const QByteArray& clientId);

	// reimplemented (ilog::CLoggerComponentBase)
	bool SendInfoMessage(
				int id,
				const QString& message,
				const QString& messageSource = QString(),
				int flags = 0) const;

	bool SendErrorMessage(
				int id,
				const QString& message,
				const QString& messageSource = QString(),
				int flags = 0) const;

	void SendVerboseMessage(const QString& message, const QString& messageSource = QString()) const;

	/**
		Send the responses with this ID to the client.
		\param requestId	The ID of a request, or the ID that a client has told about itself. An ID of a subscription or of a query must not
							be used: another client can have the same one.
	*/
	void RegisterSender(const QByteArray& requestId, const CWebSocketConnection& connection);

	/**
		Send the response with this ID to the client as the answer to its query. The registration ends with the response.
		\param requestId	The unique ID of the request that is made for the query.
		\param queryId		The ID that the client has given to the query, it finds the answer by it. Without it the client gets the data
							of the response alone.
	*/
	void RegisterQuery(const QByteArray& requestId, const QByteArray& queryId, const CWebSocketConnection& connection);
	void UnregisterSender(const QByteArray& requestId, const CWebSocketConnection& connection);

	/**
		Call a function in one of the threads of the server.
		\param isAnswer	The function processes an answer of a client that another thread can be waiting for (see IsAnswerMessage()). It gets a
						thread also when all the others are waiting.
	*/
	void StartProcessing(std::function<void()> function, bool isAnswer);

	/**
		The message is an answer to a request of this server, that a thread waits for. Only the type of the message is read, not the
		whole message: it is called in the thread of all sockets.
	*/
	static bool IsAnswerMessage(const QString& textMessage);

	/**
		Number of the connected clients. It should be called in the thread of the server.
	*/
	int GetConnectionCount() const;


	// reimplemented (imthttp::IResponseDispatcher)
	virtual bool SendResponse(const QByteArray& requestId, ConstResponsePtr& response) const override;
	virtual bool SendRequest(const QByteArray& requestId, ConstRequestPtr& request) const override;

protected:
	// reimplemented (imod::CMultiModelDispatcherBase)
	virtual void OnModelChanged(int modelId, const istd::IChangeable::ChangeSet& changeSet) override;

	// reimplemented (ibase::TRuntimeStatusHanderCompWrap)
	virtual void OnSystemShutdown() override;

	// reimplemented (icomp::CComponentBase)
	virtual void OnComponentCreated() override;
	virtual void OnComponentDestroyed() override;

	// reimplemented (imtcom::IConnectionStatusProvider)
	virtual ConnectionStatus GetConnectionStatus() const override;

	// reimplemented (imtcom::IServer)
	virtual bool StartServer() override;
	virtual bool StopServer() override;
	virtual ServerStatus GetServerStatus() const override;

private:
	enum ModelId
	{
		MI_SSL_CONFIGURATION,
		MI_SERVER_CONNECTION
	};

	/**
		Get the message "query_data" with the answer to a query. A failed response has the member "status" (the HTTP status) and always an
		error in its payload.
	*/
	static QByteArray CreateQueryDataMessage(const QByteArray& queryId, const IResponse& response);

	bool EnsureServerStarted();

	/**
		Listen with a new server object, secure as the SSL configuration asks. If it asks for the encryption and it cannot be made, the
		server does not listen and has no server object: it is not started without the encryption.
	*/
	bool StartListening(const QHostAddress& address = QHostAddress::Any, quint16 port = 0);

	/**
		Get the address to listen on. Without the encryption and with \c AllowUnencryptedRemoteConnections off, an address of all
		interfaces is narrowed to the local host: the data would cross the network as plain text otherwise.
	*/
	QHostAddress GetListenAddress(const QHostAddress& address, bool isSecure) const;

	void StopListening();

	/**
		Get the encryption that the SSL configuration asks for.
		\return \c false if it is asked for, but cannot be made.
	*/
	bool GetSecureConnection(bool& isSecure, QSslConfiguration& sslConfiguration) const;

	/**
		Close the connections and listen again: after a change of the SSL configuration the clients connect again with it. The connections
		are closed as a client closes them: their workers finish through the usual disconnection and are used again.
	*/
	bool RestartServer();

	/**
		Start the server again with the changed SSL configuration, if the server is to work. The same configuration (the settings are
		loaded again) changes nothing, the connections stay.
	*/
	void RestartForSslConfiguration();

	/**
		Listen on the port of the server connection interface, if the port is changed and the server is to work (started on creation or
		by StartServer and not stopped). The established connections stay. When the new port cannot be listened on, the server stays
		on the previous port. A port of the system (0) or of no protocol (-1) is not followed.
	*/
	void MoveToConfiguredPort();

	/**
		Stop the threads of the connections and wait for them: they use the component.
	*/
	void StopConnectionThreads();

	/// Add an ID of a sender; the lock of the senders is held for writing.
	void InsertSenderLocked(const QByteArray& requestId, const QSharedPointer<CWebSocketSender>& senderPtr);

	/// Remove an ID of a sender; the lock of the senders is held for writing.
	void RemoveSenderLocked(const QByteArray& requestId, const CWebSocketSender* senderPtr) const;
	QSharedPointer<CWebSocketSender> GetSender(const QByteArray& requestId) const;

	/**
		Listen on another port with the same server object: the sockets of the established connections belong to it.
	*/
	bool ListenAgain(quint16 port);

	void OnSocketDisconnected(QWebSocket* webSocketPtr);

private Q_SLOTS:
	void HandleNewConnections();
	void OnTimeout();
	void OnAcceptError(QAbstractSocket::SocketError socketError);
	void OnSslErrors(const QList<QSslError> &errors);

protected:
	QTimer m_timer;

	// The clients that the running round of the pings has not reached yet
	QList<QWebSocket*> m_pingQueue;
	int m_pingPortion = 0;
	int m_pingTickCount = 0;
	istd::TDelPtr<QWebSocketServer> m_webSocketServerPtr;

	// Used only in the thread of the server
	QHash<QWebSocket*, std::shared_ptr<CWebSocketConnection>> m_connections;

	mutable QHash<QByteArray, QSharedPointer<CWebSocketSender>> m_senders;
	// The IDs of every sender: a client that disconnects must not search the IDs of all the others
	mutable QHash<const CWebSocketSender*, QSet<QByteArray>> m_senderIds;
	// The queries that wait for a response: the ID of the request -> the ID that the client has given. Their senders are in m_senders
	mutable QHash<QByteArray, QByteArray> m_queryIds;
	QHash<QByteArray, imtcom::IConnectionStatusProvider::ConnectionStatus> m_senderLoginStatusMap;
	mutable QReadWriteLock m_sendersLock;
private:
	I_REF(imthttp::IRequestServlet, m_requestServerHandlerCompPtr);
	I_REF(imthttp::IRequestServlet, m_requestClientHandlerCompPtr);
	I_REF(IProtocolEngine, m_protocolEngineCompPtr);
	I_REF(ISubscriberEngine, m_subscriberEngineCompPtr);
	I_ATTR(bool, m_startServerOnCreateAttrPtr);
	I_ATTR(bool, m_allowUnencryptedRemoteConnectionsAttrPtr);
	I_REF(imtcom::IServerConnectionInterface, m_webServerInterfaceCompPtr);
	I_REF(imod::IModel, m_webServerInterfaceModelCompPtr);
	I_REF(iprm::IParamsSet, m_sslConfigurationCompPtr);
	I_REF(imod::IModel, m_sslConfigurationModelCompPtr);
	I_REF(imtcom::ISslConfigurationManager, m_sslConfigurationManagerCompPtr);
	I_REF(IProtocolEngine, m_httpProtocolEngineCompPtr);
	I_ATTR(QByteArray, m_productId);
	I_REF(iprm::IOptionsList, m_subprotocolListCompPtr);

	QThreadPool m_messagePool;
	QThreadPool m_answerPool;

	bool m_isInitialized = false;

	/**
		The server is started (on creation or by StartServer) and not stopped by StopServer: a new port is taken by it.
	*/
	std::atomic<bool> m_isStartRequested = false;

	/**
		The port of the server connection interface that the server has tried last, -1 before. A port that could not be listened on is
		not tried again on each notification, only a changed one.
	*/
	int m_requestedPort = -1;
};


} // namespace imthttp


