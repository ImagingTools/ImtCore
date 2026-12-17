// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtmqtt/CMqttBrokerComp.h>

// ACF includes
#include <iprm/TParamsPtr.h>
#include <iprm/IEnableableParam.h>

// ImtCore includes
#include <imtmqtt/CMqttBroker.h>


namespace imtmqtt
{


CMqttBrokerComp::CMqttBrokerComp() = default;


CMqttBrokerComp::~CMqttBrokerComp()
{
	StopServer();
}


bool CMqttBrokerComp::StartServer()
{
	if(m_brokerPtr && m_brokerPtr->IsRunning()){
		return true;
	}

	const int port = *m_portAttrPtr;
	if(port < 0 || port > 65535){
		SendErrorMessage(0, QStringLiteral("Invalid MQTT port"));
		return false;
	}
	QHostAddress address(QHostAddress::Any);
	const QString host = *m_hostAddressAttrPtr;
	if(!host.isEmpty() && !address.setAddress(host)){
		SendErrorMessage(0, QStringLiteral("Invalid MQTT listening address"));
		return false;
	}

	QSslConfiguration ssl;
	iprm::TParamsPtr<iprm::IEnableableParam> sslEnable(m_sslConfigurationCompPtr.GetPtr(),
		imtcom::ISslConfigurationManager::ParamKeys::s_enableSslModeParamKey);
	if(sslEnable.IsValid() && sslEnable->IsEnabled()){
		if(!m_sslConfigurationManagerCompPtr.IsValid() ||
			!m_sslConfigurationManagerCompPtr->CreateSslConfiguration(*m_sslConfigurationCompPtr, ssl) || ssl.isNull()){
			SendErrorMessage(0, QStringLiteral("Cannot configure MQTT TLS; server not started"));
			return false;
		}
	}

	if(!m_brokerPtr){
		CMqttBrokerConfig config;
		config.threadCount = *m_threadCountAttrPtr;
		config.maxConnections = *m_maxConnectionsAttrPtr;
		config.maxPacketSize = *m_maxPacketSizeAttrPtr;
		config.maxInflightMessages = *m_maxInflightMessagesAttrPtr;
		config.maxQueuedMessages = *m_maxQueuedMessagesAttrPtr;
		config.connectTimeoutMs = *m_connectTimeoutMsAttrPtr;
		config.maxClientIdLength = *m_maxClientIdLengthAttrPtr;
		config.maxWriteBufferSize = *m_maxWriteBufferSizeAttrPtr;
		config.sessionExpirySec = *m_sessionExpirySecAttrPtr;
		config.isAckAfterSink = *m_isAckAfterSinkAttrPtr;
		config.isDurableStorageRequired = *m_isDurableStorageRequiredAttrPtr;
		config.isAnonymousAllowed = *m_isAnonymousAllowedAttrPtr;
		m_brokerPtr = std::make_unique<CMqttBroker>(config);
		m_brokerPtr->SetLogPtr(GetLogPtr());
		m_brokerPtr->SetAuthenticator(m_authenticatorCompPtr.GetPtr());
		m_brokerPtr->SetAuthorizer(m_authorizerCompPtr.GetPtr());
		m_brokerPtr->SetMessageSink(m_messageSinkCompPtr.GetPtr());
		m_brokerPtr->SetRetainedStore(m_retainedStoreCompPtr.GetPtr());
		m_brokerPtr->SetSessionStore(m_sessionStoreCompPtr.GetPtr());
	}

	if(!m_authenticatorCompPtr.IsValid()){
		SendWarningMessage(0, QStringLiteral("MQTT authenticator not configured"));
	}
	if(!m_authorizerCompPtr.IsValid()){
		SendWarningMessage(0, QStringLiteral("MQTT authorizer not configured"));
	}
	if(!m_messageSinkCompPtr.IsValid()){
		SendWarningMessage(0, QStringLiteral("MQTT message sink not configured"));
	}
	if(!m_retainedStoreCompPtr.IsValid()){
		SendWarningMessage(0, QStringLiteral("MQTT retained store not configured"));
	}
	if(!m_sessionStoreCompPtr.IsValid()){
		SendWarningMessage(0, QStringLiteral("MQTT session store not configured; sessions will not survive process restart"));
	}
	return m_brokerPtr->Start(address, static_cast<quint16>(port), ssl);
}


bool CMqttBrokerComp::StopServer()
{
	if(m_brokerPtr){
		m_brokerPtr->Stop();
	}
	return true;
}


imtrest::IServer::ServerStatus CMqttBrokerComp::GetServerStatus() const
{
	return m_brokerPtr && m_brokerPtr->IsRunning() ? SS_LISTENING : SS_NOT_STARTED;
}


bool CMqttBrokerComp::PublishMessage(const CMqttMessage& message)
{
	return m_brokerPtr && m_brokerPtr->IsRunning() && m_brokerPtr->PublishMessage(message);
}


int CMqttBrokerComp::GetConnectionCount() const
{
	return m_brokerPtr ? m_brokerPtr->GetConnectionCount() : 0;
}


QList<CMqttClientInfo> CMqttBrokerComp::GetConnectedClients() const
{
	return m_brokerPtr ? m_brokerPtr->GetConnectedClients() : QList<CMqttClientInfo>();
}


bool CMqttBrokerComp::IsClientConnected(const QByteArray& clientId) const
{
	return m_brokerPtr && m_brokerPtr->IsClientConnected(clientId);
}


int CMqttBrokerComp::GetSessionCount() const
{
	return m_brokerPtr ? m_brokerPtr->GetSessionCount() : 0;
}


void CMqttBrokerComp::OnComponentCreated()
{
	BaseClass::OnComponentCreated();
	if(*m_isStartServerOnCreateAttrPtr){
		StartServer();
	}
}


void CMqttBrokerComp::OnComponentDestroyed()
{
	StopServer();
	m_brokerPtr.reset();
	BaseClass::OnComponentDestroyed();
}


void CMqttBrokerComp::OnSystemShutdown()
{
	StopServer();
	BaseClass::OnSystemShutdown();
}


} // namespace imtmqtt
