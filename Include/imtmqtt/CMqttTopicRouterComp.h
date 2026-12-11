// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QByteArrayList>

// ACF includes
#include <ilog/TLoggerCompWrap.h>

// ImtCore includes
#include <imtmqtt/IMqttIdempotentMessageSink.h>


namespace imtmqtt
{


/**
	Message sink that gives each message to the sinks whose topic filters match its topic.
	The filters and the sinks are set in the composition in the same order; a filter without a sink and a sink without
	a filter are a mistake of the composition: they are logged when the component is created and are not used.
	Invalid filters (CMqttTopicFilter::IsValidTopicFilter) are logged and not used either.

	Result:
	- no filter matches: SR_IGNORED;
	- with FirstMatchOnly the first matching sink decides alone;
	- otherwise all matching sinks get the message in the order of the filters; SR_FAILED if any of them failed,
	  else SR_ACCEPTED if any of them accepted, else SR_IGNORED.
	The component is used from many threads; the filters are read once when it is created and are not changed afterwards.
*/
class CMqttTopicRouterComp:
			public ilog::CLoggerComponentBase,
			virtual public IMqttIdempotentMessageSink
{
public:
	using BaseClass = ilog::CLoggerComponentBase;

	I_BEGIN_COMPONENT(CMqttTopicRouterComp);
		I_REGISTER_INTERFACE(IMqttMessageSink);
		I_REGISTER_INTERFACE(IMqttIdempotentMessageSink);
		I_ASSIGN_MULTI_0(m_topicFiltersAttrPtr, "TopicFilters", "Topic filters of the sinks, the sink with the same index gets the messages of the filter", true);
		I_ASSIGN_MULTI_0(m_sinksCompPtr, "Sinks", "Sinks of the topic filters, in the order of the filters", true);
		I_ASSIGN(m_isFirstMatchOnlyAttrPtr, "FirstMatchOnly", "If set, only the first sink whose filter matches gets the message", true, false);
	I_END_COMPONENT;

	// reimplemented (imtmqtt::IMqttMessageSink)
	virtual SinkResult ProcessMessage(const CMqttClientInfo& clientInfo, const CMqttMessage& message) const override;
	virtual SinkResult ProcessMessageOnce(const QByteArray& eventId, const CMqttClientInfo& clientInfo, const CMqttMessage& message) const override;
	virtual bool SupportsIdempotentDelivery() const override;

protected:
	// reimplemented (icomp::CComponentBase)
	virtual void OnComponentCreated() override;

private:
	SinkResult Route(const QByteArray& eventId, const CMqttClientInfo& clientInfo, const CMqttMessage& message) const;

	I_MULTIATTR(QByteArray, m_topicFiltersAttrPtr);
	I_MULTIREF(IMqttMessageSink, m_sinksCompPtr);
	I_ATTR(bool, m_isFirstMatchOnlyAttrPtr);

	/**
		Valid filters and the indices of their sinks, set when the component is created.
	*/
	QByteArrayList m_topicFilters;
	QList<int> m_sinkIndices;
};


} // namespace imtmqtt

