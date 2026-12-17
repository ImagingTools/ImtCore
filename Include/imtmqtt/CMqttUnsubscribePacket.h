// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QByteArrayList>

// ImtCore includes
#include <imtmqtt/CMqttPacket.h>


namespace imtmqtt
{


/**
	UNSUBSCRIBE packet (MQTT 3.1.1, section 3.10).
*/
class CMqttUnsubscribePacket: public CMqttPacket
{
public:
	CMqttUnsubscribePacket();
	CMqttUnsubscribePacket(quint16 packetId, const QByteArrayList& topicFilters);

	quint16 GetPacketId() const;
	void SetPacketId(quint16 packetId);

	const QByteArrayList& GetTopicFilters() const;
	void SetTopicFilters(const QByteArrayList& topicFilters);

private:
	quint16 m_packetId;
	QByteArrayList m_topicFilters;
};


} // namespace imtmqtt

