// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtmqtt/CMqttMemoryRetainedStoreComp.h>
#include <imtmqtt/CMqttTopicFilter.h>

namespace imtmqtt
{

bool CMqttMemoryRetainedStoreComp::SetRetainedMessage(const CMqttMessage& message)
{
	{
		QWriteLocker locker(&m_lock);
		if(message.GetPayload().isEmpty()){
			m_messages.remove(message.GetTopic());
			return true;
		}
		const int limit = *m_maxMessagesAttrPtr;
		if(limit <= 0 || m_messages.size() < limit || m_messages.contains(message.GetTopic())){
			CMqttMessage retained = message;
			retained.SetRetain(true);
			m_messages.insert(retained.GetTopic(), retained);
			return true;
		}
	}
	// Never call a log consumer under the storage lock.
	SendWarningMessage(0, QStringLiteral("MQTT retained message limit reached"));
	return false;
}

QList<CMqttMessage> CMqttMemoryRetainedStoreComp::GetRetainedMessages(const QByteArray& topicFilter) const
{
	QReadLocker locker(&m_lock);
	QList<CMqttMessage> result;
	for(auto it = m_messages.cbegin(); it != m_messages.cend(); ++it){
		if(CMqttTopicFilter::IsMatch(topicFilter, it.key())){
			result.append(it.value());
		}
	}
	return result;
}

int CMqttMemoryRetainedStoreComp::GetRetainedMessageCount() const
{
	QReadLocker locker(&m_lock);
	return static_cast<int>(m_messages.size());
}

} // namespace imtmqtt
