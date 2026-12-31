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

	try{
		m_connectionManagerPtr = std::make_unique<CConnectionManager>(settings, GetMessageThreads());
	}
	catch (const std::exception& error){
		SendErrorMessage(0, QStringLiteral("Could not start the server threads: %1").arg(QString::fromLocal8Bit(error.what())));

		return;
	}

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
	if ((m_requestedAddress == address) && (m_requestedMainPort == mainPort) && (m_requestedWebSocketPort == webSocketPort)
			&& (m_arePortsApplied || !isForced)){
		return m_arePortsApplied;
	}

	// Changing the bind address may require releasing the same ports before the new bind.
	if (!m_requestedAddress.isNull() && (m_requestedAddress != address)){
		StopListening();
	}

	m_requestedAddress = address;
	m_requestedMainPort = mainPort;
	m_requestedWebSocketPort = webSocketPort;
	m_arePortsApplied = false;

	if ((mainPort < 0) || (mainPort > 65535) || (webSocketPort > 65535)){
		SendErrorMessage(0, QStringLiteral("Invalid server ports %1 and %2").arg(mainPort).arg(webSocketPort));

		return false;
	}

	QString errorMessage;
	CNetworkServer& network = m_connectionManagerPtr->GetNetwork();
	if (!network.Listen(address, quint16(mainPort), webSocketPort > 0 ? quint16(webSocketPort) : 0, errorMessage)){
		SendErrorMessage(0, QStringLiteral("Cannot start HTTP and WebSocket on ports %1 and %2. %3").arg(mainPort).arg(webSocketPort).arg(errorMessage));

		return false;
	}

	m_arePortsApplied = true;
	SendInfoMessage(0, QStringLiteral("Listening on port %1").arg(network.GetPort(CNetworkServer::PR_MAIN)));
	if (network.IsListening(CNetworkServer::PR_WEBSOCKET)){
		SendInfoMessage(0, QStringLiteral("Listening on port %1").arg(network.GetPort(CNetworkServer::PR_WEBSOCKET)));
	}

	return true;
}


void CBeastServerComp::StopListening()
{
	if (m_connectionManagerPtr){
		m_connectionManagerPtr->GetNetwork().StopListening(CNetworkServer::PR_MAIN);
		m_connectionManagerPtr->GetNetwork().StopListening(CNetworkServer::PR_WEBSOCKET);
	}

	m_requestedAddress.clear();
	m_arePortsApplied = false;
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
	typedef imtcom::IConnectionStatusProvider Status;
	// The subscription managers look for the flag, CAgentChangeObserverComp of Agentino for the status, which was the only ID in imthttp
	istd::IChangeable::ChangeSet changeSet = isConnected
				? istd::IChangeable::ChangeSet(Status::CF_CONNECTED, Status::CS_CONNECTED, QStringLiteral("Login"))
				: istd::IChangeable::ChangeSet(Status::CF_DISCONNECTED, QStringLiteral("Logout"));
	changeSet.SetChangeInfo("ClientId", clientId);
	istd::CChangeNotifier notifier(this, &changeSet);
}


} // namespace imtbeast


