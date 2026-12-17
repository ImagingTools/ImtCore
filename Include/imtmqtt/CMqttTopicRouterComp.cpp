// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtmqtt/CMqttTopicRouterComp.h>
#include <imtmqtt/CMqttTopicFilter.h>
#include <imtmqtt/CMqttWireTools.h>
#include <QtCore/QCryptographicHash>
#include <QtCore/QSet>

namespace imtmqtt
{

void CMqttTopicRouterComp::OnComponentCreated()
{
	BaseClass::OnComponentCreated();
	m_topicFilters.clear();
	m_sinkIndices.clear();
	const int filterCount = m_topicFiltersAttrPtr.GetCount();
	const int sinkCount = m_sinksCompPtr.GetCount();
	if(filterCount != sinkCount){
		SendWarningMessage(0, QStringLiteral("MQTT router filter and sink counts differ"));
	}
	for(int i = 0; i < filterCount; ++i){
		const QByteArray filter = m_topicFiltersAttrPtr[i];
		if(i >= sinkCount || !m_sinksCompPtr[i] || !CMqttTopicFilter::IsValidTopicFilter(filter) ||
				!CMqttWireTools::IsValidUtf8String(filter)){
			SendWarningMessage(0, QStringLiteral("Invalid MQTT router entry %1").arg(i));
			continue;
		}
		m_topicFilters.append(filter);
		m_sinkIndices.append(i);
	}
}

bool CMqttTopicRouterComp::SupportsIdempotentDelivery() const
{
	// A cycle is an invalid composition, not an idempotent route.
	static thread_local QSet<const CMqttTopicRouterComp*> visiting;
	if(visiting.contains(this)) return false;
	if(m_topicFiltersAttrPtr.GetCount() != m_sinksCompPtr.GetCount() ||
			m_topicFilters.size() != m_topicFiltersAttrPtr.GetCount()) return false;
	visiting.insert(this);
	bool supported = true;
	for(int index : m_sinkIndices){
		const IMqttMessageSink* sink = m_sinksCompPtr[index];
		const auto* idempotent = dynamic_cast<const IMqttIdempotentMessageSink*>(sink);
		if(!idempotent || !idempotent->SupportsIdempotentDelivery()){
			supported = false;
			break;
		}
	}
	visiting.remove(this);
	return supported;
}

IMqttMessageSink::SinkResult CMqttTopicRouterComp::ProcessMessage(const CMqttClientInfo& clientInfo, const CMqttMessage& message) const
{
	return Route({}, clientInfo, message);
}

IMqttMessageSink::SinkResult CMqttTopicRouterComp::ProcessMessageOnce(const QByteArray& eventId,
		const CMqttClientInfo& clientInfo, const CMqttMessage& message) const
{
	if(eventId.size() != 16) return SR_FAILED;
	return Route(eventId, clientInfo, message);
}

IMqttMessageSink::SinkResult CMqttTopicRouterComp::Route(const QByteArray& eventId,
		const CMqttClientInfo& clientInfo, const CMqttMessage& message) const
{
	SinkResult result = SR_IGNORED;
	for(qsizetype i = 0; i < m_topicFilters.size(); ++i){
		if(!CMqttTopicFilter::IsMatch(m_topicFilters.at(i), message.GetTopic())){
			continue;
		}
		const IMqttMessageSink* sink = m_sinksCompPtr[m_sinkIndices.at(i)];
		if(!sink){
			continue;
		}
		const auto* idempotent = dynamic_cast<const IMqttIdempotentMessageSink*>(sink);
		SinkResult current;
		if(idempotent && !eventId.isEmpty()){
			// Distinguish two matching routes into the same sink. Keep the
			// configured order stable while durable events may be retried.
			const auto routeId = QCryptographicHash::hash(eventId + QByteArray::number(m_sinkIndices.at(i)), QCryptographicHash::Sha256).left(16);
			current = idempotent->ProcessMessageOnce(routeId, clientInfo, message);
		}
		else current = sink->ProcessMessage(clientInfo, message);
		if(*m_isFirstMatchOnlyAttrPtr){
			return current;
		}
		if(current == SR_FAILED || (current == SR_ACCEPTED && result == SR_IGNORED)){
			result = current;
		}
	}
	return result;
}

} // namespace imtmqtt
