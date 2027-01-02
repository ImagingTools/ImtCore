// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once
#include <QtCore/QDataStream>
#include <QtCore/QIODevice>
#include <imtmqtt/CMqttClientInfo.h>
#include <imtmqtt/CMqttMessage.h>
#include <imtmqtt/CMqttTopicFilter.h>
#include <imtmqtt/CMqttWireTools.h>

namespace imtmqtt
{
// Durable connection metadata and Will only. Passwords never enter this record.
struct CMqttWillRecord
{
	CMqttClientInfo client;
	CMqttMessage message;

	QByteArray Encode() const
	{
		QByteArray bytes;
		QDataStream out(&bytes, QIODevice::WriteOnly);
		out.setVersion(QDataStream::Qt_6_0);
		out << quint32(0x4d515457) << quint16(1) << client.GetClientId() << client.HasUserName()
			<< client.GetUserName() << client.GetPeerAddress() << qint32(client.GetPeerPort())
			<< qint32(client.GetProtocolLevel()) << client.IsCleanSession() << qint32(client.GetKeepAliveSec()) << client.IsTls()
			<< message.GetTopic() << message.GetPayload() << qint32(message.GetQos()) << message.IsRetain();
		return out.status() == QDataStream::Ok ? bytes : QByteArray();
	}

	static bool Decode(const QByteArray& bytes, CMqttWillRecord& record)
	{
		QDataStream in(bytes);
		in.setVersion(QDataStream::Qt_6_0);
		quint32 magic = 0;
		quint16 version = 0;
		QByteArray id, user, topic, payload;
		QString peer;
		bool hasUser = false, clean = false, tls = false, retain = false;
		qint32 port = 0, level = 0, keepAlive = 0, qos = 0;
		in >> magic >> version >> id >> hasUser >> user >> peer >> port >> level >> clean >> keepAlive >> tls >> topic >> payload >> qos >> retain;
		if(in.status() != QDataStream::Ok || !in.atEnd() || magic != 0x4d515457 || version != 1 ||
			id.isEmpty() || id.size() > 65535 || !CMqttWireTools::IsValidUtf8String(id) ||
			(hasUser && (user.size() > 65535 || !CMqttWireTools::IsValidUtf8String(user))) ||
			port < 0 || port > 65535 || level != 4 || keepAlive < 0 || keepAlive > 65535 || qos < 0 || qos > 2 ||
			!CMqttTopicFilter::IsValidTopicName(topic) || !CMqttWireTools::IsValidUtf8String(topic)) return false;
		CMqttWillRecord decoded;
		decoded.client.SetClientId(id);
		if(hasUser) decoded.client.SetUserName(user);
		decoded.client.SetPeerAddress(peer);
		decoded.client.SetPeerPort(port);
		decoded.client.SetProtocolLevel(level);
		decoded.client.SetCleanSession(clean);
		decoded.client.SetKeepAliveSec(keepAlive);
		decoded.client.SetTls(tls);
		decoded.message = CMqttMessage(topic, payload, qos, retain);
		record = decoded;
		return true;
	}
};
}
