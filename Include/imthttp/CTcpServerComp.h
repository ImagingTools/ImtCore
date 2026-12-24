// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtNetwork/QSslConfiguration>
#include <QtNetwork/QTcpServer>
#include <QtNetwork/QTcpSocket>

// STL includes
#include <atomic>

// ACF includes
#include <istd/TPointerVector.h>
#include <ibase/TRuntimeStatusHanderCompWrap.h>
#include <ilog/TLoggerCompWrap.h>
#include <istd/TDelPtr.h>
#include <iprm/IParamsSet.h>
#include <ifile/IFileNameParam.h>
#include <imod/CMultiModelDispatcherBase.h>

// ImtCore includes
#include <imtcom/IServerConnectionInterface.h>
#include <imthttp/IRequest.h>
#include <imthttp/IRequestServlet.h>
#include <imthttp/IProtocolEngine.h>
#include <imthttp/IResponseDispatcher.h>
#include <imtcom/IServer.h>
#include <imthttp/CConnectionTimeoutTracker.h>
#include <imtcom/ISslConfigurationManager.h>


namespace imthttp
{


class CMultiThreadServer;


/**
	TCP-based communication server.
	The server uses the underlaying protocol engine for creation of requests and responses.
*/
class CTcpServerComp:
			public QObject,
			public ibase::TRuntimeStatusHanderCompWrap<ilog::CLoggerComponentBase>,
			private imod::CMultiModelDispatcherBase,
			virtual public IResponseDispatcher,
			virtual public imtcom::IServer
{
	Q_OBJECT
public:
	typedef ibase::TRuntimeStatusHanderCompWrap<ilog::CLoggerComponentBase> BaseClass;
	typedef imod::CMultiModelDispatcherBase BaseClass2;

	I_BEGIN_COMPONENT(CTcpServerComp);
		I_REGISTER_INTERFACE(IResponseDispatcher)
		I_REGISTER_INTERFACE(imtcom::IServer)
		I_ASSIGN(m_requestHandlerCompPtr, "RequestHandler", "Request handler registered for the server", true, "RequestHandler");
		I_ASSIGN(m_protocolEngineCompPtr, "ProtocolEngine", "Protocol engine used in the server", true, "ProtocolEngine");
		I_ASSIGN(m_threadsLimitAttrPtr, "ThreadsLimit", "Limit of the threads that read and write the data of the connections. A thread serves many connections, not more threads are used than the processor has cores (but up to 4)", true, 5);
		I_ASSIGN(m_connectionsLimitAttrPtr, "ConnectionsLimit", "Limit of the connections that are served at the same time. At the limit the server accepts no more of them: the next clients wait in the queue of the system until a connection is closed", true, 10000);
		I_ASSIGN(m_requestInactivityTimeoutAttrPtr, "RequestInactivityTimeoutMs", "Time in milliseconds without any data while a request is received or a response is sent (the incomplete HTTP request is answered with 408). 0 - no limit", true, 30000);
		I_ASSIGN(m_keepAliveTimeoutAttrPtr, "KeepAliveTimeoutMs", "Time in milliseconds without any activity of an idle connection, before the first request and between the requests. 0 - no limit", true, 15000);
		I_ASSIGN(m_requestProcessingTimeoutAttrPtr, "RequestProcessingTimeoutMs", "Time in milliseconds that a handler can work on a request. The request that is not answered in time gets 503 and the connection is closed, the handler is not stopped. 0 - no limit (a handler can work long, for example a calculation)", true, 0);
		I_ASSIGN(m_writeHighWatermarkAttrPtr, "WriteHighWatermark", "Limit of the unsent data of a connection in bytes. A response with a body that is read by parts is not read while the socket has so much unsent data, so a slow client slows the reading down and the memory does not depend on the size of the response", true, 1048576);
		I_ASSIGN(m_startServerOnCreateAttrPtr, "StartServerOnCreate", "If enabled, the server will be started on after component creation", true, true);
		I_ASSIGN(m_serverConnnectionInterfaceCompPtr, "ServerInterface", "Parameter providing the server connection interface to be listened. A change of its HTTP port moves the server to the new port", true, "ServerInterface");
		I_ASSIGN_TO(m_serverConnectionInterfaceModelCompPtr, m_serverConnnectionInterfaceCompPtr, false);
		I_ASSIGN(m_sslConfigurationCompPtr, "SslConfiguration", "SSL Configuration is used by networking classes to relay information about an open SSL connection and to allow the server to control certain features of that connection.", false, "SslConfiguration")
		I_ASSIGN_TO(m_sslConfigurationModelCompPtr, m_sslConfigurationCompPtr, false)
		I_ASSIGN(m_sslConfigurationManagerCompPtr, "SslConfigurationManager", "SSL configuration manager, used to create an SSL configuration for server", false, "SslConfigurationManager")
		I_ASSIGN(m_allowUnencryptedRemoteConnectionsAttrPtr, "AllowUnencryptedRemoteConnections", "Accept unencrypted connections from other hosts. Off: without SSL the server listens on the local host (127.0.0.1) only, for a reverse proxy on the same host that terminates TLS", false, true);
	I_END_COMPONENT

	CTcpServerComp();
	~CTcpServerComp();

	imthttp::IRequestServlet* GetRequestServlet();
	imthttp::IProtocolEngine* GetProtocolEngine();
	int GetThreadsLimit();
	int GetConnectionsLimit() const;

	/**
		Get the time limits of the connections of the server.
	*/
	CConnectionTimeoutConfig GetConnectionTimeoutConfig() const;

	/**
		Get the limit of the unsent data of a connection in bytes. A response with a body that is read by parts (see
		IStreamingResponse) is read only while the unsent data of the socket are less than the limit.
	*/
	qint64 GetWriteHighWatermark() const;

protected:
	// reimplemented (imod::CMultiModelDispatcherBase)
	virtual void OnModelChanged(int modelId, const istd::IChangeable::ChangeSet& changeSet) override;

	// reimplemented (ibase::TRuntimeStatusHanderCompWrap)
	virtual void OnSystemShutdown() override;

	// reimplemented (icomp::CComponentBase)
	virtual void OnComponentCreated() override;
	virtual void OnComponentDestroyed() override;

	// reimplemented (imthttp::IResponseDispatcher)
	virtual bool SendResponse(const QByteArray& requestId, ConstResponsePtr& response) const override;
	virtual bool SendRequest(const QByteArray& requestId, ConstRequestPtr& request) const override;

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

	bool StartListening(const QHostAddress& address = QHostAddress::Any, quint16 port = 0);
	bool EnsureServerStarted();

	/**
		Get the address to listen on. Without the encryption and with \c AllowUnencryptedRemoteConnections off, an address of all
		interfaces is narrowed to the local host: the data would cross the network as plain text otherwise.
	*/
	QHostAddress GetListenAddress(const QHostAddress& address, bool isSecure) const;

	/**
		Get the encryption that the SSL configuration asks for.
		\return \c false if it is asked for, but cannot be made.
	*/
	bool GetSecureConnection(bool& isSecure, QSslConfiguration& sslConfiguration) const;

	/**
		Set the encryption of the next connections as the SSL configuration asks.
		\return \c false if it is asked for, but cannot be made: the server must not listen then.
	*/
	bool ApplySecureConnection();

	/**
		Listen on the port of the server connection interface, if the port is changed and the server is to work (started on creation or
		by StartServer and not stopped). When the new port cannot be listened on, the server stays on the previous port. A port of the
		system (0) or of no protocol (-1) is not followed.
	*/
	void MoveToConfiguredPort();

	/**
		Start the server again with the changed SSL configuration, if the server is to work. The same configuration (the settings are
		loaded again) changes nothing.
	*/
	void RestartForSslConfiguration();

private Q_SLOTS:
	void OnNewThreadConnection(const IRequest* request, const QByteArray& subCommandId);

private:
	I_REF(imthttp::IRequestServlet, m_requestHandlerCompPtr);
	I_REF(IProtocolEngine, m_protocolEngineCompPtr);
	I_REF(imtcom::IServerConnectionInterface, m_serverConnnectionInterfaceCompPtr);
	I_REF(imod::IModel, m_serverConnectionInterfaceModelCompPtr);
	I_REF(iprm::IParamsSet, m_sslConfigurationCompPtr);
	I_REF(imod::IModel, m_sslConfigurationModelCompPtr);
	I_REF(imtcom::ISslConfigurationManager, m_sslConfigurationManagerCompPtr);

	I_ATTR(int, m_threadsLimitAttrPtr);
	I_ATTR(int, m_connectionsLimitAttrPtr);
	I_ATTR(bool, m_allowUnencryptedRemoteConnectionsAttrPtr);
	I_ATTR(int, m_requestInactivityTimeoutAttrPtr);
	I_ATTR(int, m_keepAliveTimeoutAttrPtr);
	I_ATTR(int, m_requestProcessingTimeoutAttrPtr);
	I_ATTR(int, m_writeHighWatermarkAttrPtr);
	I_ATTR(bool, m_startServerOnCreateAttrPtr);
	I_ATTR(bool, m_isMultiThreadingAttrPtr);


	istd::TDelPtr<CMultiThreadServer> m_serverPtr;

	typedef istd::TPointerVector<IRequest> Requests;
	Requests m_requests;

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


