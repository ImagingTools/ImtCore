// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QHash>
#include <QtCore/QReadWriteLock>

// ACF includes
#include <ilog/TLoggerCompWrap.h>

// ImtCore includes
#include <imtmqtt/IMqttRetainedStore.h>


namespace imtmqtt
{


/**
	Retained messages in memory. They are lost when the server stops.
	GetRetainedMessages() goes through all messages with CMqttTopicFilter::IsMatch; the number of the messages is limited
	by MaxMessages. A new topic over the limit is refused and logged; a message for a topic that is kept already
	replaces it also when the storage is full.
	The component is thread-safe: a read-write lock guards the messages.
*/
class CMqttMemoryRetainedStoreComp:
			public ilog::CLoggerComponentBase,
			virtual public IMqttRetainedStore
{
public:
	using BaseClass = ilog::CLoggerComponentBase;

	I_BEGIN_COMPONENT(CMqttMemoryRetainedStoreComp);
		I_REGISTER_INTERFACE(IMqttRetainedStore);
		I_ASSIGN(m_maxMessagesAttrPtr, "MaxMessages", "Largest number of the retained messages, 0 - no limit", true, 100000);
	I_END_COMPONENT;

	// reimplemented (imtmqtt::IMqttRetainedStore)
	virtual bool SetRetainedMessage(const CMqttMessage& message) override;
	virtual QList<CMqttMessage> GetRetainedMessages(const QByteArray& topicFilter) const override;
	virtual int GetRetainedMessageCount() const override;

private:
	I_ATTR(int, m_maxMessagesAttrPtr);

	QHash<QByteArray, CMqttMessage> m_messages;
	mutable QReadWriteLock m_lock;
};


} // namespace imtmqtt

