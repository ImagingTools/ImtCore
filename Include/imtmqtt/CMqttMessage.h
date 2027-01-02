// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QByteArray>


namespace imtmqtt
{


/**
	Application message: what a client publishes and what the broker delivers.
	The topic is kept as the UTF-8 bytes of the packet, so the topics are compared and split on '/' without conversion.
*/
class CMqttMessage
{
public:
	CMqttMessage();
	CMqttMessage(
				const QByteArray& topic,
				const QByteArray& payload,
				int qos = 0,
				bool isRetain = false);

	const QByteArray& GetTopic() const;
	void SetTopic(const QByteArray& topic);

	const QByteArray& GetPayload() const;
	void SetPayload(const QByteArray& payload);

	/**
		Quality of service: 0, 1 or 2.
	*/
	int GetQos() const;
	void SetQos(int qos);

	bool IsRetain() const;
	void SetRetain(bool isRetain);

	bool operator==(const CMqttMessage& other) const;
	bool operator!=(const CMqttMessage& other) const;

private:
	QByteArray m_topic;
	QByteArray m_payload;
	int m_qos;
	bool m_isRetain;
};


} // namespace imtmqtt

