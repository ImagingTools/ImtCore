// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtmqtt/CMqttMessage.h>


namespace imtmqtt
{


// public methods

CMqttMessage::CMqttMessage()
	:m_qos(0),
	m_isRetain(false)
{
}


CMqttMessage::CMqttMessage(
			const QByteArray& topic,
			const QByteArray& payload,
			int qos,
			bool isRetain)
	:m_topic(topic),
	m_payload(payload),
	m_qos(qos),
	m_isRetain(isRetain)
{
}


const QByteArray& CMqttMessage::GetTopic() const
{
	return m_topic;
}


void CMqttMessage::SetTopic(const QByteArray& topic)
{
	m_topic = topic;
}


const QByteArray& CMqttMessage::GetPayload() const
{
	return m_payload;
}


void CMqttMessage::SetPayload(const QByteArray& payload)
{
	m_payload = payload;
}


int CMqttMessage::GetQos() const
{
	return m_qos;
}


void CMqttMessage::SetQos(int qos)
{
	m_qos = qos;
}


bool CMqttMessage::IsRetain() const
{
	return m_isRetain;
}


void CMqttMessage::SetRetain(bool isRetain)
{
	m_isRetain = isRetain;
}


bool CMqttMessage::operator==(const CMqttMessage& other) const
{
	return
				(m_topic == other.m_topic) &&
				(m_payload == other.m_payload) &&
				(m_qos == other.m_qos) &&
				(m_isRetain == other.m_isRetain);
}


bool CMqttMessage::operator!=(const CMqttMessage& other) const
{
	return !operator==(other);
}


} // namespace imtmqtt

