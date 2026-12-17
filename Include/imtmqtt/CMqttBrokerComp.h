// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// STL includes
#include <memory>

// Qt includes
#include <QtCore/QObject>

// ACF includes
#include <ibase/TRuntimeStatusHanderCompWrap.h>
#include <ilog/TLoggerCompWrap.h>
#include <iprm/IParamsSet.h>

// ImtCore includes
#include <imtcom/ISslConfigurationManager.h>
#include <imtmqtt/IMqttAuthenticator.h>
#include <imtmqtt/IMqttAuthorizer.h>
#include <imtmqtt/IMqttBrokerStatus.h>
#include <imtmqtt/IMqttMessageSink.h>
#include <imtmqtt/IMqttPublisher.h>
#include <imtmqtt/IMqttRetainedStore.h>
#include <imtmqtt/IMqttSessionStore.h>
#include <imtrest/IServer.h>


namespace imtmqtt
{


class CMqttBroker;


/**
	MQTT broker as an ACF component: fills CMqttBrokerConfig from the attributes, gives the referenced components to
	CMqttBroker and starts it.
	The server starts when the component is created if StartServerOnCreate is set, and stops on the shutdown of the system.
	TLS is on when the SSL configuration has the SSL mode enabled; the configuration is made by the SSL configuration
	manager, as for imtrest::CTcpServerComp.
	The optional references: without Authenticator only the anonymous access decides (AllowAnonymous), without Authorizer
	every client may publish and subscribe everywhere, without MessageSink the messages only go to the subscribers,
	without RetainedStore the retain flag is ignored. Each missing reference is logged once at the start.
*/
class CMqttBrokerComp:
			public QObject,
			public ibase::TRuntimeStatusHanderCompWrap<ilog::CLoggerComponentBase>,
			virtual public imtrest::IServer,
			virtual public IMqttPublisher,
			virtual public IMqttBrokerStatus
{
	Q_OBJECT
public:
	using BaseClass = ibase::TRuntimeStatusHanderCompWrap<ilog::CLoggerComponentBase>;

	I_BEGIN_COMPONENT(CMqttBrokerComp);
		I_REGISTER_INTERFACE(imtrest::IServer);
		I_REGISTER_INTERFACE(IMqttPublisher);
		I_REGISTER_INTERFACE(IMqttBrokerStatus);
		// Keep each registration function below the MSVC C2603 static-object limit.
		[&](){
			I_ASSIGN(m_authenticatorCompPtr, "Authenticator", "Check of the connecting clients", false, "MqttAuthenticator");
			I_ASSIGN(m_authorizerCompPtr, "Authorizer", "Rights of the clients on the topics", false, "MqttAuthorizer");
			I_ASSIGN(m_messageSinkCompPtr, "MessageSink", "Receiver of the messages that the clients publish", false, "MqttMessageSink");
			I_ASSIGN(m_retainedStoreCompPtr, "RetainedStore", "Storage of the retained messages", false, "MqttRetainedStore");
			I_ASSIGN(m_sessionStoreCompPtr, "SessionStore", "Storage of durable MQTT sessions", false, "MqttSessionStore");
		}();
		[&](){
			I_ASSIGN(m_sslConfigurationCompPtr, "SslConfiguration", "Parameters of TLS; TLS is on when its SSL mode is enabled", false, "SslConfiguration");
			I_ASSIGN(m_sslConfigurationManagerCompPtr, "SslConfigurationManager", "Creates the TLS configuration from the parameters", false, "SslConfigurationManager");
			I_ASSIGN(m_hostAddressAttrPtr, "HostAddress", "Address to listen on; empty - all addresses", true, "");
			I_ASSIGN(m_portAttrPtr, "Port", "TCP port; 1883 is the port of MQTT, 8883 of MQTT over TLS", true, 1883);
			I_ASSIGN(m_threadCountAttrPtr, "ThreadCount", "Number of the worker threads", true, 4);
		}();
		[&](){
			I_ASSIGN(m_maxConnectionsAttrPtr, "MaxConnections", "Largest number of the open connections, 0 - no limit", true, 10000);
			I_ASSIGN(m_maxPacketSizeAttrPtr, "MaxPacketSize", "Largest size of a packet in bytes; a larger packet closes the connection", true, 262144);
			I_ASSIGN(m_maxInflightMessagesAttrPtr, "MaxInflightMessages", "Largest number of the unacknowledged messages of QoS 1 and 2 sent to a client", true, 20);
			I_ASSIGN(m_maxQueuedMessagesAttrPtr, "MaxQueuedMessages", "Largest number of the messages waiting in the queue of a session", true, 1000);
			I_ASSIGN(m_connectTimeoutMsAttrPtr, "ConnectTimeoutMs", "Time from the opening of a connection to its CONNECT packet in milliseconds, TLS handshake included", true, 10000);
		}();
		[&](){
			I_ASSIGN(m_maxClientIdLengthAttrPtr, "MaxClientIdLength", "Largest length of the client id in bytes, at least 23", true, 256);
			I_ASSIGN(m_maxWriteBufferSizeAttrPtr, "MaxWriteBufferSize", "Largest amount of the unsent data of a connection in bytes; a slower client is disconnected. 0 - no limit", true, 4194304);
			I_ASSIGN(m_sessionExpirySecAttrPtr, "SessionExpirySec", "Lifetime of the stored session of a disconnected client in seconds, 0 - no limit", true, 604800);
			I_ASSIGN(m_isAckAfterSinkAttrPtr, "AckAfterSink", "If set, a message of QoS 1 and 2 is acknowledged only after the message sink took it", true, true);
			I_ASSIGN(m_isAnonymousAllowedAttrPtr, "AllowAnonymous", "If set, a client without a user name may connect", true, false);
		}();
		[&](){
			I_ASSIGN(m_isStartServerOnCreateAttrPtr, "StartServerOnCreate", "If set, the server starts when the component is created", true, true);
			I_ASSIGN(m_isDurableStorageRequiredAttrPtr, "RequireDurableStorage", "Reject startup without durable atomic storage and reliable configuration", true, false);
		}();
	I_END_COMPONENT;

	CMqttBrokerComp();
	~CMqttBrokerComp() override;

	// reimplemented (imtrest::IServer)
	virtual bool StartServer() override;
	virtual bool StopServer() override;
	virtual ServerStatus GetServerStatus() const override;

	// reimplemented (imtmqtt::IMqttPublisher)
	virtual bool PublishMessage(const CMqttMessage& message) override;

	// reimplemented (imtmqtt::IMqttBrokerStatus)
	virtual int GetConnectionCount() const override;
	virtual QList<CMqttClientInfo> GetConnectedClients() const override;
	virtual bool IsClientConnected(const QByteArray& clientId) const override;
	virtual int GetSessionCount() const override;

protected:
	// reimplemented (icomp::CComponentBase)
	virtual void OnComponentCreated() override;
	virtual void OnComponentDestroyed() override;

	// reimplemented (ibase::TRuntimeStatusHanderCompWrap)
	virtual void OnSystemShutdown() override;

private:
	I_REF(IMqttAuthenticator, m_authenticatorCompPtr);
	I_REF(IMqttAuthorizer, m_authorizerCompPtr);
	I_REF(IMqttMessageSink, m_messageSinkCompPtr);
	I_REF(IMqttRetainedStore, m_retainedStoreCompPtr);
	I_REF(IMqttSessionStore, m_sessionStoreCompPtr);
	I_ATTR(bool, m_isDurableStorageRequiredAttrPtr);
	I_REF(iprm::IParamsSet, m_sslConfigurationCompPtr);
	I_REF(imtcom::ISslConfigurationManager, m_sslConfigurationManagerCompPtr);

	I_TEXTATTR(m_hostAddressAttrPtr);
	I_ATTR(int, m_portAttrPtr);
	I_ATTR(int, m_threadCountAttrPtr);
	I_ATTR(int, m_maxConnectionsAttrPtr);
	I_ATTR(int, m_maxPacketSizeAttrPtr);
	I_ATTR(int, m_maxInflightMessagesAttrPtr);
	I_ATTR(int, m_maxQueuedMessagesAttrPtr);
	I_ATTR(int, m_connectTimeoutMsAttrPtr);
	I_ATTR(int, m_maxClientIdLengthAttrPtr);
	I_ATTR(int, m_maxWriteBufferSizeAttrPtr);
	I_ATTR(int, m_sessionExpirySecAttrPtr);
	I_ATTR(bool, m_isAckAfterSinkAttrPtr);
	I_ATTR(bool, m_isAnonymousAllowedAttrPtr);
	I_ATTR(bool, m_isStartServerOnCreateAttrPtr);

	std::unique_ptr<CMqttBroker> m_brokerPtr;
};


} // namespace imtmqtt

