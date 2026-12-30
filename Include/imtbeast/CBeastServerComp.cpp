// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtbeast/CBeastServerComp.h>


// Qt includes
#include <QtNetwork/QSslCertificate>
#include <QtNetwork/QSslKey>

// ACF includes
#include <iprm/IEnableableParam.h>
#include <iprm/TParamsPtr.h>
#include <istd/CChangeNotifier.h>

// ImtCore includes
#include <imtcom/CRequestSender.h>


namespace imtbeast
{


// public methods

CBeastServerComp::CBeastServerComp()
{
}


CBeastServerComp::~CBeastServerComp()
{
}


int CBeastServerComp::GetConnectionCount() const
{
	return m_connectionManagerPtr ? m_connectionManagerPtr->GetNetwork().GetConnectionCount() : 0;
}


// reimplemented (imthttp::IResponseDispatcher)

bool CBeastServerComp::SendResponse(const QByteArray& requestId, imthttp::ConstResponsePtr& response) const
{
	return m_connectionManagerPtr && m_connectionManagerPtr->SendResponse(requestId, response);
}


bool CBeastServerComp::SendRequest(const QByteArray& requestId, imthttp::ConstRequestPtr& request) const
{
	return m_connectionManagerPtr && request.IsValid() && m_connectionManagerPtr->SendRequest(requestId, *request);
}


// reimplemented (imtcom::IConnectionStatusProvider)

imtcom::IConnectionStatusProvider::ConnectionStatus CBeastServerComp::GetConnectionStatus() const
{
	return imtcom::IConnectionStatusProvider::CS_UNKNOWN;
}


// reimplemented (imtcom::IServer)

bool CBeastServerComp::StartServer()
{
	m_isStartRequested = true;

	return ApplyConnectionSettings(true);
}


bool CBeastServerComp::StopServer()
{
	m_isStartRequested = false;

	StopListening();

	return true;
}


imtcom::IServer::ServerStatus CBeastServerComp::GetServerStatus() const
{
	return (m_connectionManagerPtr && m_connectionManagerPtr->GetNetwork().IsListening(CNetworkServer::PR_MAIN)) ? SS_LISTENING : SS_NOT_STARTED;
}


// protected methods

// reimplemented (imod::CMultiModelDispatcherBase)

void CBeastServerComp::OnModelChanged(int /*modelId*/, const istd::IChangeable::ChangeSet& /*changeSet*/)
{
	if (!m_isInitialized){
		return;
	}

	// The settings can be changed in the thread of a request
	QMetaObject::invokeMethod(this, [this](){
		// Checked when the queued call runs: the server can be stopped meanwhile
		if (m_isStartRequested){
			ApplyConnectionSettings(false);
		}
	}, Qt::AutoConnection);
}


// reimplemented (ibase::TRuntimeStatusHanderCompWrap)

void CBeastServerComp::OnSystemShutdown()
{
	BaseClass2::UnregisterAllModels();
}


// reimplemented (icomp::CComponentBase)

void CBeastServerComp::OnComponentCreated()
{
	BaseClass::OnComponentCreated();

	// Before the first request to another server is made by a thread of a pool, see imthttp::CWorkerManagerComp
	imtcom::CRequestSender::InitializeNetworkBackend();

	NetworkSettings settings = GetNetworkSettings();
	if (m_subprotocolListCompPtr.IsValid()){
		for (int index = 0; index < m_subprotocolListCompPtr->GetOptionsCount(); ++index){
			settings.webSocketSubprotocols.append(QString::fromUtf8(m_subprotocolListCompPtr->GetOptionId(index)));
		}
	}

	m_connectionManagerPtr = std::make_unique<CConnectionManager>(settings, GetMessageThreads());
	connect(
				m_connectionManagerPtr.get(),
				&CConnectionManager::ClientStatusChanged,
				this,
				[this](const QByteArray& clientId, imtcom::IConnectionStatusProvider::ConnectionStatus status){ OnClientStatusChanged(clientId, status); },
				Qt::DirectConnection);
	// The log takes the messages of all threads
	connect(m_connectionManagerPtr.get(), &CConnectionManager::WarningOccurred, this, [this](const QString& message){ SendWarningMessage(0, message); }, Qt::DirectConnection);
	connect(m_connectionManagerPtr.get(), &CConnectionManager::DetailOccurred, this, [this](const QString& message){ SendVerboseMessage(message); }, Qt::DirectConnection);

	if (m_sslConfigurationModelCompPtr.IsValid() && m_sslConfigurationManagerCompPtr.IsValid()){
		BaseClass2::RegisterModel(m_sslConfigurationModelCompPtr.GetPtr(), MI_SSL_CONFIGURATION);
	}

	if (m_serverInterfaceModelCompPtr.IsValid()){
		BaseClass2::RegisterModel(m_serverInterfaceModelCompPtr.GetPtr(), MI_SERVER_CONNECTION);
	}

	if (*m_startServerOnCreateAttrPtr){
		m_isStartRequested = true;

		ApplyConnectionSettings(true);
	}

	m_isInitialized = true;

	// Queued: the handlers use components that are created after this one. Created with the first request instead, in a thread of a pool,
	// they could wait for this thread
	QMetaObject::invokeMethod(this, [this](){ CreateRequestHandlers(); }, Qt::QueuedConnection);
}


void CBeastServerComp::OnComponentDestroyed()
{
	// First: a notification from another thread does not start the server again
	BaseClass2::UnregisterAllModels();

	m_isStartRequested = false;
	m_isDestroying = true;

	if (m_connectionManagerPtr){
		// While the component has its references: the servlets are used until the end of this call
		m_connectionManagerPtr->Stop();
	}

	BaseClass::OnComponentDestroyed();
}


// private methods

void CBeastServerComp::CreateRequestHandlers()
{
	if (m_isDestroying){
		return;
	}

	Servlets servlets;
	servlets.httpProtocolEnginePtr = m_httpProtocolEngineCompPtr.GetPtr();
	servlets.httpRequestHandlerPtr = m_httpRequestHandlerCompPtr.GetPtr();
	servlets.webSocketProtocolEnginePtr = m_webSocketProtocolEngineCompPtr.GetPtr();
	servlets.webSocketRequestHandlerPtr = m_webSocketRequestHandlerCompPtr.GetPtr();
	servlets.webSocketClientHandlerPtr = m_webSocketClientHandlerCompPtr.GetPtr();
	if (m_productIdAttrPtr.IsValid()){
		servlets.productId = *m_productIdAttrPtr;
	}

	// Not before the components of the application are created: their creation is one call of the main thread, this one comes after it
	m_connectionManagerPtr->StartAccepting(servlets);
}


bool CBeastServerComp::ApplyConnectionSettings(bool isForced)
{
	if (!m_connectionManagerPtr || !m_serverInterfaceCompPtr.IsValid()){
		return false;
	}

	bool isSecure = false;
	if (!ApplyEncryption(isSecure)){
		// The server that is asked to be secure must not work without the encryption: the clients would send the data as plain text
		StopListening();

		return false;
	}

	const QHostAddress address = GetListenAddress(isSecure);
	const int mainPort = m_serverInterfaceCompPtr->GetPort(imtcom::IServerConnectionInterface::PT_HTTP);
	const int webSocketPort = m_serverInterfaceCompPtr->GetPort(imtcom::IServerConnectionInterface::PT_WEBSOCKET);
	const bool isWebSocketPortUsed = (webSocketPort > 0) && (webSocketPort != mainPort);
	if (!isWebSocketPortUsed || (m_connectionManagerPtr->GetNetwork().GetPort(CNetworkServer::PR_WEBSOCKET) == mainPort)){
		// First: the main port can take its number
		m_connectionManagerPtr->GetNetwork().StopListening(CNetworkServer::PR_WEBSOCKET);
		m_requestedPorts[CNetworkServer::PR_WEBSOCKET] = RequestedPort();
	}

	bool retVal = ApplyPort(CNetworkServer::PR_MAIN, address, mainPort, isForced);
	if (isWebSocketPortUsed){
		retVal = ApplyPort(CNetworkServer::PR_WEBSOCKET, address, webSocketPort, isForced) && retVal;
	}

	return retVal;
}


bool CBeastServerComp::ApplyPort(CNetworkServer::PortRole role, const QHostAddress& address, int port, bool isForced)
{
	RequestedPort& requestedPort = m_requestedPorts[role];
	const bool isSameRequested = (port == requestedPort.port) && (address == requestedPort.address);
	// The port 0 is any free one
	if (isSameRequested && m_connectionManagerPtr->GetNetwork().IsListening(role) && ((port == 0) || (m_connectionManagerPtr->GetNetwork().GetPort(role) == port))){
		return true;
	}

	if (isSameRequested && !isForced){
		// The settings are loaded again unchanged. A port that could not be listened on is tried again only when it is changed
		return false;
	}

	if ((port < 0) || (port > 65535)){
		SendErrorMessage(0, QStringLiteral("The server for HTTP and WebSocket has no valid port to listen on: %1").arg(port));

		return false;
	}

	const quint16 previousPort = m_connectionManagerPtr->GetNetwork().GetPort(role);
	if (previousPort == port){
		// The same port with another address
		m_connectionManagerPtr->GetNetwork().StopListening(role);
	}

	requestedPort.port = port;
	requestedPort.address = address;

	QString errorMessage;
	if (!m_connectionManagerPtr->GetNetwork().Listen(role, address, quint16(port), errorMessage)){
		SendErrorMessage(0, QStringLiteral("The server for HTTP and WebSocket could not be started on port %1. Error: %2").arg(port).arg(errorMessage));
		if (m_connectionManagerPtr->GetNetwork().IsListening(role)){
			SendErrorMessage(0, QStringLiteral("The server for HTTP and WebSocket stays on port %1").arg(previousPort));
		}

		return false;
	}

	SendInfoMessage(0, QStringLiteral("The server for HTTP and WebSocket successfully started on port %1").arg(m_connectionManagerPtr->GetNetwork().GetPort(role)));

	return true;
}


void CBeastServerComp::StopListening()
{
	if (m_connectionManagerPtr){
		m_connectionManagerPtr->GetNetwork().StopListening(CNetworkServer::PR_MAIN);
		m_connectionManagerPtr->GetNetwork().StopListening(CNetworkServer::PR_WEBSOCKET);
	}

	// The next settings are applied also if their ports are the same: the server can have been stopped for a missing certificate
	for (RequestedPort& requestedPort : m_requestedPorts){
		requestedPort = RequestedPort();
	}
}


bool CBeastServerComp::ApplyEncryption(bool& isSecure)
{
	iprm::TParamsPtr<iprm::IEnableableParam> sslEnableParamPtr(m_sslConfigurationCompPtr.GetPtr(), imtcom::ISslConfigurationManager::ParamKeys::s_enableSslModeParamKey);

	isSecure = sslEnableParamPtr.IsValid() && sslEnableParamPtr->IsEnabled();

	QSslConfiguration configuration;
	if (isSecure){
		if (!m_sslConfigurationManagerCompPtr.IsValid() || !m_sslConfigurationManagerCompPtr->CreateSslConfiguration(*m_sslConfigurationCompPtr, configuration)){
			SendErrorMessage(0, QStringLiteral("Could not enable secure connection (SSL), the server for HTTP and WebSocket is not started"));
			m_isEncryptionApplied = false;

			return false;
		}
	}

	if (m_isEncryptionApplied && (m_isSecure == isSecure) && (m_sslConfiguration == configuration)){
		return true;
	}

	TlsSettings settings;
	QString errorMessage;
	if (isSecure && !CreateTlsSettings(configuration, settings)){
		errorMessage = QStringLiteral("The certificate or the private key is missing");
	}

	if (m_isSecure && !isSecure && !IsUnencryptedRemoteAllowed()){
		// Before the encryption is off: the port is open for other hosts, and stays so if the next one cannot be listened on
		StopListening();
	}

	if (!errorMessage.isEmpty() || !m_connectionManagerPtr->GetNetwork().SetTls(isSecure ? &settings : nullptr, errorMessage)){
		SendErrorMessage(0, QStringLiteral("Could not enable secure connection (SSL), the server for HTTP and WebSocket is not started. Error: %1").arg(errorMessage));
		m_isEncryptionApplied = false;

		return false;
	}

	m_isEncryptionApplied = true;
	m_isSecure = isSecure;
	m_sslConfiguration = configuration;

	return true;
}


bool CBeastServerComp::IsUnencryptedRemoteAllowed() const
{
	return !m_allowUnencryptedRemoteConnectionsAttrPtr.IsValid() || *m_allowUnencryptedRemoteConnectionsAttrPtr;
}


QHostAddress CBeastServerComp::GetListenAddress(bool isSecure) const
{
	if (isSecure || IsUnencryptedRemoteAllowed()){
		return QHostAddress(QHostAddress::Any);
	}

	SendWarningMessage(0, QStringLiteral("The server for HTTP and WebSocket has no secure connection (SSL): it accepts connections from the local host only. Enable SSL, or set 'AllowUnencryptedRemoteConnections' to accept unencrypted connections from the network"));

	return QHostAddress(QHostAddress::LocalHost);
}


bool CBeastServerComp::CreateTlsSettings(const QSslConfiguration& configuration, TlsSettings& settings)
{
	const QList<QSslCertificate> certificateChain = configuration.localCertificateChain();
	for (const QSslCertificate& certificate : certificateChain){
		settings.certificateChain += certificate.toPem();
	}

	settings.privateKey = configuration.privateKey().toPem();
	settings.isTls13Required = (configuration.protocol() == QSsl::TlsV1_3) || (configuration.protocol() == QSsl::TlsV1_3OrLater);

	if (configuration.peerVerifyMode() == QSslSocket::VerifyPeer){
		const QList<QSslCertificate> authorities = configuration.caCertificates();
		for (const QSslCertificate& certificate : authorities){
			settings.clientAuthorities += certificate.toPem();
		}

		if (settings.clientAuthorities.isEmpty()){
			// The clients have to be checked and there is nothing to check them with
			return false;
		}
	}

	return !settings.certificateChain.isEmpty() && !settings.privateKey.isEmpty();
}


void CBeastServerComp::OnClientStatusChanged(const QByteArray& clientId, imtcom::IConnectionStatusProvider::ConnectionStatus status)
{
	const bool isConnected = (status == imtcom::IConnectionStatusProvider::CS_CONNECTED);
	istd::IChangeable::ChangeSet changeSet(status, isConnected ? QStringLiteral("Login") : QStringLiteral("Logout"));
	changeSet.SetChangeInfo("ClientId", clientId);
	istd::CChangeNotifier notifier(this, &changeSet);
}


} // namespace imtbeast


