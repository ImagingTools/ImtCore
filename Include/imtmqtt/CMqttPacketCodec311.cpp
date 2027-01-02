// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtmqtt/CMqttPacketCodec311.h>
#include <imtmqtt/CMqttAckPacket.h>
#include <imtmqtt/CMqttConnectPacket.h>
#include <imtmqtt/CMqttConnackPacket.h>
#include <imtmqtt/CMqttPublishPacket.h>
#include <imtmqtt/CMqttSubackPacket.h>
#include <imtmqtt/CMqttSubscribePacket.h>
#include <imtmqtt/CMqttTopicFilter.h>
#include <imtmqtt/CMqttUnsubscribePacket.h>
#include <imtmqtt/CMqttWireTools.h>

namespace imtmqtt
{
namespace
{
using Type = CMqttPacket::PacketType;
using Wire = CMqttWireTools;

bool ReadByte(const QByteArray& data, int& offset, int& value)
{
	if(offset >= data.size()){
		return false;
	}
	value = static_cast<quint8>(data.at(offset++));
	return true;
}

bool ReadString(const QByteArray& data, int& offset, QByteArray& value)
{
	return Wire::ReadLengthPrefixed(data, offset, value) && Wire::IsValidUtf8String(value);
}

bool WriteString(QByteArray& data, const QByteArray& value)
{
	return Wire::IsValidUtf8String(value) && Wire::AppendLengthPrefixed(data, value);
}

bool ValidQos(int qos) { return qos >= 0 && qos <= 2; }
bool ValidSubackCode(int code) { return ValidQos(code) || code == 0x80; }

int RequiredFlags(Type type)
{
	return type == CMqttPacket::PT_PUBREL || type == CMqttPacket::PT_SUBSCRIBE ||
		type == CMqttPacket::PT_UNSUBSCRIBE ? 2 : 0;
}

bool ReadId(const QByteArray& data, int& offset, quint16& id)
{
	return Wire::ReadUint16(data, offset, id) && id != 0;
}

bool WriteId(QByteArray& data, quint16 id)
{
	if(id == 0){
		return false;
	}
	Wire::AppendUint16(data, id);
	return true;
}

CMqttPacketUniquePtr DecodeConnect(const QByteArray& data, int& offset)
{
	QByteArray name;
	int level = 0;
	if(!ReadString(data, offset, name) || name != "MQTT" || !ReadByte(data, offset, level)){
		return nullptr;
	}
	auto packet = std::make_unique<CMqttConnectPacket>();
	packet->SetProtocolName(name);
	packet->SetProtocolLevel(level);
	if(level != CMqttPacket::PL_MQTT_311){
		// No attempt to parse a variable header belonging to another protocol.
		offset = static_cast<int>(data.size());
		return packet;
	}

	int flags = 0;
	quint16 keepAlive = 0;
	QByteArray clientId;
	if(!ReadByte(data, offset, flags) || !Wire::ReadUint16(data, offset, keepAlive) ||
			!ReadString(data, offset, clientId)){
		return nullptr;
	}
	const bool hasWill = (flags & 4) != 0;
	const int willQos = (flags >> 3) & 3;
	const bool willRetain = (flags & 32) != 0;
	const bool hasPassword = (flags & 64) != 0;
	const bool hasUser = (flags & 128) != 0;
	if((flags & 1) || !ValidQos(willQos) || (!hasWill && (willQos || willRetain)) ||
			(hasPassword && !hasUser)){
		return nullptr;
	}
	packet->SetCleanSession((flags & 2) != 0);
	packet->SetKeepAliveSec(keepAlive);
	packet->SetClientId(clientId);
	if(hasWill){
		QByteArray topic, payload;
		if(!ReadString(data, offset, topic) || !CMqttTopicFilter::IsValidTopicName(topic) ||
				!Wire::ReadLengthPrefixed(data, offset, payload)){
			return nullptr;
		}
		packet->SetWill(CMqttMessage(topic, payload, willQos, willRetain));
	}
	if(hasUser){
		QByteArray user;
		if(!ReadString(data, offset, user)){
			return nullptr;
		}
		packet->SetUserName(user);
	}
	if(hasPassword){
		QByteArray password;
		if(!Wire::ReadLengthPrefixed(data, offset, password)){
			return nullptr;
		}
		packet->SetPassword(password);
	}
	return packet;
}

bool EncodeConnect(const CMqttConnectPacket& packet, QByteArray& body)
{
	if(packet.GetProtocolName() != "MQTT" || packet.GetProtocolLevel() != CMqttPacket::PL_MQTT_311 ||
			packet.GetKeepAliveSec() < 0 || packet.GetKeepAliveSec() > 65535 ||
			(packet.HasPassword() && !packet.HasUserName())){
		return false;
	}
	if(!WriteString(body, packet.GetProtocolName())){
		return false;
	}
	body.append(char(packet.GetProtocolLevel()));
	int flags = packet.IsCleanSession() ? 2 : 0;
	if(packet.HasWill()){
		const auto& will = packet.GetWill();
		if(!ValidQos(will.GetQos()) || !CMqttTopicFilter::IsValidTopicName(will.GetTopic())){
			return false;
		}
		flags |= 4 | (will.GetQos() << 3) | (will.IsRetain() ? 32 : 0);
	}
	if(packet.HasUserName()){
		flags |= 128;
	}
	if(packet.HasPassword()){
		flags |= 64;
	}
	body.append(char(flags));
	Wire::AppendUint16(body, static_cast<quint16>(packet.GetKeepAliveSec()));
	if(!WriteString(body, packet.GetClientId())){
		return false;
	}
	if(packet.HasWill() && (!WriteString(body, packet.GetWill().GetTopic()) ||
			!Wire::AppendLengthPrefixed(body, packet.GetWill().GetPayload()))){
		return false;
	}
	if(packet.HasUserName() && !WriteString(body, packet.GetUserName())){
		return false;
	}
	return !packet.HasPassword() || Wire::AppendLengthPrefixed(body, packet.GetPassword());
}

CMqttPacketUniquePtr DecodeBody(Type type, int flags, const QByteArray& data, int& offset)
{
	quint16 id = 0;
	switch(type){
	case CMqttPacket::PT_CONNECT:
		return DecodeConnect(data, offset);
	case CMqttPacket::PT_CONNACK:{
		int session = 0, code = 0;
		if(!ReadByte(data, offset, session) || !ReadByte(data, offset, code) ||
				session > 1 || code > 5 || (session != 0 && code != 0)){
			return nullptr;
		}
		return std::make_unique<CMqttConnackPacket>(static_cast<CMqttConnackPacket::ReturnCode>(code), session != 0);
	}
	case CMqttPacket::PT_PUBLISH:{
		const int qos = (flags >> 1) & 3;
		const bool dup = (flags & 8) != 0;
		QByteArray topic;
		if(!ValidQos(qos) || (qos == 0 && dup) || !ReadString(data, offset, topic) ||
				!CMqttTopicFilter::IsValidTopicName(topic) || (qos != 0 && !ReadId(data, offset, id))){
			return nullptr;
		}
		const QByteArray payload = data.mid(offset);
		offset = static_cast<int>(data.size());
		return std::make_unique<CMqttPublishPacket>(CMqttMessage(topic, payload, qos, (flags & 1) != 0), id, dup);
	}
	case CMqttPacket::PT_PUBACK:
	case CMqttPacket::PT_PUBREC:
	case CMqttPacket::PT_PUBREL:
	case CMqttPacket::PT_PUBCOMP:
	case CMqttPacket::PT_UNSUBACK:
		if(!ReadId(data, offset, id)){
			return nullptr;
		}
		return std::make_unique<CMqttAckPacket>(type, id);
	case CMqttPacket::PT_SUBSCRIBE:{
		if(!ReadId(data, offset, id)){
			return nullptr;
		}
		CMqttSubscribePacket::SubscriptionList subscriptions;
		while(offset < data.size()){
			QByteArray filter;
			int qos = 0;
			if(!ReadString(data, offset, filter) || !CMqttTopicFilter::IsValidTopicFilter(filter) ||
					!ReadByte(data, offset, qos) || !ValidQos(qos)){
				return nullptr;
			}
			subscriptions.append(CMqttSubscribePacket::Subscription{filter, qos});
		}
		if(subscriptions.isEmpty()){
			return nullptr;
		}
		return std::make_unique<CMqttSubscribePacket>(id, subscriptions);
	}
	case CMqttPacket::PT_SUBACK:{
		if(!ReadId(data, offset, id)){
			return nullptr;
		}
		QList<int> codes;
		while(offset < data.size()){
			int code = 0;
			if(!ReadByte(data, offset, code) || !ValidSubackCode(code)){
				return nullptr;
			}
			codes.append(code);
		}
		if(codes.isEmpty()){
			return nullptr;
		}
		return std::make_unique<CMqttSubackPacket>(id, codes);
	}
	case CMqttPacket::PT_UNSUBSCRIBE:{
		if(!ReadId(data, offset, id)){
			return nullptr;
		}
		QByteArrayList filters;
		while(offset < data.size()){
			QByteArray filter;
			if(!ReadString(data, offset, filter) || !CMqttTopicFilter::IsValidTopicFilter(filter)){
				return nullptr;
			}
			filters.append(filter);
		}
		if(filters.isEmpty()){
			return nullptr;
		}
		return std::make_unique<CMqttUnsubscribePacket>(id, filters);
	}
	case CMqttPacket::PT_PINGREQ:
	case CMqttPacket::PT_PINGRESP:
	case CMqttPacket::PT_DISCONNECT:
		return std::make_unique<CMqttPacket>(type);
	}
	return nullptr;
}

bool EncodeBody(const CMqttPacket& packet, int& flags, QByteArray& body)
{
	switch(packet.GetPacketType()){
	case CMqttPacket::PT_CONNECT:{
		const auto* p = dynamic_cast<const CMqttConnectPacket*>(&packet);
		return p && EncodeConnect(*p, body);
	}
	case CMqttPacket::PT_CONNACK:{
		const auto* p = dynamic_cast<const CMqttConnackPacket*>(&packet);
		if(!p){
			return false;
		}
		const int code = p->GetReturnCode();
		if(code < 0 || code > 5 || (code != 0 && p->IsSessionPresent())){
			return false;
		}
		body.append(char(p->IsSessionPresent() ? 1 : 0));
		body.append(char(code));
		return true;
	}
	case CMqttPacket::PT_PUBLISH:{
		const auto* p = dynamic_cast<const CMqttPublishPacket*>(&packet);
		if(!p){
			return false;
		}
		const auto& m = p->GetApplicationMessage();
		const int qos = m.GetQos();
		if(!ValidQos(qos) || (qos == 0 && (p->IsDuplicate() || p->GetPacketId() != 0)) ||
				!CMqttTopicFilter::IsValidTopicName(m.GetTopic()) || !WriteString(body, m.GetTopic()) ||
				(qos != 0 && !WriteId(body, p->GetPacketId()))){
			return false;
		}
		if(m.GetPayload().size() > Wire::s_maxRemainingLength - body.size()){
			return false;
		}
		flags = (p->IsDuplicate() ? 8 : 0) | (qos << 1) | (m.IsRetain() ? 1 : 0);
		body.append(m.GetPayload());
		return true;
	}
	case CMqttPacket::PT_PUBACK:
	case CMqttPacket::PT_PUBREC:
	case CMqttPacket::PT_PUBREL:
	case CMqttPacket::PT_PUBCOMP:
	case CMqttPacket::PT_UNSUBACK:{
		const auto* p = dynamic_cast<const CMqttAckPacket*>(&packet);
		return p && WriteId(body, p->GetPacketId());
	}
	case CMqttPacket::PT_SUBSCRIBE:{
		const auto* p = dynamic_cast<const CMqttSubscribePacket*>(&packet);
		if(!p || p->GetSubscriptions().isEmpty() || !WriteId(body, p->GetPacketId())){
			return false;
		}
		for(const auto& sub : p->GetSubscriptions()){
			if(!ValidQos(sub.qos) || !CMqttTopicFilter::IsValidTopicFilter(sub.topicFilter) ||
					!WriteString(body, sub.topicFilter)){
				return false;
			}
			body.append(char(sub.qos));
			if(body.size() > Wire::s_maxRemainingLength){
				return false;
			}
		}
		return true;
	}
	case CMqttPacket::PT_SUBACK:{
		const auto* p = dynamic_cast<const CMqttSubackPacket*>(&packet);
		if(!p || p->GetReturnCodes().isEmpty() || !WriteId(body, p->GetPacketId()) ||
				p->GetReturnCodes().size() > Wire::s_maxRemainingLength - body.size()){
			return false;
		}
		for(int code : p->GetReturnCodes()){
			if(!ValidSubackCode(code)){
				return false;
			}
			body.append(char(code));
		}
		return true;
	}
	case CMqttPacket::PT_UNSUBSCRIBE:{
		const auto* p = dynamic_cast<const CMqttUnsubscribePacket*>(&packet);
		if(!p || p->GetTopicFilters().isEmpty() || !WriteId(body, p->GetPacketId())){
			return false;
		}
		for(const auto& filter : p->GetTopicFilters()){
			if(!CMqttTopicFilter::IsValidTopicFilter(filter) || !WriteString(body, filter) ||
					body.size() > Wire::s_maxRemainingLength){
				return false;
			}
		}
		return true;
	}
	case CMqttPacket::PT_PINGREQ:
	case CMqttPacket::PT_PINGRESP:
	case CMqttPacket::PT_DISCONNECT:
		return true;
	}
	return false;
}

} // namespace

int CMqttPacketCodec311::GetProtocolLevel() const
{
	return CMqttPacket::PL_MQTT_311;
}

CMqttPacketUniquePtr CMqttPacketCodec311::DecodePacket(const QByteArray& frame, QString& errorText) const
{
	errorText.clear();
	if(frame.size() < 2){
		errorText = QStringLiteral("Missing MQTT fixed header");
		return nullptr;
	}
	const int first = static_cast<quint8>(frame.at(0));
	const int typeValue = first >> 4;
	if(typeValue < 1 || typeValue > 14){
		errorText = QStringLiteral("Invalid MQTT packet type");
		return nullptr;
	}
	const auto type = static_cast<Type>(typeValue);
	const int flags = first & 15;
	if(type != CMqttPacket::PT_PUBLISH && flags != RequiredFlags(type)){
		errorText = QStringLiteral("Invalid MQTT fixed header flags");
		return nullptr;
	}
	int length = 0, lengthBytes = 0;
	if(Wire::DecodeRemainingLength(frame, 1, length, lengthBytes) != Wire::DS_OK ||
			frame.size() != 1 + lengthBytes + length){
		errorText = QStringLiteral("Invalid MQTT remaining length");
		return nullptr;
	}
	int offset = 1 + lengthBytes;
	auto result = DecodeBody(type, flags, frame, offset);
	if(!result || offset != frame.size()){
		// Do not put credentials or application payloads into diagnostics.
		errorText = QStringLiteral("Invalid MQTT packet body (type %1)").arg(typeValue);
		return nullptr;
	}
	return result;
}

QByteArray CMqttPacketCodec311::EncodePacket(const CMqttPacket& packet) const
{
	int flags = RequiredFlags(packet.GetPacketType());
	QByteArray body;
	if(!EncodeBody(packet, flags, body) || body.size() > Wire::s_maxRemainingLength){
		return QByteArray();
	}
	QByteArray frame(1, char((static_cast<int>(packet.GetPacketType()) << 4) | flags));
	frame += Wire::EncodeRemainingLength(static_cast<int>(body.size()));
	frame += body;
	return frame;
}

} // namespace imtmqtt
