// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtmqtt/CMqttConnection.h>

#include <QtCore/QTimer>
#include <QtCore/QElapsedTimer>
#include <QtCore/QVariant>
#include <QtNetwork/QSslSocket>
#include <QtNetwork/QTcpSocket>

#include <imtmqtt/CMqttAckPacket.h>
#include <imtmqtt/CMqttBroker.h>
#include <imtmqtt/CMqttConnectPacket.h>
#include <imtmqtt/CMqttPacketCodec311.h>
#include <imtmqtt/CMqttPublishPacket.h>
#include <imtmqtt/CMqttStreamFramer.h>
#include <imtmqtt/CMqttSubackPacket.h>
#include <imtmqtt/CMqttUnsubscribePacket.h>

namespace imtmqtt
{

struct CMqttConnection::Data
{
	Data(CMqttConnection& owner, QTcpSocket* socketPtr, CMqttBroker& brokerRef)
		: self(owner), socket(socketPtr), broker(brokerRef), framer(brokerRef.GetConfig().maxPacketSize)
	{
		timer.setSingleShot(true);
		// Coarse timers may fire up to 5% early, before the MQTT keep-alive deadline.
		timer.setTimerType(Qt::PreciseTimer);
		closeTimer.setSingleShot(true);
	}

	CMqttConnection& self;
	QTcpSocket* socket;
	CMqttBroker& broker;
	CMqttStreamFramer framer;
	const IMqttPacketCodec* codec = nullptr;
	CMqttSessionSharedPtr session;
	CMqttClientInfo info;
	State state = S_AWAIT_CONNECT;
	bool registered = false;
	QTimer timer;
	QTimer closeTimer;

	void RestartKeepAlive()
	{
		if(info.GetKeepAliveSec() > 0){
			timer.start(info.GetKeepAliveSec() * 1500);
		}
		else{
			timer.stop();
		}
	}

	void DisconnectRegistry(bool graceful)
	{
		if(registered){
			registered = false;
			broker.DisconnectClient(self, graceful);
		}
	}

	void Finish(CloseReason reason)
	{
		if(state == S_CLOSED){
			return;
		}
		state = S_CLOSED;
		timer.stop();
		DisconnectRegistry(reason == CR_CLIENT_DISCONNECT ||
			(reason == CR_SHUTDOWN && !broker.GetConfig().isDurableStorageRequired));
		self.SendInfoMessage(0, QStringLiteral("MQTT client %1 (%2) closed: %3")
			.arg(QString::fromUtf8(info.GetClientId()), socket->peerAddress().toString(), QString::number(int(reason))));
		if(socket->state() == QAbstractSocket::UnconnectedState){
			self.deleteLater();
			return;
		}
		if(reason == CR_NETWORK_ERROR || reason == CR_SLOW_CLIENT || reason == CR_SHUTDOWN || reason == CR_TAKEN_OVER){
			socket->abort();
			self.deleteLater();
		}
		else{
			// Flush a pending CONNACK/PUBACK before closing, but bound the wait.
			closeTimer.start(1000);
			socket->disconnectFromHost();
			if(socket->state() == QAbstractSocket::UnconnectedState){
				self.deleteLater();
			}
		}
	}

	bool Write(const CMqttPacket& packet)
	{
		if(state == S_CLOSED || !codec){
			return false;
		}
		const QByteArray bytes = codec->EncodePacket(packet);
		if(bytes.isEmpty()){
			Finish(CR_PROTOCOL_ERROR);
			return false;
		}
		const int limit = broker.GetConfig().maxWriteBufferSize;
		qint64 pendingBytes = socket->bytesToWrite();
		if(const auto* tls = qobject_cast<const QSslSocket*>(socket)){
			// TLS may already have consumed plaintext into its encrypted output
			// queue. Counting plaintext alone misses a slow TLS peer.
			pendingBytes += tls->encryptedBytesToWrite();
		}
		if(limit > 0 && pendingBytes + bytes.size() > limit){
			Finish(CR_SLOW_CLIENT);
			return false;
		}
		if(socket->write(bytes) != bytes.size()){
			Finish(CR_NETWORK_ERROR);
			return false;
		}
		return true;
	}

	bool Ack(CMqttPacket::PacketType type, quint16 id)
	{
		return Write(CMqttAckPacket(type, id));
	}

	bool Checkpoint()
	{
		if(broker.CheckpointSession(self)) return true;
		Finish(CR_SHUTDOWN);
		return false;
	}

	bool IsCurrent()
	{
		return broker.IsCurrentConnection(self);
	}

	qint64 connectDeadline = 0;

	void HandleConnect(const QByteArray& frame)
	{
		QElapsedTimer clock;
		clock.start();
		if(clock.msecsSinceReference() >= connectDeadline){ Finish(CR_CONNECT_TIMEOUT); return; }
		// Use the 3.1.1 decoder for the initial protocol-name/level check.
		// It deliberately stops after the level of an unsupported protocol.
		codec = broker.GetCodec(CMqttPacket::PL_MQTT_311);
		QString error;
		auto packet = codec->DecodePacket(frame, error);
		if(!packet || packet->GetPacketType() != CMqttPacket::PT_CONNECT){
			Finish(CR_PROTOCOL_ERROR);
			return;
		}
		const auto& connect = static_cast<const CMqttConnectPacket&>(*packet);
		const auto* selected = broker.GetCodec(connect.GetProtocolLevel());
		if(!selected){
			Write(CMqttConnackPacket(CMqttConnackPacket::RC_UNACCEPTABLE_PROTOCOL_VERSION, false));
			Finish(CR_CONNECT_REFUSED);
			return;
		}
		codec = selected;
		info.SetClientId(connect.GetClientId());
		if(connect.HasUserName()){
			info.SetUserName(connect.GetUserName());
		}
		info.SetPeerAddress(socket->peerAddress().toString());
		info.SetPeerPort(socket->peerPort());
		info.SetProtocolLevel(connect.GetProtocolLevel());
		info.SetCleanSession(connect.IsCleanSession());
		info.SetKeepAliveSec(connect.GetKeepAliveSec());
		info.SetTls(qobject_cast<QSslSocket*>(socket) != nullptr);
		const auto result = broker.ConnectClient(self, connect, info);
		if(result.returnCode != CMqttConnackPacket::RC_ACCEPTED){
			Write(CMqttConnackPacket(result.returnCode, false));
			Finish(CR_CONNECT_REFUSED);
			return;
		}
		session = result.sessionPtr;
		registered = true;
		state = S_CONNECTED;
		if(!IsCurrent()){
			Finish(CR_TAKEN_OVER);
			return;
		}
		if(!Write(CMqttConnackPacket(result.returnCode, result.isSessionPresent))){
			return;
		}
		RestartKeepAlive();
		for(const auto& outgoing : session->GetMessagesToResend()){
			if(!Write(CMqttPublishPacket(outgoing.message, outgoing.packetId, true))){
				return;
			}
		}
		for(const auto id : session->GetPacketIdsToRelease()){
			if(!Ack(CMqttPacket::PT_PUBREL, id)){
				return;
			}
		}
		self.FlushOutgoing();
	}

	void HandlePublish(const CMqttPublishPacket& packet)
	{
		const auto& message = packet.GetApplicationMessage();
		if(!broker.CanPublish(info, message.GetTopic())){
			Finish(CR_PUBLISH_NOT_AUTHORIZED);
			return;
		}
		const int qos = message.GetQos();
		const auto id = packet.GetPacketId();
		if(qos == 0){
			if(broker.ProcessConnectionMessage(self, message) == IMqttMessageSink::SR_FAILED){
				if(broker.GetConfig().isDurableStorageRequired){
					Finish(CR_SINK_FAILED);
				}
				else{
					self.SendWarningMessage(0, QStringLiteral("MQTT QoS 0 message rejected by sink"));
				}
			}
			return;
		}
		const auto ack = qos == 1 ? CMqttPacket::PT_PUBACK : CMqttPacket::PT_PUBREC;
		if(qos == 2 && session->HasIncomingQos2(id)){
			Ack(ack, id);
			return;
		}
		const bool afterSink = broker.GetConfig().isAckAfterSink;
		if(!afterSink){
			if(qos == 2){
				session->RegisterIncomingQos2(id);
				if(!Checkpoint()) return;
			}
			if(!Ack(ack, id)) return;
		}
		const auto result = (qos == 2 && afterSink) ? broker.ProcessQos2Message(self, id, message) : broker.ProcessConnectionMessage(self, message);
		if(result == IMqttMessageSink::SR_FAILED){
			if(afterSink){
				Finish(CR_SINK_FAILED);
			}
			else{
				self.SendWarningMessage(0, QStringLiteral("MQTT message rejected after acknowledgement"));
			}
			return;
		}
		if(afterSink){
			// For QoS 2 the broker committed the incoming identifier with fan-out.
			if(!IsCurrent()){ Finish(CR_TAKEN_OVER); return; }
			Ack(ack, id);
		}
	}

	void HandlePacket(const CMqttPacket& packet)
	{
		using P = CMqttPacket;
		if(!IsCurrent()){
			Finish(CR_TAKEN_OVER);
			return;
		}
		RestartKeepAlive();
		switch(packet.GetPacketType()){
		case P::PT_PUBLISH:
			HandlePublish(static_cast<const CMqttPublishPacket&>(packet));
			break;
		case P::PT_PUBACK:
			if(!session->AcknowledgePuback(static_cast<const CMqttAckPacket&>(packet).GetPacketId())){
				self.SendWarningMessage(0, QStringLiteral("Unexpected MQTT PUBACK"));
			}
			if(Checkpoint()) self.FlushOutgoing();
			break;
		case P::PT_PUBREC: {
			const auto id = static_cast<const CMqttAckPacket&>(packet).GetPacketId();
			if(session->AcknowledgePubrec(id)){
				if(Checkpoint()) Ack(P::PT_PUBREL, id);
			}
			else{
				self.SendWarningMessage(0, QStringLiteral("Unexpected MQTT PUBREC"));
			}
			break;
		}
		case P::PT_PUBREL: {
			const auto id = static_cast<const CMqttAckPacket&>(packet).GetPacketId();
			session->ReleaseIncomingQos2(id);
			if(Checkpoint()) Ack(P::PT_PUBCOMP, id);
			break;
		}
		case P::PT_PUBCOMP:
			if(!session->AcknowledgePubcomp(static_cast<const CMqttAckPacket&>(packet).GetPacketId())){
				self.SendWarningMessage(0, QStringLiteral("Unexpected MQTT PUBCOMP"));
			}
			if(Checkpoint()) self.FlushOutgoing();
			break;
		case P::PT_SUBSCRIBE: {
			const auto& sub = static_cast<const CMqttSubscribePacket&>(packet);
			const auto codes = broker.SubscribeClient(info, *session, sub.GetSubscriptions());
			if(Checkpoint() && Write(CMqttSubackPacket(sub.GetPacketId(), codes))){
				self.FlushOutgoing();
			}
			break;
		}
		case P::PT_UNSUBSCRIBE: {
			const auto& sub = static_cast<const CMqttUnsubscribePacket&>(packet);
			broker.UnsubscribeClient(info, *session, sub.GetTopicFilters());
			if(Checkpoint()) Ack(P::PT_UNSUBACK, sub.GetPacketId());
			break;
		}
		case P::PT_PINGREQ:
			Write(CMqttPacket(P::PT_PINGRESP));
			break;
		case P::PT_DISCONNECT:
			Finish(CR_CLIENT_DISCONNECT);
			break;
		default:
			Finish(CR_PROTOCOL_ERROR);
			break;
		}
	}

	void Read()
	{
		while(state != S_CLOSED && socket->bytesAvailable() > 0){
			framer.AppendData(socket->read(16384));
			while(state != S_CLOSED){
				QByteArray frame;
				const auto status = framer.TakeFrame(frame);
				if(status == CMqttStreamFramer::FS_NEED_MORE){
					break;
				}
				if(status != CMqttStreamFramer::FS_FRAME){
					Finish(CR_PROTOCOL_ERROR);
					return;
				}
				if(state == S_AWAIT_CONNECT){
					HandleConnect(frame);
				}
				else{
					QString error;
					auto packet = codec->DecodePacket(frame, error);
					if(!packet){
						Finish(CR_PROTOCOL_ERROR);
						return;
					}
					HandlePacket(*packet);
				}
			}
		}
	}
};

CMqttConnection::CMqttConnection(QTcpSocket* socketPtr, CMqttBroker& broker)
	: QObject(socketPtr->parent()), m_dataPtr(std::make_unique<Data>(*this, socketPtr, broker))
{
	socketPtr->setParent(this);
	socketPtr->setReadBufferSize(qint64(broker.GetConfig().maxPacketSize) + 16384);
	connect(socketPtr, &QTcpSocket::readyRead, this, [this](){ m_dataPtr->Read(); });
	connect(socketPtr, &QTcpSocket::disconnected, this, [this](){
		m_dataPtr->Finish(CR_NETWORK_ERROR);
		deleteLater();
	});
	connect(socketPtr, &QTcpSocket::errorOccurred, this, [this](QAbstractSocket::SocketError){
		m_dataPtr->Finish(CR_NETWORK_ERROR);
	});
	connect(&m_dataPtr->timer, &QTimer::timeout, this, [this](){
		m_dataPtr->Finish(m_dataPtr->state == S_AWAIT_CONNECT ? CR_CONNECT_TIMEOUT : CR_KEEP_ALIVE_TIMEOUT);
	});
	connect(&m_dataPtr->closeTimer, &QTimer::timeout, this, [this](){
		m_dataPtr->socket->abort();
		deleteLater();
	});
	QElapsedTimer clock;
	clock.start();
	const auto accepted = socketPtr->property("_imtMqttAcceptedAtMs");
	const qint64 acceptedAt = accepted.isValid() ? accepted.toLongLong() : clock.msecsSinceReference();
	m_dataPtr->connectDeadline = acceptedAt + broker.GetConfig().connectTimeoutMs;
	const qint64 remaining = qMax<qint64>(0, m_dataPtr->connectDeadline - clock.msecsSinceReference());
	m_dataPtr->timer.start(static_cast<int>(remaining));
	// Data may already have arrived during TLS negotiation. Defer processing until construction completes.
	QMetaObject::invokeMethod(this, [this](){ m_dataPtr->Read(); }, Qt::QueuedConnection);
}

CMqttConnection::~CMqttConnection()
{
	m_dataPtr->DisconnectRegistry(false);
	// Disconnect socket callbacks before QObject destroys its child sockets.
	m_dataPtr->socket->disconnect(this);
}

CMqttConnection::State CMqttConnection::GetState() const
{
	return m_dataPtr->state;
}

const CMqttClientInfo& CMqttConnection::GetClientInfo() const
{
	return m_dataPtr->info;
}

void CMqttConnection::FlushOutgoing()
{
	if(m_dataPtr->state != S_CONNECTED){
		return;
	}
	if(!m_dataPtr->IsCurrent()){
		m_dataPtr->Finish(CR_TAKEN_OVER);
		return;
	}
	// Messages whose durable change is not committed yet stay queued; the broker wakes this connection after the commit.
	const auto messages = m_dataPtr->session->TakeMessagesToSend(m_dataPtr->broker.GetCommittedTicket());
	if(!messages.isEmpty() && !m_dataPtr->Checkpoint()) return;
	for(const auto& outgoing : messages){
		if(!m_dataPtr->Write(CMqttPublishPacket(outgoing.message, outgoing.packetId, outgoing.isDuplicate))){
			break;
		}
	}
}

void CMqttConnection::Close(int closeReason)
{
	m_dataPtr->Finish(static_cast<CloseReason>(closeReason));
}

} // namespace imtmqtt
