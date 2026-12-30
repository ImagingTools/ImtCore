// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtWebSockets/QWebSocket>
#include <QtCore/QTimer>
#include <QtCore/QReadWriteLock>
#include <QtCore/QUrl>
#include <QtNetwork/QSslConfiguration>

// ACF includes
#include <ilog/TLoggerCompWrap.h>
#include <istd/TPointerVector.h>
#include <iprm/ITextParam.h>
#include <imod/TModelWrap.h>
#include <ibase/TRuntimeStatusHanderCompWrap.h>
#include <iprm/IParamsSet.h>
#include <iprm/IOptionsList.h>

// ImtCore includes
#include <imtcom/IServerConnectionInterface.h>
#include <imtcom/IConnectionController.h>
#include <imtcom/IConnectionStatusProvider.h>
#include <imthttp/IRequestServlet.h>
#include <imthttp/IProtocolEngine.h>
#include <imthttp/ITransport.h>
#include <imthttp/IResponseDispatcher.h>
#include <imtclientgql/IGqlClient.h>
#include <imtcom/ISslConfigurationManager.h>


namespace imtclientgql
{


class CWebSocketClientCompBase:public ibase::TRuntimeStatusHanderCompWrap <ilog::CLoggerComponentBase>
{
public:
	typedef ibase::TRuntimeStatusHanderCompWrap <ilog::CLoggerComponentBase> BaseClass;
	
	I_BEGIN_COMPONENT(CWebSocketClientCompBase);
		I_ASSIGN(m_sslConfigurationCompPtr, "SslConfiguration", "SSL Configuration is used by networking classes to relay information about an open SSL connection and to allow the server to control certain features of that connection.", false, "SslConfiguration")
		I_ASSIGN_TO(m_sslConfigurationModelCompPtr, m_sslConfigurationCompPtr, false)
		I_ASSIGN(m_sslConfigurationManagerCompPtr, "SslConfigurationManager", "SSL configuration manager, used to create an SSL configuration for server", false, "SslConfigurationManager")
		I_ASSIGN(m_subprotocolListCompPtr, "Subprotocols", "Web Socket subprotocols", false, "Subprotocols");
		I_ASSIGN(m_serverConnectionCompPtr, "ServerConnectionInterface", "Parameter of the server communication interface", true, "ServerConnectionInterface");
		I_ASSIGN_TO(m_serverConnectionModelCompPtr, m_serverConnectionCompPtr, false);
	I_END_COMPONENT;
		
protected:
	I_REF(iprm::IParamsSet, m_sslConfigurationCompPtr);
	I_REF(imod::IModel, m_sslConfigurationModelCompPtr);
	I_REF(imtcom::ISslConfigurationManager, m_sslConfigurationManagerCompPtr);
	I_REF(iprm::IOptionsList, m_subprotocolListCompPtr);
	I_REF(imtcom::IServerConnectionInterface, m_serverConnectionCompPtr);
	I_REF(imod::IModel, m_serverConnectionModelCompPtr);
};

class CWebSocketClientComp:
			public QObject,
			public CWebSocketClientCompBase,
			virtual public imthttp::ITransport,
			virtual public imtcom::IConnectionController,
			virtual public imthttp::IResponseDispatcher,
			virtual public IGqlClient,
			private imod::CMultiModelDispatcherBase
{
	Q_OBJECT
public:
	typedef CWebSocketClientCompBase BaseClass;
	typedef imod::CMultiModelDispatcherBase BaseClass2;

	I_BEGIN_COMPONENT(CWebSocketClientComp);
		I_REGISTER_INTERFACE(ITransport)
		I_REGISTER_INTERFACE(IResponseDispatcher)
		I_REGISTER_INTERFACE(imtcom::IConnectionController)
		I_REGISTER_INTERFACE(imtclientgql::IGqlClient)
		I_REGISTER_SUBELEMENT(ConnectionStatusProvider);
		I_REGISTER_SUBELEMENT_INTERFACE_T(ConnectionStatusProvider, imtcom::IConnectionStatusProvider, ExtractConnectionStatusProvider);
		I_REGISTER_SUBELEMENT_INTERFACE_T(ConnectionStatusProvider, istd::IChangeable, ExtractConnectionStatusProvider);
		I_REGISTER_SUBELEMENT_INTERFACE_T(ConnectionStatusProvider, imod::IModel, ExtractConnectionStatusProvider);
		I_ASSIGN(m_serverRequestHandlerCompPtr, "ServerRequestHandler", "Request handler registered for the server", false, "ServerRequestHandler");
		I_ASSIGN(m_clientRequestHandlerCompPtr, "ClientRequestHandler", "Request handler registered for the client", false, "ClientRequestHandler");
		I_ASSIGN(m_httpProtocolEngineCompPtr, "HttpProtocolEngine", "Http Protocol engine used in the http client", false, "ProtocolEngine");
		I_ASSIGN(m_protocolEngineCompPtr, "ProtocolEngine", "Protocol engine used in the client", true, "ProtocolEngine");
		I_ASSIGN(m_connectOnCreateAttrPtr, "ConnectOnCreate", "If enabled, the client will be connect to server on after component creation", true, true);
		I_ASSIGN(m_serverLoginAttrPtr, "ServerLoginParam", "Parameter providing the server login to be connected", false, "");
		I_ASSIGN(m_serverPasswordAttrPtr, "ServerPasswordParam", "Parameter providing the server password to be connected", false, "");
		I_ASSIGN(m_clientIdAttrPtr, "ClientId", "ID of the client that needs to be identified on the server. With the client-ID parameter it is its prefix, e.g. the product ID: the server identifies the client as <ClientId>-<ClientIdParam>", false, "");
		I_ASSIGN(m_clientIdCompPtr, "ClientIdParam", "Parameter providing the client-ID that needs to be identified on the server", false, "ClientIdParam");
		I_ASSIGN(m_productId, "ProductId", "Product-ID used with corresponded GraphQl requests", false, "");
		I_ASSIGN(m_silenceTimeoutAttrPtr, "SilenceTimeout", "Seconds without any message from the server after which the connection is taken as lost and opened again (the server sends a keep-alive every 5 s; not shorter than a request may wait), 0 turns the check off", true, 30);
	I_END_COMPONENT;

	CWebSocketClientComp();

	// reimplemented (imtclientgql::IGqlClient)
	// Not thread-safe: call only from the component thread.
	// NOTE: SendRequest() runs a nested event loop while waiting.
	virtual GqlResult SendRequest(GqlRequestPtr requestPtr, imtbase::IUrlParam* urlParamPtr = nullptr) const override;
	virtual bool SendRequestNoWait(GqlRequestPtr requestPtr, imtbase::IUrlParam* urlParamPtr = nullptr) const override;

	// reimplemented (imthttp::ITransport)
	// Thread-safe: the request is invoked with the qt auto connection mechanism
	virtual bool SendData(const QByteArray& data) const override;

	// reimplemented (imthttp::IResponseDispatcher)
	// Thread-safe: both send through SendData()
	virtual bool SendResponse(const QByteArray& requestId, imthttp::ConstResponsePtr& response) const override;
	virtual bool SendRequest(const QByteArray& requestId, imthttp::ConstRequestPtr& request) const override;

	// reimplemented (imtcom::IConnectionController)
	// Thread-safe: the request is queued to the component thread
	virtual bool Connect() override;
	virtual bool Disconnect() override;

protected:
	QByteArray Sign(const QByteArray& message, const QByteArray& key = "") const;

	// Builds the {"type":"query",...} envelope shared by SendRequest() and SendRequestNoWait();
	// 'key' receives the generated correlation id used to key m_queryDataMap.
	QByteArray BuildRequestEnvelope(const GqlRequestPtr& requestPtr, QString& key) const;

	// reimplemented (imod::CMultiModelDispatcherBase)
	virtual void OnModelChanged(int modelId, const istd::IChangeable::ChangeSet& changeSet) override;

	// Closes the connection, called on QCoreApplication::aboutToQuit
	void Shutdown();

	// reimplemented (icomp::CComponentBase)
	virtual void OnComponentCreated() override;
	virtual void OnComponentDestroyed() override;

Q_SIGNALS:
	void EmitQueryDataReceived(int resultCode = 1);

private:
	void OnTimeout();
	void OnSilenceTimeout();
	void RestartSilenceTimer();
	void OnWebSocketConnected();
	void OnWebSocketDisconnected();
	void OnWebSocketError(QAbstractSocket::SocketError error);
	void OnSslErrors(const QList<QSslError>& sslErrors);
	void OnWebSocketTextMessageReceived(const QString& message);
	void OnWebSocketBinaryMessageReceived(const QByteArray& message);
	// The client-ID sent to the server: the attribute or the parameter; with both <attribute>-<client ID of the installation> (see GetInstallationClientId)
	QString GetClientId() const;

protected:
	virtual void EnsureWebSocketConnection();

	// Connection lifecycle, changed only in the component's thread
	enum State
	{
		ST_IDLE,			///< Connection not wanted: ConnectOnCreate is off or Disconnect() was called
		ST_CONNECTING,		///< Socket opened, waiting for connected()
		ST_CONNECTED,
		ST_WAITING_RETRY,	///< Connection lost, the refresh timer opens the next one
		ST_RECONNECTING,	///< Aborted for new settings, the next connection opens on disconnected()
		ST_DISCONNECTING,	///< Closed by Disconnect(), becomes idle on disconnected()
		ST_SHUTDOWN
	};

	/**
		The settings that the connection is opened with: the address of the server and the encryption.
	*/
	struct SConnectionSettings
	{
		QUrl url;
		bool isSecure = false;
		QSslConfiguration sslConfiguration;

		bool operator==(const SConnectionSettings& other) const
		{
			return (url == other.url) && (isSecure == other.isSecure) && (sslConfiguration == other.sslConfiguration);
		}
	};

	SConnectionSettings GetConnectionSettings() const;

	void SetState(State state);
	void OpenConnection();
	void ProcessConnectRequest();
	void ProcessDisconnectRequest();

	/**
		Open the connection again if its settings are changed. A notification of the same settings (loaded again, or another part of the
		settings is changed) keeps the connection.
	*/
	void ProcessSettingsChanged();

	enum ModelId
	{
		MI_SSL_CONFIGURATION,
		MI_SERVER_CONNECTION
	};

	class NetworkOperation
	{
	public:
		NetworkOperation() = delete;
		NetworkOperation(int timeout, const CWebSocketClientComp* parent);
		~NetworkOperation();

		QEventLoop connectionLoop;
		bool timerFlag;
		QTimer timer;
	};

	class ConnectionStatusProvider:
				virtual public imtcom::IConnectionStatusProvider
	{
	public:
		ConnectionStatusProvider();
		virtual void SetConnectionStatus(ConnectionStatus status);

		// reimplemented (imtcom::IConnectionStatusProvider)
		virtual ConnectionStatus GetConnectionStatus() const override;

	private:
		ConnectionStatus m_connectionStatus;
	};

	template <typename InterfaceType>
	static InterfaceType* ExtractConnectionStatusProvider(CWebSocketClientComp& component)
	{
		return &component.m_connectionStatusProvider;
	}

private:
	/**
		Answer of the server to a request.
	*/
	struct QueryData
	{
		QByteArray body;
		/// Set by the server for a failed request only
		int httpStatus = 0;
	};

	I_REF(imthttp::IRequestServlet, m_serverRequestHandlerCompPtr);
	I_REF(imthttp::IRequestServlet, m_clientRequestHandlerCompPtr);
	I_REF(imthttp::IProtocolEngine, m_protocolEngineCompPtr);
	I_REF(imthttp::IProtocolEngine, m_httpProtocolEngineCompPtr);
	I_REF(iprm::ITextParam, m_webSocketServerLoginCompPtr);
	I_REF(iprm::ITextParam, m_webSocketServerPasswordCompPtr);
	I_REF(iprm::ITextParam, m_clientIdCompPtr);
	I_ATTR(bool, m_connectOnCreateAttrPtr);
	I_ATTR(QByteArray, m_serverLoginAttrPtr);
	I_ATTR(QByteArray, m_serverPasswordAttrPtr);
	I_ATTR(QByteArray, m_clientIdAttrPtr);
	I_ATTR(QByteArray, m_productId);
	I_ATTR(int, m_silenceTimeoutAttrPtr);

	mutable QWebSocket m_webSocket;
	QTimer m_refreshTimer;
	// TCP does not notice a peer that went away silently, a server keep-alive restarts it
	QTimer m_silenceTimer;
	State m_state = ST_IDLE;
	// A connection attempt failed: the retries are not logged until the client connects or the settings change
	bool m_isRetrying = false;
	// The settings of the last opened connection
	SConnectionSettings m_connectionSettings;
	// Identifies the current socket connection in the requests it delivers (publishers key the subscriptions by it)
	QByteArray m_connectionId;
	mutable QMap<QString, QueryData> m_queryDataMap;
	istd::TPointerVector<imthttp::IRequest> m_startQueries;
	istd::TPointerVector<imthttp::IRequest> m_cacheQueries;
	QAbstractSocket::SocketError m_lastSocketError;
	mutable QReadWriteLock m_queryDataMapLock;

	imod::TModelWrap<ConnectionStatusProvider> m_connectionStatusProvider;
};


} // namespace imtclientgql

