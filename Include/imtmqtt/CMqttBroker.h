// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// STL includes
#include <memory>

// Qt includes
#include <QtCore/QByteArrayList>
#include <QtCore/QObject>
#include <QtNetwork/QHostAddress>
#include <QtNetwork/QSslConfiguration>

// ACF includes
#include <ilog/CLoggerBase.h>

// ImtCore includes
#include <imtmqtt/CMqttBrokerConfig.h>
#include <imtmqtt/CMqttConnackPacket.h>
#include <imtmqtt/CMqttSession.h>
#include <imtmqtt/CMqttSubscribePacket.h>
#include <imtmqtt/IMqttBrokerStatus.h>
#include <imtmqtt/IMqttConnectionFactory.h>
#include <imtmqtt/IMqttMessageSink.h>
#include <imtmqtt/IMqttPublisher.h>


namespace imtmqtt
{


class CMqttConnectPacket;
class CMqttConnection;
class IMqttAuthenticator;
class IMqttAuthorizer;
class IMqttPacketCodec;
class IMqttRetainedStore;
class IMqttSessionStore;


/**
	Core of the broker: the registry of the sessions and the connected clients, the subscription index and the routing
	of the messages. It does not depend on ACF components; CMqttBrokerComp creates and configures it.

	Threads. The broker object lives in the thread that starts it; it owns the listener and a timer for the expiry of the
	stored sessions. The methods for the connections are called from the worker threads. The registry of the sessions and
	the connections is guarded by a mutex; a message for a client of another thread is put into its session and the
	connection is woken by a queued call of CMqttConnection::FlushOutgoing(). A connection is removed from the registry
	under the same mutex before it is destroyed, so a queued call never reaches a destroyed connection.

	Persistence. Under the registry mutex the broker changes only memory and submits each durable change with its session
	snapshots to a CMqttCommitSequencer, which numbers the changes (tickets) in that order. The database write runs after
	the mutex is released, as a group commit of all pending changes in ticket order. A caller acknowledges nothing before
	its ticket commits, and a queued delivery carries the ticket of its publication and is not sent before it commits.
	A failed commit fails the broker closed.

	The rules of connecting, publishing, subscribing and disconnecting are in Docs/Mqtt/Design.md.
*/
class CMqttBroker:
			public QObject,
			public ilog::CLoggerBase,
			virtual public IMqttConnectionFactory,
			virtual public IMqttPublisher,
			virtual public IMqttBrokerStatus
{
	Q_OBJECT
public:
	/**
		Result of the connecting of a client.
	*/
	struct ConnectResult
	{
		CMqttConnackPacket::ReturnCode returnCode = CMqttConnackPacket::RC_SERVER_UNAVAILABLE;
		bool isSessionPresent = false;

		/**
			Session of the client; null if the connecting is refused.
		*/
		CMqttSessionSharedPtr sessionPtr;
	};

	explicit CMqttBroker(const CMqttBrokerConfig& config, QObject* parentPtr = nullptr);
	~CMqttBroker() override;

	// Setup, before Start(). The objects must live longer than the broker. Null pointers are allowed.
	void SetAuthenticator(const IMqttAuthenticator* authenticatorPtr);
	void SetAuthorizer(const IMqttAuthorizer* authorizerPtr);
	void SetMessageSink(const IMqttMessageSink* messageSinkPtr);

	/**
		Without a retained store the retain flag of the published messages is ignored.
	*/
	void SetRetainedStore(IMqttRetainedStore* retainedStorePtr);

	// Set before Start(); the optional store must outlive the broker.
	void SetSessionStore(IMqttSessionStore* store);

	/**
		Start listening.
		\param sslConfiguration	TLS configuration of the server side; a null configuration means plain TCP.
	*/
	bool Start(
				const QHostAddress& address,
				quint16 port,
				const QSslConfiguration& sslConfiguration);

	/**
		Stop listening and close all connections. The wills of the connected clients are not published.
	*/
	void Stop();

	bool IsRunning() const;
	quint16 GetListeningPort() const;

	const CMqttBrokerConfig& GetConfig() const;

	// Methods for the connections, called in their worker threads.
	/**
		Get the codec of a protocol level.
		\return Null if the protocol level is not supported.
	*/
	const IMqttPacketCodec* GetCodec(int protocolLevel) const;

	/**
		Connect a client after its CONNECT packet: check the client id, the anonymous access and the authenticator,
		take over the client id from another connection, create or resume the session, keep the will, register the connection.
		\param clientInfo	Client as the CONNECT packet describes it; the broker sets the client id it assigned to an empty one.
	*/
	ConnectResult ConnectClient(
				CMqttConnection& connection,
				const CMqttConnectPacket& packet,
				CMqttClientInfo& clientInfo);

	/**
		Check the right of the client to publish to the topic name (IMqttAuthorizer); true without an authorizer.
	*/
	bool CanPublish(const CMqttClientInfo& clientInfo, const QByteArray& topicName) const;

	/**
		Take a message that a client published: give it to the message sink, keep it as retained, route it to the subscribers.
		If the sink fails, the message is neither kept nor routed.
		\return Result of the message sink; SR_IGNORED without a sink.
	*/
	IMqttMessageSink::SinkResult ProcessClientMessage(const CMqttClientInfo& clientInfo, const CMqttMessage& message);

	/**
		Subscribe a client: check each filter with the authorizer, add it to the index and the session, and put the matching
		retained messages into the session.
		\return Return code of each subscription for SUBACK, in the order of the list.
	*/
	QList<int> SubscribeClient(
				const CMqttClientInfo& clientInfo,
				CMqttSession& session,
				const CMqttSubscribePacket::SubscriptionList& subscriptions);

	/**
		Remove subscriptions of a client from the index and the session. Unknown filters are ignored.
	*/
	void UnsubscribeClient(
				const CMqttClientInfo& clientInfo,
				CMqttSession& session,
				const QByteArrayList& topicFilters);

	/**
		Tell the broker that a connection ends. Publishes the will if the end is not graceful, sets the stored session offline
		or drops a clean session with its subscriptions, removes the connection from the registry.
		It is called once for each connection that ConnectClient() registered, before the connection is destroyed.
		\param isGraceful	True if the client sent DISCONNECT.
	*/
	void DisconnectClient(CMqttConnection& connection, bool isGraceful);

	// reimplemented (imtmqtt::IMqttConnectionFactory)
	virtual void CreateConnection(QTcpSocket* socketPtr) override;

	// reimplemented (imtmqtt::IMqttPublisher)
	virtual bool PublishMessage(const CMqttMessage& message) override;

	// reimplemented (imtmqtt::IMqttBrokerStatus)
	virtual int GetConnectionCount() const override;
	virtual QList<CMqttClientInfo> GetConnectedClients() const override;
	virtual bool IsClientConnected(const QByteArray& clientId) const override;
	virtual int GetSessionCount() const override;

	// Used by the worker connection before acknowledging a durable change.
	bool IsCurrentConnection(const CMqttConnection& connection) const;
	bool CheckpointSession(const CMqttConnection& connection);

	/**
		Largest committed ticket of the durable changes. A connection sends a queued message only if its ticket is not
		larger (CMqttSession::TakeMessagesToSend()); the broker wakes the connection after the commit.
	*/
	quint64 GetCommittedTicket() const;
	IMqttMessageSink::SinkResult ProcessConnectionMessage(const CMqttConnection& connection, const CMqttMessage& message);
	IMqttMessageSink::SinkResult ProcessQos2Message(const CMqttConnection& connection, quint16 packetId, const CMqttMessage& message);

private:
	bool ProcessPendingWill(const CMqttClientInfo& info, const CMqttMessage& message, const QByteArray& willId);
	bool PublishWithCheckpoint(const CMqttMessage& message, const CMqttConnection* source, quint16 packetId,
			const QByteArray& willId, const QByteArray& deliveryId);
	/**
		Implementation data: the configuration, the codecs, the listener, the registry, the subscription index, the timer.
		The implementation may change the private part freely, also add private slots.
	*/
	struct Data;

	std::unique_ptr<Data> m_dataPtr;
};


} // namespace imtmqtt

